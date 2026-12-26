/*
 * nue::d3d on Vulkan: shaders, input layouts, state objects, render passes and pipelines. See nue_d3d_vk.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk.h"

#include <algorithm>

namespace bgfx { namespace nue { namespace d3d
{
	namespace
	{
		uint64_t hashBytes(const void* _data, size_t _size)
		{
			uint64_t hash = 0xcbf29ce484222325ull;
			const uint8_t* data = (const uint8_t*)_data;
			for (; 8 <= _size; data += 8, _size -= 8)
			{
				uint64_t word;
				memcpy(&word, data, 8);
				hash = (hash ^ word) * 0x9e3779b97f4a7c15ull;
				hash ^= hash >> 32;
			}
			for (; 0 < _size; ++data, --_size) { hash = (hash ^ *data) * 0x100000001b3ull; }
			return hash ^ (hash >> 29);
		}

		template<typename Ty>
		struct Hash  { size_t operator()(const Ty& _key) const { return size_t(hashBytes(&_key, sizeof(Ty) ) ); } };
		template<typename Ty>
		struct Equal { bool operator()(const Ty& _a, const Ty& _b) const { return 0 == memcmp(&_a, &_b, sizeof(Ty) ); } };

		struct Caches
		{
			std::mutex setMutex;
			std::unordered_map<std::string, std::unique_ptr<SetLayout>> sets;
			std::map<std::vector<const SetLayout*>, VkPipelineLayout> layouts;

			std::mutex passMutex;
			std::unordered_map<PassKey, VkRenderPass, Hash<PassKey>, Equal<PassKey>> passes;

			std::mutex pipelineMutex;
			std::unordered_map<GraphicsKey, Pipeline, Hash<GraphicsKey>, Equal<GraphicsKey>> pipelines;

			std::mutex stateMutex;
			std::unordered_map<std::string, BlendState*>  blends;
			std::unordered_map<std::string, RasterState*> rasters;
			std::unordered_map<std::string, DepthState*>  depths;
		};

		Caches& caches()
		{
			static Caches s_caches;
			return s_caches;
		}

		VkDescriptorType descriptorType(BindingType::Enum _type)
		{
			static const VkDescriptorType s_types[] =
			{
				VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
				VK_DESCRIPTOR_TYPE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
				VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
			};
			return s_types[_type];
		}

		VkShaderStageFlagBits stageFlag(Stage::Enum _stage)
		{
			static const VkShaderStageFlagBits s_flags[] =
			{
				VK_SHADER_STAGE_VERTEX_BIT, VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT, VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT,
				VK_SHADER_STAGE_GEOMETRY_BIT, VK_SHADER_STAGE_FRAGMENT_BIT, VK_SHADER_STAGE_COMPUTE_BIT
			};
			return s_flags[_stage];
		}

		/// The type of each binding, and the places of the constant buffers with a dynamic offset.
		std::vector<VkDescriptorType> chooseTypes(Shader* _shader)
		{
			std::vector<VkDescriptorType> types;
			uint32_t place = 0;
			for (const Binding& binding : _shader->bindings)
			{
				types.push_back(descriptorType(binding.type) );
				if (BindingType::ConstantBuffer == binding.type && (Stage::Vertex == _shader->stage || Stage::Pixel == _shader->stage || Stage::Compute == _shader->stage) && _shader->numDynamic + binding.count <= kMaxDynamic)
				{
					types.back() = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
					for (uint32_t ii = 0; ii < binding.count; ++ii) { _shader->dynamic[_shader->numDynamic++] = place + ii; }
				}
				place += binding.count;
			}
			return types;
		}

		SetLayout* getSetLayout(Stage::Enum _stage, const std::vector<Binding>& _bindings, const std::vector<VkDescriptorType>& _types)
		{
			std::string key(1, char(_stage) );
			std::vector<VkDescriptorSetLayoutBinding> list;

			for (uint32_t ii = 0; ii < _bindings.size(); ++ii)
			{
				const VkDescriptorType type = _types[ii];
				key.push_back(char(type) );
				key.push_back(char(_bindings[ii].count) );
				list.push_back({ ii, type, _bindings[ii].count, VkShaderStageFlags(stageFlag(_stage) ), NULL });
			}

			Caches& cc = caches();
			std::lock_guard<std::mutex> lock(cc.setMutex);
			std::unique_ptr<SetLayout>& set = cc.sets[key];

			if (!set)
			{
				set.reset(new SetLayout);
				VkDescriptorSetLayoutCreateInfo dslci = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, NULL, 0, uint32_t(list.size() ), list.data() };
				check(vkCreateDescriptorSetLayout(s_dev->host.device, &dslci, s_dev->host.allocator, &set->layout), "vkCreateDescriptorSetLayout");
			}
			return set.get();
		}

		VkPipelineLayout getPipelineLayout(const std::vector<const SetLayout*>& _sets)
		{
			Caches& cc = caches();
			std::lock_guard<std::mutex> lock(cc.setMutex);
			VkPipelineLayout& layout = cc.layouts[_sets];

			if (VK_NULL_HANDLE == layout)
			{
				std::vector<VkDescriptorSetLayout> sets;
				for (const SetLayout* set : _sets) { sets.push_back(set->layout); }
				VkPipelineLayoutCreateInfo plci = { VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, NULL, 0, uint32_t(sets.size() ), sets.data(), 0, NULL };
				check(vkCreatePipelineLayout(s_dev->host.device, &plci, s_dev->host.allocator, &layout), "vkCreatePipelineLayout");
			}
			return layout;
		}

		const char* setError(const std::string& _text)
		{
			static thread_local std::string s_text;
			s_text = _text;
			return s_text.c_str();
		}
	}

	uint32_t setIndex(Stage::Enum _stage) { return Stage::Geometry == _stage ? 1 : Stage::Pixel == _stage ? 2 : 0; }

	// ---- Shaders

	/// What the table asks for against what the device has. Empty: fine.
	static std::string checkLimits(const ShaderDesc& _desc)
	{
		const Caps& caps = s_dev->caps;
		uint32_t counts[BindingType::ConstantStorage + 1] = {};
		char text[256] = {};

		for (uint32_t ii = 0; ii < _desc.numBindings; ++ii)
		{
			const Binding& binding = _desc.bindings[ii];
			static const uint32_t s_slots[] = { kMaxConstantSlots, kMaxTextureSlots, kMaxTextureSlots, kMaxTextureSlots, kMaxSamplerSlots, kMaxStorageSlots, kMaxStorageSlots, kMaxStorageSlots, kMaxStorageSlots, kMaxConstantSlots };

			if (BindingType::ConstantStorage < binding.type || 0 == binding.count || uint32_t(binding.slot) + binding.count > s_slots[binding.type])
			{
				snprintf(text, sizeof(text), "table entry %u: no such slot (type %d, slot %u, count %u)", ii, binding.type, binding.slot, binding.count);
				return text;
			}
			counts[binding.type] += binding.count;
		}

		const uint32_t textures  = counts[BindingType::Texture] + counts[BindingType::TexelBuffer];
		const uint32_t storage   = counts[BindingType::RawBuffer] + counts[BindingType::StorageBuffer] + counts[BindingType::Counter] + counts[BindingType::ConstantStorage];
		const uint32_t images    = counts[BindingType::StorageTexture] + counts[BindingType::StorageTexelBuffer];
		const uint32_t constants = counts[BindingType::ConstantBuffer];
		const struct { const char* name; uint32_t has, limit; } s_limits[] =
		{
			{ "textures",         textures,                              caps.maxTexturesPerStage },
			{ "samplers",         counts[BindingType::Sampler],          caps.maxSamplersPerStage },
			{ "constant buffers", constants,                             caps.maxConstantBuffersPerStage },
			{ "storage buffers",  storage,                               caps.maxStorageBuffersPerStage },
			{ "storage textures", images,                                caps.maxStorageTexturesPerStage },
			{ "resources",        textures + storage + images + constants, caps.maxResourcesPerStage },
		};
		for (const auto& limit : s_limits)
		{
			if (limit.has > limit.limit)
			{
				snprintf(text, sizeof(text), "the shader uses %u %s, this GPU has %u per stage", limit.has, limit.name, limit.limit);
				return text;
			}
		}
		return text;
	}

	Shader* createShader(const ShaderDesc& _desc, const char** _error)
	{
		const char* ignored;
		const char** error = NULL == _error ? &ignored : _error;
		*error = "";

		if (NULL == s_dev)
		{
			*error = getCaps().reason;
			return NULL;
		}
		if (Stage::Hull == _desc.stage || Stage::Domain == _desc.stage || Stage::Count <= _desc.stage)
		{
			*error = "hull and domain shaders are not supported";
			return NULL;
		}
		if (Stage::Geometry == _desc.stage && !has(Feature::GeometryShader) )
		{
			*error = "this GPU has no geometry shaders";
			return NULL;
		}

		std::string text = checkLimits(_desc);
		Ref<Shader> shader = Ref<Shader>::adopt(new Shader);

		const bool fine = text.empty() && readSpirv(_desc, setIndex(_desc.stage), &shader->info, &text);

		if (fine && Stage::Vertex == _desc.stage && 32 > s_dev->caps.maxVertexElements && 0 != (shader->info.inputs >> s_dev->caps.maxVertexElements) )
		{
			uint32_t last = 31;
			while (0 == (shader->info.inputs & (1u << last) ) ) { --last; }
			text = "the shader reads the input at location " + std::to_string(last) + ", this GPU has " + std::to_string(s_dev->caps.maxVertexElements);
		}
		if (!text.empty() )
		{
			*error = setError(text);
			message("createShader %s: %s", NULL == _desc.name ? "" : _desc.name, text.c_str() );
			return NULL;
		}

		const VkDevice device = s_dev->host.device;
		shader->id         = s_dev->nextId++;
		shader->stage      = _desc.stage;
		shader->name       = NULL == _desc.name ? "" : _desc.name;
		shader->entryPoint = _desc.entryPoint;
		shader->bindings.assign(_desc.bindings, _desc.bindings + _desc.numBindings);

		VkShaderModuleCreateInfo smci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, NULL, 0, shader->info.code.size() * 4, shader->info.code.data() };
		if (!check(vkCreateShaderModule(device, &smci, s_dev->host.allocator, &shader->module), "vkCreateShaderModule") )
		{
			shader->module = VK_NULL_HANDLE;
			*error = "the driver refused the module";
			return NULL;
		}
		shader->info.code = std::vector<uint32_t>();
		const std::vector<VkDescriptorType> types = chooseTypes(shader.ptr);
		shader->setLayout = getSetLayout(_desc.stage, shader->bindings, types);

		std::vector<VkDescriptorUpdateTemplateEntry> entries;
		for (uint32_t ii = 0; ii < shader->bindings.size(); ++ii)
		{
			const Binding& binding = shader->bindings[ii];
			shader->first.push_back(shader->numDescriptors);
			entries.push_back({ ii, 0, binding.count, types[ii], shader->numDescriptors * sizeof(DescriptorData), sizeof(DescriptorData) });
			shader->numDescriptors += binding.count;
		}
		if (!entries.empty() )
		{
			VkDescriptorUpdateTemplateCreateInfo dutci = { VK_STRUCTURE_TYPE_DESCRIPTOR_UPDATE_TEMPLATE_CREATE_INFO };
			dutci.descriptorUpdateEntryCount = uint32_t(entries.size() );
			dutci.pDescriptorUpdateEntries   = entries.data();
			dutci.templateType               = VK_DESCRIPTOR_UPDATE_TEMPLATE_TYPE_DESCRIPTOR_SET;
			dutci.descriptorSetLayout        = shader->setLayout->layout;
			if (!check(vkCreateDescriptorUpdateTemplate(device, &dutci, s_dev->host.allocator, &shader->update), "vkCreateDescriptorUpdateTemplate") )
			{
				shader->update = VK_NULL_HANDLE;
				*error = "out of memory";
				return NULL;
			}
		}

		if (Stage::Compute == _desc.stage)
		{
			shader->pipelineLayout = getPipelineLayout({ shader->setLayout });
		}

		Shader* result = shader.ptr;
		result->addRef();
		return result;
	}

	Shader::~Shader()
	{
		const VkDevice device = s_dev->host.device;
		const VkAllocationCallbacks* allocator = s_dev->host.allocator;

		if (0 != id)
		{
			Caches& cc = caches();
			std::lock_guard<std::mutex> lock(cc.pipelineMutex);

			for (auto it = cc.pipelines.begin(); it != cc.pipelines.end();)
			{
				if (it->first.shaders[0] == id || it->first.shaders[1] == id || it->first.shaders[2] == id)
				{
					vkDestroyPipeline(device, it->second.pipeline, allocator);
					it = cc.pipelines.erase(it);
				}
				else
				{
					++it;
				}
			}
		}
		if (0 != computePipeline)       { vkDestroyPipeline(device, VkPipeline(computePipeline.load() ), allocator); }
		if (VK_NULL_HANDLE != update)   { vkDestroyDescriptorUpdateTemplate(device, update, allocator); }
		if (VK_NULL_HANDLE != module)   { vkDestroyShaderModule(device, module, allocator); }
	}

	void destroy(Shader* _shader) { if (NULL != _shader && NULL != s_dev) { _shader->release(); } }

	// ---- Input layouts

	InputLayout* createInputLayout(const VertexElement* _elements, uint32_t _num)
	{
		if (NULL == s_dev)
		{
			return NULL;
		}

		InputLayout* layout = new InputLayout;
		layout->id = s_dev->nextId++;

		for (uint32_t ii = 0; ii < _num; ++ii)
		{
			if (s_dev->caps.maxVertexStreams <= _elements[ii].stream || s_dev->caps.maxVertexElements <= _elements[ii].location || !isFormatSupported(_elements[ii].format, FormatUse::Vertex) )
			{
				message("createInputLayout: element %u is not supported (location %u, stream %u, format %d)", ii, _elements[ii].location, _elements[ii].stream, _elements[ii].format);
				delete layout;
				return NULL;
			}
			layout->elements.push_back(_elements[ii]);
			layout->streams |= 1u << _elements[ii].stream;
		}
		return layout;
	}

	void destroy(InputLayout* _layout) { if (NULL != _layout && NULL != s_dev) { _layout->release(); } }

	// ---- State objects

	namespace
	{
		template<typename State, typename Desc>
		State* intern(std::unordered_map<std::string, State*>& _map, const std::string& _key, const Desc& _desc)
		{
			std::lock_guard<std::mutex> lock(caches().stateMutex);
			State*& state = _map[_key];
			if (NULL == state) { state = new State{ uint32_t(_map.size() ), _desc }; }
			return state;
		}
	}

	BlendState* createBlendState(const BlendDesc& _desc)
	{
		static_assert(sizeof(BlendDesc) == 4 + 8 * kMaxColorTargets, "no padding");
		return NULL == s_dev ? NULL : intern(caches().blends, std::string( (const char*)&_desc, sizeof(_desc) ), _desc);
	}

	RasterState* createRasterState(const RasterDesc& _desc)
	{
		const uint8_t bytes[] = { _desc.wireframe, _desc.cull, _desc.frontCounterClockwise, _desc.depthClip, _desc.scissor };
		const float  floats[] = { _desc.depthBiasClamp, _desc.slopeScaledDepthBias };
		std::string key( (const char*)bytes, sizeof(bytes) );
		key.append( (const char*)floats, sizeof(floats) );
		key.append( (const char*)&_desc.depthBias, sizeof(_desc.depthBias) );
		return NULL == s_dev ? NULL : intern(caches().rasters, key, _desc);
	}

	DepthState* createDepthState(const DepthDesc& _desc)
	{
		static_assert(sizeof(DepthDesc) == 14, "no padding");
		return NULL == s_dev ? NULL : intern(caches().depths, std::string( (const char*)&_desc, sizeof(_desc) ), _desc);
	}

	void destroy(BlendState*)  {} // they stay until bgfx::shutdown
	void destroy(RasterState*) {}
	void destroy(DepthState*)  {}

	const BlendState*  defaultBlend()  { static const BlendState  s_state{ 0, BlendDesc() };  return &s_state; }
	const RasterState* defaultRaster() { static const RasterState s_state{ 0, RasterDesc() }; return &s_state; }
	const DepthState*  defaultDepth()  { static const DepthState  s_state{ 0, DepthDesc() };  return &s_state; }

	// ---- Render passes

	VkImageLayout depthLayout(uint32_t _readOnly)
	{
		switch (_readOnly & 3)
		{
		case 1:  return VK_IMAGE_LAYOUT_DEPTH_READ_ONLY_STENCIL_ATTACHMENT_OPTIMAL;
		case 2:  return VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_STENCIL_READ_ONLY_OPTIMAL;
		case 3:  return VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
		default: return VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
		}
	}

	VkRenderPass getRenderPass(const PassKey& _key)
	{
		Caches& cc = caches();
		std::lock_guard<std::mutex> lock(cc.passMutex);
		VkRenderPass& pass = cc.passes[_key];

		if (VK_NULL_HANDLE != pass)
		{
			return pass;
		}

		VkAttachmentDescription attachments[kMaxColorTargets * 2 + 1] = {};
		VkAttachmentReference   colors[kMaxColorTargets];
		VkAttachmentReference   depth   = { VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_UNDEFINED };
		VkAttachmentReference   resolves[kMaxColorTargets];
		uint32_t num = 0;

		for (uint32_t ii = 0; ii < _key.formats.num; ++ii)
		{
			colors[ii] = { VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_UNDEFINED };

			if (VK_FORMAT_UNDEFINED != _key.formats.colors[ii])
			{
				colors[ii] = { num, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
				attachments[num++] = { 0, _key.formats.colors[ii], vkSamples(_key.formats.samples), VkAttachmentLoadOp(_key.colorLoad[ii]), 0 != (_key.dropColors & (1 << ii) ) ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE
					, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
			}
		}
		if (VK_FORMAT_UNDEFINED != _key.formats.depth)
		{
			const VkImageLayout layout = depthLayout(_key.readOnly);
			const auto store = [&](uint32_t _part) { return s_dev->storeNone && 0 != (_key.readOnly & _part) ? VK_ATTACHMENT_STORE_OP_NONE_EXT : 0 != (_key.dropDepth & _part) ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE; };
			depth = { num, layout };
			attachments[num++] = { 0, _key.formats.depth, vkSamples(_key.formats.samples), VkAttachmentLoadOp(_key.depthLoad), store(1)
				, VkAttachmentLoadOp(_key.stencilLoad), store(2), layout, layout };
		}
		for (uint32_t ii = 0; ii < _key.formats.num; ++ii)
		{
			resolves[ii] = { VK_ATTACHMENT_UNUSED, VK_IMAGE_LAYOUT_UNDEFINED };
			if (0 == (_key.resolve & (1 << ii) ) ) { continue; }
			resolves[ii] = { num, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
			attachments[num++] = { 0, _key.formats.colors[ii], VK_SAMPLE_COUNT_1_BIT, 0 != _key.resolveLoad ? VK_ATTACHMENT_LOAD_OP_LOAD : VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_STORE
				, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
		}

		VkSubpassDescription subpass = {};
		subpass.pipelineBindPoint       = VK_PIPELINE_BIND_POINT_GRAPHICS;
		subpass.colorAttachmentCount    = _key.formats.num;
		subpass.pColorAttachments       = colors;
		subpass.pResolveAttachments     = 0 != _key.resolve ? resolves : NULL;
		subpass.pDepthStencilAttachment = VK_ATTACHMENT_UNUSED != depth.attachment ? &depth : NULL;

		VkRenderPassCreateInfo rpci = { VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, NULL, 0, num, attachments, 1, &subpass, 0, NULL };
		check(vkCreateRenderPass(s_dev->host.device, &rpci, s_dev->host.allocator, &pass), "vkCreateRenderPass");
		return pass;
	}

	// ---- Pipelines

	namespace
	{
		VkBlendFactor blendFactor(Blend::Enum _blend)
		{
			static const VkBlendFactor s_factors[] =
			{
				VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
				VK_BLEND_FACTOR_DST_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR, VK_BLEND_FACTOR_SRC_ALPHA_SATURATE,
				VK_BLEND_FACTOR_CONSTANT_COLOR, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR,
				VK_BLEND_FACTOR_SRC1_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR, VK_BLEND_FACTOR_SRC1_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA,
			};
			return s_factors[_blend];
		}

		VkStencilOp stencilOp(StencilOp::Enum _op)
		{
			static const VkStencilOp s_ops[] =
			{
				VK_STENCIL_OP_KEEP, VK_STENCIL_OP_ZERO, VK_STENCIL_OP_REPLACE, VK_STENCIL_OP_INCREMENT_AND_CLAMP, VK_STENCIL_OP_DECREMENT_AND_CLAMP,
				VK_STENCIL_OP_INVERT, VK_STENCIL_OP_INCREMENT_AND_WRAP, VK_STENCIL_OP_DECREMENT_AND_WRAP
			};
			return s_ops[_op];
		}

		VkStencilOpState stencilFace(const StencilFace& _face, const DepthDesc& _desc, bool _readOnly)
		{
			return { stencilOp(_face.fail), stencilOp(_face.pass), stencilOp(_face.depthFail), vkCompare(_face.compare), _desc.stencilReadMask, _readOnly ? 0u : _desc.stencilWriteMask, 0 };
		}

		void vertexInput(const GraphicsKey& _key, const Shader* _shader, const InputLayout* _layout, Pipeline* _pipeline
			, std::vector<VkVertexInputBindingDescription>& _bindings, std::vector<VkVertexInputAttributeDescription>& _attributes, std::vector<VkVertexInputBindingDivisorDescriptionEXT>& _divisors)
		{
			uint32_t missing = _shader->info.inputs;

			for (uint32_t ii = 0; NULL != _layout && ii < _layout->elements.size(); ++ii)
			{
				const VertexElement& element = _layout->elements[ii];

				if (0 == (missing & (1u << element.location) ) )
				{
					continue; // the shader does not read it
				}
				missing &= ~(1u << element.location);
				_attributes.push_back({ element.location, element.stream, vkFormat(element.format), element.offset });

				if (0 != (_pipeline->streams & (1u << element.stream) ) )
				{
					continue;
				}
				_pipeline->streams |= 1u << element.stream;
				const uint32_t stride = 0xffff == _key.strides[element.stream] ? 0 : _key.strides[element.stream];
				_bindings.push_back({ element.stream, stride, element.instance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX });

				if (element.instance && 1 != element.stepRate && s_dev->divisor)
				{
					_divisors.push_back({ element.stream, element.stepRate });
				}
			}

			if (0 == missing)
			{
				return;
			}

			// Direct3D gives zero to an input nobody feeds.
			int32_t binding = 0;
			while (binding < int32_t(s_dev->caps.maxVertexStreams) && 0 != (_pipeline->streams & (1u << binding) ) ) { ++binding; }

			if (binding < int32_t(s_dev->caps.maxVertexStreams) )
			{
				_pipeline->zeroBinding = binding;
				_bindings.push_back({ uint32_t(binding), 0, VK_VERTEX_INPUT_RATE_VERTEX });
			}
			else
			{
				message("%s: all %u vertex streams are in use and an input is fed by none: it is not zero", _shader->name.c_str(), s_dev->caps.maxVertexStreams);
				binding = 0;
			}

			for (uint32_t location = 0; location < 32; ++location)
			{
				if (0 != (missing & (1u << location) ) )
				{
					static const VkFormat s_formats[] = { VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_R32G32B32A32_UINT, VK_FORMAT_R32G32B32A32_SINT };
					_attributes.push_back({ location, uint32_t(binding), s_formats[_shader->info.inputNumeric[location] ], 0 });
				}
			}
		}

		Pipeline newPipeline(const GraphicsKey& _key, Shader* const _shaders[3], const InputLayout* _layout, const BlendState* _blend, const RasterState* _raster, const DepthState* _depth)
		{
			Pipeline result;
			std::vector<const SetLayout*> sets;
			VkPipelineShaderStageCreateInfo stages[3];
			uint32_t numStages = 0;

			for (uint32_t ii = 0; ii < 3; ++ii)
			{
				if (NULL == _shaders[ii])
				{
					sets.push_back(getSetLayout(Stage::Vertex, {}, {}) );
					continue;
				}
				sets.push_back(_shaders[ii]->setLayout);
				stages[numStages++] = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, stageFlag(_shaders[ii]->stage), _shaders[ii]->module, _shaders[ii]->entryPoint.c_str(), NULL };
			}
			result.layout = getPipelineLayout(sets);

			std::vector<VkVertexInputBindingDescription>           bindings;
			std::vector<VkVertexInputAttributeDescription>         attributes;
			std::vector<VkVertexInputBindingDivisorDescriptionEXT> divisors;
			vertexInput(_key, _shaders[0], _layout, &result, bindings, attributes, divisors);

			VkPipelineVertexInputDivisorStateCreateInfoEXT pvidsci = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_DIVISOR_STATE_CREATE_INFO_EXT, NULL, uint32_t(divisors.size() ), divisors.data() };
			VkPipelineVertexInputStateCreateInfo pvisci = { VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, divisors.empty() ? NULL : &pvidsci, 0
				, uint32_t(bindings.size() ), bindings.data(), uint32_t(attributes.size() ), attributes.data() };

			static const VkPrimitiveTopology s_topology[] =
			{
				VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
				VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY, VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY,
				VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP_WITH_ADJACENCY
			};
			const bool strip = Topology::LineStrip == _key.topology || Topology::TriangleStrip == _key.topology || Topology::LineStripAdj == _key.topology || Topology::TriangleStripAdj == _key.topology;
			VkPipelineInputAssemblyStateCreateInfo piasci = { VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, NULL, 0, s_topology[_key.topology], strip };
			VkPipelineViewportStateCreateInfo pvsci = { VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, NULL, 0, _key.viewports, NULL, _key.viewports, NULL };

			const RasterDesc& rd = _raster->desc;
			VkPipelineRasterizationStateCreateInfo prsci = { VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
			prsci.depthClampEnable        = !rd.depthClip && has(Feature::DepthClamp);
			prsci.polygonMode             = rd.wireframe && has(Feature::Wireframe) ? VK_POLYGON_MODE_LINE : VK_POLYGON_MODE_FILL;
			prsci.cullMode                = Cull::None == rd.cull ? VK_CULL_MODE_NONE : Cull::Front == rd.cull ? VK_CULL_MODE_FRONT_BIT : VK_CULL_MODE_BACK_BIT;
			prsci.frontFace               = rd.frontCounterClockwise ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
			prsci.depthBiasEnable         = 0 != rd.depthBias || 0.0f != rd.slopeScaledDepthBias;
			prsci.depthBiasConstantFactor = float(rd.depthBias);
			prsci.depthBiasClamp          = has(Feature::DepthBiasClamp) ? rd.depthBiasClamp : 0.0f;
			prsci.depthBiasSlopeFactor    = rd.slopeScaledDepthBias;
			prsci.lineWidth               = 1.0f;

			const VkSampleMask sampleMask = _key.sampleMask;
			VkPipelineMultisampleStateCreateInfo pmsci = { VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
			pmsci.rasterizationSamples  = vkSamples(_key.formats.samples);
			pmsci.pSampleMask           = &sampleMask;
			pmsci.alphaToCoverageEnable = _blend->desc.alphaToCoverage;

			const DepthDesc& dd = _depth->desc;
			const bool stencilReadOnly = 0 != (_key.readOnly & 2);
			VkPipelineDepthStencilStateCreateInfo pdssci = { VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
			pdssci.depthTestEnable   = dd.depthEnable;
			pdssci.depthWriteEnable  = dd.depthEnable && dd.depthWrite && 0 == (_key.readOnly & 1);
			pdssci.depthCompareOp    = vkCompare(dd.depthCompare);
			pdssci.stencilTestEnable = dd.stencilEnable;
			pdssci.front             = stencilFace(dd.front, dd, stencilReadOnly);
			pdssci.back              = stencilFace(dd.back,  dd, stencilReadOnly);

			const uint32_t outputs = NULL == _shaders[2] ? 0 : _shaders[2]->info.outputs;
			VkPipelineColorBlendAttachmentState blends[kMaxColorTargets] = {};
			for (uint32_t ii = 0; ii < _key.formats.num; ++ii)
			{
				static const VkBlendOp s_ops[] = { VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_REVERSE_SUBTRACT, VK_BLEND_OP_MIN, VK_BLEND_OP_MAX };
				const TargetBlend& tb = _blend->desc.target[_blend->desc.independent && has(Feature::IndependentBlend) ? ii : 0];
				blends[ii].blendEnable         = tb.enable && !_blend->desc.logicEnable;
				blends[ii].srcColorBlendFactor = blendFactor(tb.src);
				blends[ii].dstColorBlendFactor = blendFactor(tb.dst);
				blends[ii].colorBlendOp        = s_ops[tb.op];
				blends[ii].srcAlphaBlendFactor = blendFactor(tb.srcAlpha);
				blends[ii].dstAlphaBlendFactor = blendFactor(tb.dstAlpha);
				blends[ii].alphaBlendOp        = s_ops[tb.opAlpha];
				// A target the shader has no output for keeps what it has. Without independent blending they must all be equal: only when it has none at all.
				blends[ii].colorWriteMask      = 0 != (outputs & (has(Feature::IndependentBlend) ? 1u << ii : (1u << _key.formats.num) - 1) ) ? tb.writeMask : 0;
			}

			static const VkLogicOp s_logic[] =
			{
				VK_LOGIC_OP_CLEAR, VK_LOGIC_OP_SET, VK_LOGIC_OP_COPY, VK_LOGIC_OP_COPY_INVERTED, VK_LOGIC_OP_NO_OP, VK_LOGIC_OP_INVERT, VK_LOGIC_OP_AND, VK_LOGIC_OP_NAND, VK_LOGIC_OP_OR,
				VK_LOGIC_OP_NOR, VK_LOGIC_OP_XOR, VK_LOGIC_OP_EQUIVALENT, VK_LOGIC_OP_AND_REVERSE, VK_LOGIC_OP_AND_INVERTED, VK_LOGIC_OP_OR_REVERSE, VK_LOGIC_OP_OR_INVERTED
			};
			VkPipelineColorBlendStateCreateInfo pcbsci = { VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
			pcbsci.logicOpEnable   = _blend->desc.logicEnable && has(Feature::LogicOp);
			pcbsci.logicOp         = s_logic[_blend->desc.logicOp];
			pcbsci.attachmentCount = _key.formats.num;
			pcbsci.pAttachments    = blends;

			static const VkDynamicState s_dynamic[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_BLEND_CONSTANTS, VK_DYNAMIC_STATE_STENCIL_REFERENCE };
			VkPipelineDynamicStateCreateInfo pdsci = { VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, NULL, 0, 4, s_dynamic };

			PassKey pk;
			memset(&pk, 0, sizeof(pk) );
			pk.formats = _key.formats;

			VkGraphicsPipelineCreateInfo gpci = { VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
			gpci.stageCount          = numStages;
			gpci.pStages             = stages;
			gpci.pVertexInputState   = &pvisci;
			gpci.pInputAssemblyState = &piasci;
			gpci.pViewportState      = &pvsci;
			gpci.pRasterizationState = &prsci;
			gpci.pMultisampleState   = &pmsci;
			gpci.pDepthStencilState  = &pdssci;
			gpci.pColorBlendState    = &pcbsci;
			gpci.pDynamicState       = &pdsci;
			gpci.layout              = result.layout;
			gpci.renderPass          = getRenderPass(pk);

			if (!check(vkCreateGraphicsPipelines(s_dev->host.device, s_dev->pipelineCache, 1, &gpci, s_dev->host.allocator, &result.pipeline), "vkCreateGraphicsPipelines") )
			{
				message("the pipeline of %s / %s was refused: its draws are left out", _shaders[0]->name.c_str(), NULL == _shaders[2] ? "-" : _shaders[2]->name.c_str() );
				result.pipeline = VK_NULL_HANDLE;
			}
			++s_dev->pipelines;
			return result;
		}
	}

	const Pipeline* getPipeline(const GraphicsKey& _key, Shader* const _shaders[3], const InputLayout* _layout, const BlendState* _blend, const RasterState* _raster, const DepthState* _depth)
	{
		Caches& cc = caches();
		{
			std::lock_guard<std::mutex> lock(cc.pipelineMutex);
			const auto it = cc.pipelines.find(_key);
			if (it != cc.pipelines.end() ) { return &it->second; }
		}

		// Without the lock: the driver takes its time, and the other threads go on.
		const Pipeline pipeline = newPipeline(_key, _shaders, _layout, _blend, _raster, _depth);

		std::lock_guard<std::mutex> lock(cc.pipelineMutex);
		const auto added = cc.pipelines.emplace(_key, pipeline);
		if (!added.second && VK_NULL_HANDLE != pipeline.pipeline)
		{
			vkDestroyPipeline(s_dev->host.device, pipeline.pipeline, s_dev->host.allocator); // another thread was first
		}
		return &added.first->second;
	}

	VkPipeline getComputePipeline(Shader* _shader)
	{
		const uint64_t have = _shader->computePipeline.load();

		if (0 != have)
		{
			return VkPipeline(have);
		}

		VkComputePipelineCreateInfo cpci = { VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
		cpci.stage  = { VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, NULL, 0, VK_SHADER_STAGE_COMPUTE_BIT, _shader->module, _shader->entryPoint.c_str(), NULL };
		cpci.layout = _shader->pipelineLayout;

		VkPipeline pipeline = VK_NULL_HANDLE;
		if (!check(vkCreateComputePipelines(s_dev->host.device, s_dev->pipelineCache, 1, &cpci, s_dev->host.allocator, &pipeline), "vkCreateComputePipelines") )
		{
			return VK_NULL_HANDLE;
		}
		++s_dev->pipelines;

		uint64_t expected = 0;
		if (!_shader->computePipeline.compare_exchange_strong(expected, uint64_t(pipeline) ) )
		{
			vkDestroyPipeline(s_dev->host.device, pipeline, s_dev->host.allocator);
			return VkPipeline(expected);
		}
		return pipeline;
	}

	void destroyPipelines()
	{
		const VkDevice device = s_dev->host.device;
		const VkAllocationCallbacks* allocator = s_dev->host.allocator;
		Caches& cc = caches();

		for (auto& item : cc.pipelines) { vkDestroyPipeline(device, item.second.pipeline, allocator); }
		for (auto& item : cc.passes)    { vkDestroyRenderPass(device, item.second, allocator); }
		for (auto& item : cc.layouts)   { vkDestroyPipelineLayout(device, item.second, allocator); }
		for (auto& item : cc.sets)      { vkDestroyDescriptorSetLayout(device, item.second->layout, allocator); }
		for (auto& item : cc.blends)    { delete item.second; }
		for (auto& item : cc.rasters)   { delete item.second; }
		for (auto& item : cc.depths)    { delete item.second; }
		cc.pipelines.clear();
		cc.passes.clear();
		cc.layouts.clear();
		cc.sets.clear();
		cc.blends.clear();
		cc.rasters.clear();
		cc.depths.clear();
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
