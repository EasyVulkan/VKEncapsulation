#include "Plus/AppBasePlus.h"
#ifndef M_ChimeHeader
#include "Chime_TextPrinter.h"
#else
#include M_ChimeHeader(Chime_TextPrinter.h)
#endif

#define Chime_ExecuteOnce(...) { static bool executed = false; if (executed) return __VA_ARGS__; executed = true; }

CHIME_NAMESPACE_BEGIN
using namespace vke;
using pipelineAndLayout = std::pair<oop::Pipeline, oop::PipelineLayout>;

class graphics {
	float globalScale = 1;
	PipelineRenderingCreateInfo renderingCreateInfo = {};
	vec2 framebufferSize = {};
	SampleCountFlagBits sampleCount = {};
	std::vector<void(*)()> pipelineRecreationFunctions;
	/* Static */
	static graphics singleton;
	/* Constructor & Destructor */
	graphics() = default;
	graphics(graphics&&) = delete;
	~graphics() = default;
	/* Const Function */
	void CurrentFramebufferSize(Extent2D framebufferSize) {
		this->framebufferSize = { float(framebufferSize.width), float(framebufferSize.height) };
		CmdSetViewport(0, Viewport{ 0.f, 0.f, float(framebufferSize.width), float(framebufferSize.height), 0.f, 1.f });
	}
public:
	/* Getter */
	const float& GlobalScale() const { return globalScale; }
	const PipelineRenderingCreateInfo& RenderingCreateInfo() const { return renderingCreateInfo; }
	const vec2& FramebufferSize() const { return framebufferSize; }
	const SampleCountFlagBits& SampleCount() const { return sampleCount; }
	/* Setter */
	void GlobalScale(float globalScale) { this->globalScale = globalScale; }
	/* Const Function */
	void CurrentScissor(const Rect2D& scissor) const {
		CmdSetScissor(0, scissor);
	}
	/* Non-const Function */
	// ======== For initialization
	void Initialize() {
		Chime_ExecuteOnce();
		InitializeTextPrinter();
		auto ResetContext_RecreateDevice = [] {
			singleton.sampleCount = {};
		};
		VkeApp::Base().AddCallback_DestroyDevice(ResetContext_RecreateDevice);
	}
	void AddPipelineRecreationFunction(void(*function)()) {
		pipelineRecreationFunctions.push_back(function);
	}
	// ======== After initialization
	void CurrentContext(uint32_t viewMask, Format colorAttachmentFormat, SampleCountFlagBits sampleCount, Extent2D framebufferSize) {
		CurrentScissor({ {}, framebufferSize });
		CurrentFramebufferSize(framebufferSize);
		static Format _colorAttachmentFormat = VK_FORMAT_UNDEFINED;
		if (renderingCreateInfo.viewMask == viewMask &&
			_colorAttachmentFormat == colorAttachmentFormat &&
			this->sampleCount == sampleCount)
			return;
		renderingCreateInfo.ViewMask(viewMask);
		renderingCreateInfo.ColorAttachmentFormats(_colorAttachmentFormat = colorAttachmentFormat);
		this->sampleCount = sampleCount;
		for (auto& i : pipelineRecreationFunctions)
			i();
	}
	/* Static Function */
	static constexpr graphics& Base() { return singleton; }
};
M_DefineStaticDataMember(graphics::singleton);

class apiData_texture : public ext::Texture {
	oop::DescriptorSet descriptorSet;
	uint32_t descriptorPoolIndex = 0;
	/* Static */
	static constexpr uint32_t setCountPerPool = 64;
	static inline oop::DescriptorSetLayout descriptorSetLayout;
	static inline std::vector<std::pair<oop::DescriptorPool, uint32_t>> descriptorPools;
	/* Non-const Function */
	void CreateDescriptorSet(Sampler sampler) {
		uint32_t& i = descriptorPoolIndex;
		for (i = 0; i < descriptorPools.size(); i++)
			if (descriptorPools[i].second < setCountPerPool) {
				descriptorPools[i].first.AllocateSets(descriptorSetLayout, descriptorSet);
				descriptorPools[i].second++;
				break;
			}
		if (i == descriptorPools.size()) {
			auto poolSize = DescriptorPoolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, setCountPerPool };
			descriptorPools.emplace_back(
				DescriptorPoolCreateInfo{}.
				Flags(VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT).
				MaxSets(setCountPerPool).
				PoolSizes(poolSize),
				1);
			descriptorPools[i].first.AllocateSets(descriptorSetLayout, descriptorSet);
		}
		descriptorSet.Write(0, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, DescriptorImageInfo(sampler));
	}
