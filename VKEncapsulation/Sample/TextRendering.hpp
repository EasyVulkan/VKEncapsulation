#define VK_ENCAPSULATION_RESULT_THROW
#include "WindowSystem/Glfw.hpp"
#include "ChimeImpl.hpp"
#include "QueueThread.h"
#include "Timer.h"

VK_ENCAPSULATION_EXT_NAMESPACE_BEGIN
auto& swapchainImageExtent = VkeApp::Base().SwapchainCreateInfo().imageExtent;

struct ToScreen {
	static void CmdBeginRendering() {
		// Transition image layout before rendering
		CmdPipelineBarrier(VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_DEPENDENCY_BY_REGION_BIT, {}, {},
			ImageMemoryBarrier{}.
			DstAccessMask(VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT).
			NewLayout(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL).
			Image(VkeApp::Base().SwapchainImage()).
			SubresourceRange({ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }));

		auto colorAttachmentInfo = RenderingAttachmentInfo{}.
			ImageView(VkeApp::Base().SwapchainImageView()).
			ImageLayout(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL).
			ClearValue({});
		vke::CmdBeginRendering(RenderingInfo{}.
			RenderArea({ {}, swapchainImageExtent }).
			ColorAttachments(colorAttachmentInfo));
	}
	static void CmdEndRendering() {
		vke::CmdEndRendering();

		// Transition image layout after rendering
		CmdPipelineBarrier(VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, VK_DEPENDENCY_BY_REGION_BIT, {}, {},
			ImageMemoryBarrier{}.
			SrcAccessMask(VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT).
			OldLayout(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL).
			NewLayout(VK_IMAGE_LAYOUT_PRESENT_SRC_KHR).
			Image(VkeApp::Base().SwapchainImage()).
			SubresourceRange({ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }));
	}
};
VK_ENCAPSULATION_NAMESPACE_END

int main() {
	using namespace vke;
	using namespace vke::raii;
	using namespace vke::ws;
	using namespace vke::ext;
	using namespace chime;

	ttfLoader ttfLoader;
	QueueThread thread;
	thread.PushWork([&] { Timer t; ttfLoader.LoadTtf(R"(resource\Ancient Medium.ttf)", 512, 8); });

	PreInitialization_SetApiVersionRequirement();
	PreInitialization_EnableSrgb();
	InitializeWindow({ 1280, 720 });
	graphics::Base().Initialize();

	RenderingLoopSynchronization sync;

	std::vector<oop::CommandBuffer> commandBuffers(VkeApp::Base().SwapchainImageCount());
	oop::CommandPool commandPool(FLAGS{ VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT });
	commandPool.AllocateBuffers(VK_COMMAND_BUFFER_LEVEL_PRIMARY, commandBuffers);

	thread.Wait();
	font font(ttfLoader);
	textPrinter printer(256, 64, 1, 0, float(swapchainImageExtent.width), 0xff0000ff);

	while (!WindowShouldClose()) {
		TitleFps();

		sync.SwapImage();
		sync.Fence().WaitAndReset();
		commandBuffers[sync].Begin(FLAGS{ VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT });
		ToScreen::CmdBeginRendering();

		graphics::Base().CurrentContext(0, VkeApp::Base().SwapchainCreateInfo().imageFormat, VK_SAMPLE_COUNT_1_BIT, VkeApp::Base().SwapchainCreateInfo().imageExtent);
		
		printer.FontHeight(128);
		float scaledFontAscent = printer.GetBaseline(0, font);
		printer.Print({ 0, scaledFontAscent }, u"Font name: ", font);
		font.FontNameEncodingIsU16() ?
			printer.Print({ 0, scaledFontAscent }, font.FontName().U16StringView(), font) :
			printer.Print({ 0, scaledFontAscent }, font.FontName(), font);

		printer.ResetPrintArea();
		printer.FontHeight(64);
		scaledFontAscent /= 2;
		textPrinter::fnPrint deferredPrinting;
		float printAreaHeight = printer.Print_RightAligned(deferredPrinting, u"Text Rendering Sample \u00a9 2026 Citrus Qiao ", font);
		deferredPrinting({ swapchainImageExtent.width + 0.f, swapchainImageExtent.height - printAreaHeight + scaledFontAscent });

		ToScreen::CmdEndRendering();
		commandBuffers[sync].End();
		printer.UpdateApiData();

		VkeApp::Base().SubmitCommandBuffers(sync.Semaphore_ImageIsAvailable(), VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, commandBuffers[sync], sync.Semaphore_RenderingIsOver(), sync.Fence());
		VkeApp::Base().PresentImage(sync.Semaphore_RenderingIsOver());

		PollEvents();
	}
	TerminateWindow();
	return 0;
}