public:
	apiData_texture(ext::Texture&& other, Sampler sampler) :
		Texture(std::move(other)) {
		CreateDescriptorSet(sampler);
	}
	apiData_texture(apiData_texture&&) = default;
	~apiData_texture() {
		if (descriptorSet)
			descriptorPools[descriptorPoolIndex].first.FreeSets(descriptorSet),
			descriptorPools[descriptorPoolIndex].second--,
			descriptorPoolIndex = 0;
	}
	/* Getter */
	const DescriptorSet_& DescriptorSet() const { return descriptorSet; }
	/* Static Function */
	static void Initialize() {
		Chime_ExecuteOnce();
		auto Initialize = [] {
			auto binding = DescriptorSetLayoutBinding{}.
				DescriptorType(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).
				DescriptorCount(1).
				StageFlags(VK_SHADER_STAGE_FRAGMENT_BIT);
			descriptorSetLayout.Create(DescriptorSetLayoutCreateInfo{}.
				Bindings(binding));
			auto poolSize = DescriptorPoolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, setCountPerPool };
			descriptorPools.emplace_back(
				DescriptorPoolCreateInfo{}.
				Flags(VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT).
				MaxSets(setCountPerPool).
				PoolSizes(poolSize),
				0);
		};
		auto CleanUp = [] {
			Destroy(descriptorSetLayout);
			descriptorPools.clear();
		};
		if (VkeApp::Base().Device())
			Initialize();
		VkeApp::Base().AddCallback_CreateDevice(Initialize);
		VkeApp::Base().AddCallback_DestroyDevice(CleanUp);
	}
	static const DescriptorSetLayout_& DescriptorSetLayout() { return descriptorSetLayout; }
};

class apiData_font : public apiData_texture {
	static inline VkSamplerCreateInfo samplerCreateInfo_nonSdf; // Native type
	static inline VkSamplerCreateInfo samplerCreateInfo_sdf;
	static inline oop::Sampler sampler_nonSdf;
	static inline oop::Sampler sampler_sdf;
public:
	apiData_font(ext::Texture&& other, bool isSdf) : apiData_texture(std::move(other), isSdf ? sampler_sdf : sampler_nonSdf) {}
	/* Static Function */
	static void Initialize() {
		Chime_ExecuteOnce();
		auto Initialize = [] {
			if (!samplerCreateInfo_nonSdf.sType)
				samplerCreateInfo_nonSdf = ext::Texture::SamplerCreateInfo();
			sampler_nonSdf.Create(samplerCreateInfo_nonSdf);
			if (!samplerCreateInfo_sdf.sType)
				samplerCreateInfo_sdf = ext::Texture::SamplerCreateInfo(),
				samplerCreateInfo_sdf.mipLodBias = -1.f;
			sampler_sdf.Create(samplerCreateInfo_sdf);
		};
		auto CleanUp = [] {
			Destroy(sampler_nonSdf);
			Destroy(sampler_sdf);
		};
		if (VkeApp::Base().Device())
			Initialize();
		VkeApp::Base().AddCallback_CreateDevice(Initialize);
		VkeApp::Base().AddCallback_DestroyDevice(CleanUp);
	}
	static void SamplerCreateInfo_NonSdf(const SamplerCreateInfo_& samplerCreateInfo) {
		samplerCreateInfo_nonSdf = samplerCreateInfo;
	}
	static void SamplerCreateInfo_Sdf(const SamplerCreateInfo_& samplerCreateInfo) {
		samplerCreateInfo_sdf = samplerCreateInfo;
	}
};

class apiData_textPrinter : public ext::DeviceLocalBuffer {
public:
	using characterVertex = textPrinter::characterVertex;
	enum pipelineName {
		Text,
		Text_Sdf,
		_textPipelineCount
	};
private:
	std::unique_ptr<apiData_textPrinter> pNext;
	uint32_t swapchainIndex_lastAllocation = 0; // For deferred destruction
	/* Static */
	static inline pipelineAndLayout pals[_textPipelineCount];
	/* Const Function */
	using DeviceLocalBuffer::TransferData;
	using DeviceLocalBuffer::CmdUpdate;
	ext::DeviceLocalBuffer* UpdateBuffer_Internal(const void* pData, DeviceSize dataSize) {
		if (dataSize > AllocationSize()) {
			if (AllocationSize())
				TransferData({ AllocationSize(), pData });
			return pNext->UpdateBuffer_Internal(pData, dataSize);
		}
		TransferData({ dataSize, pData });
		return this;
	}
	/* Non-const Function */
	using DeviceLocalBuffer::Create;
	using DeviceLocalBuffer::Recreate;
public:
	apiData_textPrinter(uint32_t capacity) {
		if (capacity)
			Create(sizeof(characterVertex) * capacity, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
	}
	apiData_textPrinter(apiData_textPrinter&&) = default;
	/* Const Function */
	void CmdBindPipelineAndUpdateConstants(const textPrinter& textPrinter, vec2 view, const font& font) const {
		struct { vec2 framebufferSize; vec2 view; vec2 textureSize; float pixelDistanceScale; } constants = {
			{ graphics::Base().FramebufferSize().x / graphics::Base().GlobalScale(), graphics::Base().FramebufferSize().y / graphics::Base().GlobalScale() }, view,
			{ float(font.ImageLayerWidth()), float(font.ImageLayerHeight()) }
		};
		if (font.PixelDistanceScale()) {
			constants.pixelDistanceScale = std::min(font.PixelDistanceScale() * font.FontHeight() / (textPrinter.FontHeight() * graphics::Base().GlobalScale()), 255.f);
			CmdBindPipeline(VK_PIPELINE_BIND_POINT_GRAPHICS, Pipeline(Text_Sdf));
			CmdPushConstants(PipelineLayout(Text_Sdf), VK_SHADER_STAGE_VERTEX_BIT, 0, { 24, &constants });
			CmdPushConstants(PipelineLayout(Text_Sdf), VK_SHADER_STAGE_FRAGMENT_BIT, 24, { 4, &constants.pixelDistanceScale });
			CmdBindDescriptorSets(VK_PIPELINE_BIND_POINT_GRAPHICS, PipelineLayout(Text_Sdf), 0, font->DescriptorSet(), {});
		}
		else {
			CmdBindPipeline(VK_PIPELINE_BIND_POINT_GRAPHICS, Pipeline(Text));
			CmdPushConstants(PipelineLayout(Text), VK_SHADER_STAGE_VERTEX_BIT, 0, { 24, &constants });
			CmdBindDescriptorSets(VK_PIPELINE_BIND_POINT_GRAPHICS, PipelineLayout(Text), 0, font->DescriptorSet(), {});
		}
	}
	/* Non-const Function */
	void CmdBindVertexBufferAndDraw(uint32_t instanceCount, uint32_t firstInstance) {
		DeviceSize dataSize = sizeof(characterVertex) * (instanceCount + firstInstance);
		if (dataSize > AllocationSize()) {
			if (!pNext)
				pNext = std::make_unique<apiData_textPrinter>(std::max(uint32_t(AllocationSize() * 2 / sizeof(characterVertex)), instanceCount + firstInstance));
			return pNext->CmdBindVertexBufferAndDraw(instanceCount, firstInstance);
		}
		DeviceSize offset = 0;
		CmdBindVertexBuffers(0, this->Buffer(), offset);
		CmdDraw(4, instanceCount, 0, firstInstance);
	}
	void UpdateBuffer(const textPrinter& textPrinter) {
		struct _textPrinter : textPrinter {
			using textPrinter::vertices;
		};
		ext::DeviceLocalBuffer* pBack = UpdateBuffer_Internal(static_cast<const _textPrinter&>(textPrinter).vertices.data(), sizeof(characterVertex) * textPrinter.VertexCount());
		if (pNext)
			if (pBack != this) {
				uint8_t temp[sizeof(ext::DeviceLocalBuffer)];
				memcpy(temp, this, sizeof(ext::DeviceLocalBuffer));
				memcpy(this, pBack, sizeof(ext::DeviceLocalBuffer));
				memcpy(pBack, temp, sizeof(ext::DeviceLocalBuffer));
				swapchainIndex_lastAllocation = VkeApp::Base().CurrentSwapchainImageIndex();
			}
			else
				if (swapchainIndex_lastAllocation == VkeApp::Base().CurrentSwapchainImageIndex())
					swapchainIndex_lastAllocation *= -1;
				else if (swapchainIndex_lastAllocation == VkeApp::Base().CurrentSwapchainImageIndex() * -1)
					pNext = nullptr;
	}
	/* Static Function */
	static void Initialize() {
		Chime_ExecuteOnce();
		enum shaderName {
			V_Text,
			F_Text,
			F_Text_Sdf,
			_shaderCount
		};
		static oop::ShaderModule shaders[_shaderCount];
		static PipelineShaderStageCreateInfo shaderStageCreateInfos[_textPipelineCount][2];
		auto Initialize = [] {
			auto pushConstantRanges = {
				PushConstantRange{ VK_SHADER_STAGE_VERTEX_BIT, 0, 24 },
				PushConstantRange{ VK_SHADER_STAGE_FRAGMENT_BIT, 24, 4 }
			};
			auto pipelineLayoutCreateInfo = PipelineLayoutCreateInfo{}.
				SetLayouts(apiData_texture::DescriptorSetLayout()).
				PushConstantRanges(pushConstantRanges);
			// Create pipeline layouts
			pipelineLayoutCreateInfo.PushConstantRangeCount(1);
			pals[Text].second.Create(pipelineLayoutCreateInfo);
			pipelineLayoutCreateInfo.PushConstantRangeCount(2);
			pals[Text_Sdf].second.Create(pipelineLayoutCreateInfo);
			// Load shaders
			shaders[V_Text].Create("shader/TextRendering/Text.vert.spv");
			shaders[F_Text].Create("shader/TextRendering/Text.frag.spv");
			shaderStageCreateInfos[Text][0] = shaders[V_Text].StageCreateInfo(VK_SHADER_STAGE_VERTEX_BIT);
			shaderStageCreateInfos[Text][1] = shaders[F_Text].StageCreateInfo(VK_SHADER_STAGE_FRAGMENT_BIT);
			shaders[F_Text_Sdf].Create("shader/TextRendering/Text_Sdf.frag.spv");
			shaderStageCreateInfos[Text_Sdf][0] = shaders[V_Text].StageCreateInfo(VK_SHADER_STAGE_VERTEX_BIT);
			shaderStageCreateInfos[Text_Sdf][1] = shaders[F_Text_Sdf].StageCreateInfo(VK_SHADER_STAGE_FRAGMENT_BIT);
		};
		auto CreatePipelines = [] {
			for (auto& i : pals)
				Destroy(i.first);
			ext::GraphicsPipelineCreateInfoPack pipelineCiPack;
			pipelineCiPack.createInfo.PNext(&graphics::Base().RenderingCreateInfo());
			pipelineCiPack.vertexInputBindings.emplace_back(0, sizeof(characterVertex), VK_VERTEX_INPUT_RATE_INSTANCE);
			pipelineCiPack.vertexInputAttributes.emplace_back(0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(characterVertex, position));
			pipelineCiPack.vertexInputAttributes.emplace_back(1, 0, VK_FORMAT_R32_SFLOAT, offsetof(characterVertex, scale));
			pipelineCiPack.vertexInputAttributes.emplace_back(2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(characterVertex, color));
			pipelineCiPack.vertexInputAttributes.emplace_back(3, 0, VK_FORMAT_R16_UINT, offsetof(characterVertex, layerIndex));
			pipelineCiPack.vertexInputAttributes.emplace_back(4, 0, VK_FORMAT_R16_UINT, offsetof(characterVertex, offsetU));
			pipelineCiPack.vertexInputAttributes.emplace_back(5, 0, VK_FORMAT_R16_UINT, offsetof(characterVertex, sizeU));
			pipelineCiPack.inputAssemblyStateCi.Topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP);
			pipelineCiPack.multisampleStateCi.RasterizationSamples(graphics::Base().SampleCount());
			pipelineCiPack.colorBlendAttachmentStates.emplace_back(
				true,
				VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD,
				VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD,
				0b1111);
			pipelineCiPack.dynamicStates.push_back(VK_DYNAMIC_STATE_VIEWPORT);
			pipelineCiPack.dynamicStates.push_back(VK_DYNAMIC_STATE_SCISSOR);
			pipelineCiPack.UpdateAllArrays();
			pipelineCiPack.createInfo.
				Stages(shaderStageCreateInfos[Text]).
				Layout(pals[Text].second);
			pals[Text].first = pipelineCiPack;
			pipelineCiPack.createInfo.
				Stages(shaderStageCreateInfos[Text_Sdf]).
				Layout(pals[Text_Sdf].second);
			pals[Text_Sdf].first = pipelineCiPack;
		};
		auto CleanUp = [] {
			for (auto& i : pals)
				Destroy(i);
			for (auto& i : shaders)
				Destroy(i);
		};
		if (VkeApp::Base().Device())
			Initialize();
		VkeApp::Base().AddCallback_CreateDevice(Initialize);
		graphics::Base().AddPipelineRecreationFunction(CreatePipelines);
		VkeApp::Base().AddCallback_DestroyDevice(CleanUp);
	}
	static Pipeline_ Pipeline(pipelineName name) {
		return pals[name].first;
	}
	static PipelineLayout_ PipelineLayout(pipelineName name) {
		return pals[name].second;
	}
};
CHIME_NAMESPACE_END