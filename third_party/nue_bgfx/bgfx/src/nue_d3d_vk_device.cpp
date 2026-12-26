/*
 * nue::d3d on Vulkan: the driver's functions, what the device can do, memory, and work given to the GPU. See nue_d3d_vk.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk.h"

#include <algorithm>
#include <stdarg.h>
#include <stdio.h>

namespace bgfx { namespace nue { namespace d3d
{
#define NUE_VK_DEFINE(_name) PFN_##_name _name = NULL;
	NUE_VK_INSTANCE_FUNCTIONS(NUE_VK_DEFINE)
	NUE_VK_DEVICE_FUNCTIONS(NUE_VK_DEFINE)
	NUE_VK_OPTIONAL_FUNCTIONS(NUE_VK_DEFINE)
#undef NUE_VK_DEFINE

	Device* s_dev = NULL;

	namespace
	{
		Options s_options;
		Caps    s_noCaps = [] { Caps caps; memset(&caps, 0, sizeof(caps) ); caps.reason = "bgfx is not running, or its renderer is not Vulkan"; return caps; }();
		std::recursive_mutex  s_queueMutex;
		std::atomic<uint32_t> s_validationErrors{ 0 };

		// What vulkanChooseFeatures turned on, for vulkanAddExtensions and vulkanAttach.
		struct Chosen
		{
			std::vector<const char*> extensions;
			bool divisor = false, nullDescriptors = false, drawParameters = false, robust = false, mirrorClamp = false, minMax = false, formatList = false, storeNone = false;
		} s_chosen;

		VkPhysicalDeviceVertexAttributeDivisorFeaturesEXT s_divisorFeatures;
		VkPhysicalDeviceRobustness2FeaturesEXT            s_robustness2Features;
		VkPhysicalDeviceShaderDrawParametersFeatures      s_drawParametersFeatures;

		bool loadFunctions(const VulkanHost& _host)
		{
			bool ok = true;
#define NUE_VK_LOAD(_name) _name = (PFN_##_name)_host.getInstanceProcAddr(_host.instance, #_name); ok &= NULL != _name;
			NUE_VK_INSTANCE_FUNCTIONS(NUE_VK_LOAD)
#undef NUE_VK_LOAD
			if (!ok || VK_NULL_HANDLE == _host.device)
			{
				return ok;
			}
#define NUE_VK_LOAD(_name) _name = (PFN_##_name)vkGetDeviceProcAddr(_host.device, #_name); ok &= NULL != _name;
			NUE_VK_DEVICE_FUNCTIONS(NUE_VK_LOAD)
#undef NUE_VK_LOAD
			// Optional ones: of extensions that may be off; asking the instance is allowed for all of them.
#define NUE_VK_LOAD(_name) _name = (PFN_##_name)vkGetDeviceProcAddr(_host.device, #_name);
			NUE_VK_OPTIONAL_FUNCTIONS(NUE_VK_LOAD)
#undef NUE_VK_LOAD
			return ok;
		}
	}

	// ---- Called by renderer_vk.cpp

	void setOptions(const Options& _options) { s_options = _options; }
	bool vulkanWantsValidation()             { return s_options.validation; }
	bool validationActive()                  { return NULL != s_dev && s_dev->host.validation; }

	void vulkanMessage(VkDebugReportFlagsEXT _flags, const char* _message)
	{
		if (!s_options.validation)
		{
			return;
		}

		const bool error = 0 != (_flags & VK_DEBUG_REPORT_ERROR_BIT_EXT);
		s_validationErrors += error ? 1 : 0;
		message("Vulkan %s: %s", error ? "error" : "warning", _message);
	}

	void vulkanChooseFeatures(const VulkanHost& _host, const VkPhysicalDeviceFeatures& _supported, VkPhysicalDeviceFeatures& _features, const void*& _next)
	{
		s_chosen = Chosen();
		VulkanHost host = _host;
		host.device = VK_NULL_HANDLE;

		if (!loadFunctions(host) )
		{
			return;
		}

#define NUE_ON(_name) _features._name = _supported._name
		NUE_ON(imageCubeArray);
		NUE_ON(independentBlend);
		NUE_ON(sampleRateShading);
		NUE_ON(dualSrcBlend);
		NUE_ON(logicOp);
		NUE_ON(multiDrawIndirect);
		NUE_ON(drawIndirectFirstInstance);
		NUE_ON(depthBiasClamp);
		NUE_ON(multiViewport);
		NUE_ON(textureCompressionASTC_LDR);
		NUE_ON(shaderTessellationAndGeometryPointSize);
		NUE_ON(shaderStorageImageMultisample);
		NUE_ON(shaderStorageImageReadWithoutFormat);
		NUE_ON(shaderStorageImageWriteWithoutFormat);
		NUE_ON(shaderUniformBufferArrayDynamicIndexing);
		NUE_ON(shaderSampledImageArrayDynamicIndexing);
		NUE_ON(shaderStorageBufferArrayDynamicIndexing);
		NUE_ON(shaderStorageImageArrayDynamicIndexing);
		NUE_ON(shaderFloat64);
		NUE_ON(shaderInt64);
		NUE_ON(shaderInt16);
#undef NUE_ON

		if (s_options.robustBuffers)
		{
			_features.robustBufferAccess = _supported.robustBufferAccess;
			s_chosen.robust = _supported.robustBufferAccess;
		}

		VkPhysicalDeviceProperties properties;
		vkGetPhysicalDeviceProperties(_host.physicalDevice, &properties);

		if (VK_API_VERSION_1_1 > properties.apiVersion)
		{
			return;
		}

		uint32_t num = 0;
		vkEnumerateDeviceExtensionProperties(_host.physicalDevice, NULL, &num, NULL);
		std::vector<VkExtensionProperties> list(num);
		vkEnumerateDeviceExtensionProperties(_host.physicalDevice, NULL, &num, list.data() );

		const auto extension = [&](const char* _name)
		{
			for (const VkExtensionProperties& ep : list)
			{
				if (0 == strcmp(ep.extensionName, _name) )
				{
					return true;
				}
			}
			return false;
		};
		const bool hasDivisor     = extension(VK_EXT_VERTEX_ATTRIBUTE_DIVISOR_EXTENSION_NAME);
		const bool hasRobustness2 = extension(VK_EXT_ROBUSTNESS_2_EXTENSION_NAME);

		s_divisorFeatures        = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VERTEX_ATTRIBUTE_DIVISOR_FEATURES_EXT };
		s_robustness2Features    = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ROBUSTNESS_2_FEATURES_EXT };
		s_drawParametersFeatures = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_DRAW_PARAMETERS_FEATURES };

		VkPhysicalDeviceFeatures2 features2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
		features2.pNext = &s_drawParametersFeatures;

		if (hasDivisor)
		{
			s_divisorFeatures.pNext = features2.pNext;
			features2.pNext = &s_divisorFeatures;
		}
		if (hasRobustness2)
		{
			s_robustness2Features.pNext = features2.pNext;
			features2.pNext = &s_robustness2Features;
		}

		vkGetPhysicalDeviceFeatures2(_host.physicalDevice, &features2);

		const auto chain = [&](auto& _struct) { _struct.pNext = const_cast<void*>(_next); _next = &_struct; };

		if (s_drawParametersFeatures.shaderDrawParameters)
		{
			chain(s_drawParametersFeatures);
			s_chosen.drawParameters = true;
		}
		if (hasDivisor && s_divisorFeatures.vertexAttributeInstanceRateDivisor)
		{
			chain(s_divisorFeatures);
			s_chosen.extensions.push_back(VK_EXT_VERTEX_ATTRIBUTE_DIVISOR_EXTENSION_NAME);
			s_chosen.divisor = true;
		}
		if (hasRobustness2 && s_robustness2Features.nullDescriptor)
		{
			// robustBufferAccess2 is only allowed with robustBufferAccess
			s_robustness2Features.robustBufferAccess2 = s_robustness2Features.robustBufferAccess2 && _features.robustBufferAccess;
			s_robustness2Features.robustImageAccess2  = VK_FALSE;
			chain(s_robustness2Features);
			s_chosen.extensions.push_back(VK_EXT_ROBUSTNESS_2_EXTENSION_NAME);
			s_chosen.nullDescriptors = true;
		}
		if (extension(VK_KHR_SAMPLER_MIRROR_CLAMP_TO_EDGE_EXTENSION_NAME) )
		{
			s_chosen.extensions.push_back(VK_KHR_SAMPLER_MIRROR_CLAMP_TO_EDGE_EXTENSION_NAME);
			s_chosen.mirrorClamp = true;
		}
		if (extension(VK_EXT_SAMPLER_FILTER_MINMAX_EXTENSION_NAME) )
		{
			s_chosen.extensions.push_back(VK_EXT_SAMPLER_FILTER_MINMAX_EXTENSION_NAME);
			s_chosen.minMax = true;
		}
		if (extension(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME) )
		{
			s_chosen.extensions.push_back(VK_KHR_IMAGE_FORMAT_LIST_EXTENSION_NAME);
			s_chosen.formatList = true;
		}
		if (extension(VK_EXT_LOAD_STORE_OP_NONE_EXTENSION_NAME) )
		{
			s_chosen.extensions.push_back(VK_EXT_LOAD_STORE_OP_NONE_EXTENSION_NAME);
			s_chosen.storeNone = true;
		}
	}

	void vulkanAddExtensions(const char** _names, uint32_t& _num, uint32_t _max)
	{
		for (const char* name : s_chosen.extensions)
		{
			bool already = false;

			for (uint32_t ii = 0; ii < _num; ++ii)
			{
				already |= 0 == strcmp(_names[ii], name);
			}
			if (!already && _num < _max)
			{
				_names[_num++] = name;
			}
		}
	}

	/// What Vulkan promises of every device (Options::minimumLimits). None of it is more than this device has.
	static VkPhysicalDeviceLimits minimumLimits(VkPhysicalDeviceLimits _limits)
	{
		_limits.maxImageDimension2D                   = 4096;
		_limits.maxImageDimension3D                   = 256;
		_limits.maxImageArrayLayers                   = 256;
		_limits.maxTexelBufferElements                = 65536;
		_limits.maxUniformBufferRange                 = 16384;
		_limits.maxStorageBufferRange                 = 1 << 27;
		_limits.maxBoundDescriptorSets                = 4;
		_limits.maxPerStageDescriptorSamplers         = 16;
		_limits.maxPerStageDescriptorUniformBuffers   = 12;
		_limits.maxPerStageDescriptorStorageBuffers   = 4;
		_limits.maxPerStageDescriptorSampledImages    = 16;
		_limits.maxPerStageDescriptorStorageImages    = 4;
		_limits.maxPerStageResources                  = 128;
		_limits.maxVertexInputAttributes              = 16;
		_limits.maxVertexInputBindings                = 16;
		_limits.maxVertexInputBindingStride           = 2048;
		_limits.maxColorAttachments                   = 4;
		_limits.maxComputeSharedMemorySize            = 16384;
		_limits.maxComputeWorkGroupInvocations        = 128;
		_limits.minUniformBufferOffsetAlignment       = 256;
		_limits.minStorageBufferOffsetAlignment       = 256;
		_limits.minTexelBufferOffsetAlignment         = 256;
		_limits.maxSamplerAnisotropy                  = 1.0f;
		_limits.maxSamplerLodBias                     = 2.0f;
		_limits.framebufferColorSampleCounts          = VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_4_BIT;
		_limits.framebufferDepthSampleCounts          = VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_4_BIT;
		for (uint32_t ii = 0; ii < 3; ++ii)
		{
			_limits.maxComputeWorkGroupCount[ii] = 65535;
			_limits.maxComputeWorkGroupSize[ii]  = 2 > ii ? 128 : 64;
		}
		return _limits;
	}

	static void fillCaps(bool _borderColors, bool _layerFromVertex, bool _indirectCount)
	{
		Device& dev = *s_dev;
		const VkPhysicalDeviceLimits    limits   = s_options.minimumLimits ? minimumLimits(dev.properties.limits) : dev.properties.limits;
		const VkPhysicalDeviceFeatures& features = dev.host.features;
		Caps& caps = dev.caps;

		uint32_t num = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(dev.host.physicalDevice, &num, NULL);
		std::vector<VkQueueFamilyProperties> families(num);
		vkGetPhysicalDeviceQueueFamilyProperties(dev.host.physicalDevice, &num, families.data() );
		const uint32_t timestampBits = dev.host.queueFamily < num ? families[dev.host.queueFamily].timestampValidBits : 0;
		dev.timestampMask = 64 <= timestampBits ? ~UINT64_C(0) : (UINT64_C(1) << timestampBits) - 1;

		const auto feature = [&](bool _have, uint32_t _bit) { caps.features |= _have ? _bit : 0; };
		feature(features.geometryShader,           Feature::GeometryShader);
		feature(features.independentBlend,         Feature::IndependentBlend);
		feature(features.dualSrcBlend,             Feature::DualSourceBlend);
		feature(features.logicOp,                  Feature::LogicOp);
		feature(features.multiViewport,            Feature::MultiViewport);
		feature(_layerFromVertex,                  Feature::LayerFromVertex);
		feature(features.depthClamp,               Feature::DepthClamp);
		feature(features.depthBiasClamp,           Feature::DepthBiasClamp);
		feature(features.fillModeNonSolid,         Feature::Wireframe);
		feature(_borderColors,                     Feature::CustomBorderColor);
		feature(s_chosen.divisor && s_divisorFeatures.vertexAttributeInstanceRateZeroDivisor, Feature::InstanceStepRate);
		feature(s_chosen.drawParameters,           Feature::DrawParameters);
		feature(features.shaderStorageImageReadWithoutFormat && features.shaderStorageImageWriteWithoutFormat, Feature::StorageFormatless);
		feature(features.fragmentStoresAndAtomics, Feature::GraphicsStorage);
		feature(features.vertexPipelineStoresAndAtomics, Feature::VertexStorage);
		feature(features.occlusionQueryPrecise,    Feature::PreciseOcclusion);
		feature(0 != timestampBits && 0.0f < limits.timestampPeriod, Feature::Timestamps);
		feature(_indirectCount && NULL != vkCmdDrawIndirectCountKHR && NULL != vkCmdDrawIndexedIndirectCountKHR, Feature::IndirectCount);
		feature(features.imageCubeArray,           Feature::CubeArray);
		feature(s_chosen.nullDescriptors,          Feature::NullDescriptors);
		feature(s_chosen.robust,                   Feature::RobustBuffers);
		feature(features.shaderSampledImageArrayDynamicIndexing && features.shaderUniformBufferArrayDynamicIndexing && features.shaderStorageBufferArrayDynamicIndexing, Feature::ResourceIndexing);
		feature(features.sampleRateShading,        Feature::SampleRateShading);
		feature(s_chosen.minMax,                   Feature::MinMaxFilter);
		feature(features.textureCompressionBC,     Feature::TextureBc);
		feature(features.textureCompressionETC2,   Feature::TextureEtc2);
		feature(features.textureCompressionASTC_LDR, Feature::TextureAstc);
		caps.features &= ~s_options.disableFeatures;

		dev.disabled        = s_options.disableFeatures;
		dev.divisor         = s_chosen.divisor && 0 != (caps.features & Feature::InstanceStepRate);
		dev.nullDescriptors = 0 != (caps.features & Feature::NullDescriptors);
		dev.anyBorder       = 0 != (caps.features & Feature::CustomBorderColor);
		dev.mirrorClamp     = s_chosen.mirrorClamp;
		dev.formatList      = s_chosen.formatList;
		dev.storeNone       = s_chosen.storeNone;

		// The limits per set and for all stages together count too: a stage gets its fair share of those when they are smaller.
		const uint32_t stages = 2;
		const auto perStage = [&](uint32_t _stage, uint32_t _set) { return std::min(_stage, std::max(1u, _set / stages) ); };
		caps.maxTexturesPerStage        = perStage(limits.maxPerStageDescriptorSampledImages, limits.maxDescriptorSetSampledImages);
		caps.maxSamplersPerStage        = perStage(limits.maxPerStageDescriptorSamplers, limits.maxDescriptorSetSamplers);
		caps.maxConstantBuffersPerStage = perStage(limits.maxPerStageDescriptorUniformBuffers, limits.maxDescriptorSetUniformBuffers);
		caps.maxStorageBuffersPerStage  = perStage(limits.maxPerStageDescriptorStorageBuffers, limits.maxDescriptorSetStorageBuffers);
		caps.maxStorageTexturesPerStage = perStage(limits.maxPerStageDescriptorStorageImages, limits.maxDescriptorSetStorageImages);
		caps.maxResourcesPerStage       = limits.maxPerStageResources;
		caps.maxConstantBufferSize      = limits.maxUniformBufferRange;
		caps.maxStorageBufferSize       = limits.maxStorageBufferRange;
		caps.maxTexelBufferElements     = limits.maxTexelBufferElements;
		caps.maxDescriptorSets          = limits.maxBoundDescriptorSets;
		caps.constantBufferAlign        = uint32_t(std::max<uint64_t>(4, std::max(limits.minUniformBufferOffsetAlignment, limits.minStorageBufferOffsetAlignment) ) ); // a power of two each
		caps.storageBufferAlign         = uint32_t(std::max<uint64_t>(4, limits.minStorageBufferOffsetAlignment) );
		caps.texelBufferAlign           = uint32_t(std::max<uint64_t>(1, limits.minTexelBufferOffsetAlignment) );
		caps.copyRowAlign               = uint32_t(std::max<uint64_t>(1, limits.optimalBufferCopyRowPitchAlignment) );
		caps.maxVertexStreams           = std::min(limits.maxVertexInputBindings, kMaxVertexStreams);
		caps.maxVertexElements          = std::min(limits.maxVertexInputAttributes, kMaxVertexElements);
		caps.maxVertexStride            = limits.maxVertexInputBindingStride;
		caps.maxColorTargets            = std::min(limits.maxColorAttachments, kMaxColorTargets);
		caps.maxViewports               = 0 != (caps.features & Feature::MultiViewport) ? std::min(limits.maxViewports, kMaxViewports) : 1;
		caps.maxTextureSize             = limits.maxImageDimension2D;
		caps.maxTextureLayers           = limits.maxImageArrayLayers;
		caps.maxTextureSize3d           = limits.maxImageDimension3D;
		caps.maxAnisotropy              = features.samplerAnisotropy ? uint32_t(limits.maxSamplerAnisotropy) : 1;
		caps.maxLodBias                 = limits.maxSamplerLodBias;
		caps.colorSampleCounts          = limits.framebufferColorSampleCounts;
		caps.depthSampleCounts          = limits.framebufferDepthSampleCounts;
		caps.maxComputeInvocations      = limits.maxComputeWorkGroupInvocations;
		caps.maxComputeSharedMemory     = limits.maxComputeSharedMemorySize;
		caps.timestampNs                = limits.timestampPeriod;

		for (uint32_t ii = 0; ii < 3; ++ii)
		{
			caps.maxComputeGroups[ii]    = limits.maxComputeWorkGroupCount[ii];
			caps.maxComputeGroupSize[ii] = limits.maxComputeWorkGroupSize[ii];
		}

		caps.supported = true;
		caps.reason    = "";
	}

	void vulkanAttach(const VulkanHost& _host, bool _borderColors, bool _layerFromVertex, bool _indirectCount)
	{
		if (!loadFunctions(_host) )
		{
			s_noCaps.reason = "the Vulkan driver has no Vulkan 1.1 functions";
			return;
		}

		if (_borderColors)
		{
			VkPhysicalDeviceCustomBorderColorFeaturesEXT cbcf = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_CUSTOM_BORDER_COLOR_FEATURES_EXT };
			VkPhysicalDeviceFeatures2 features2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &cbcf };
			vkGetPhysicalDeviceFeatures2(_host.physicalDevice, &features2);
			_borderColors = cbcf.customBorderColorWithoutFormat; // a sampler does not know its texture
		}

		VkPhysicalDeviceProperties properties;
		vkGetPhysicalDeviceProperties(_host.physicalDevice, &properties);

		if (VK_API_VERSION_1_1 > properties.apiVersion || VK_API_VERSION_1_1 > _host.instanceApiVersion)
		{
			s_noCaps.reason = "the GPU's driver has no Vulkan 1.1";
			return;
		}

		s_dev = new Device;
		Device& dev = *s_dev;
		dev.host       = _host;
		dev.properties = properties;
		memset(&dev.caps, 0, sizeof(dev.caps) );
		vkGetPhysicalDeviceMemoryProperties(_host.physicalDevice, &dev.memory);
		dev.shaderStages = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | (_host.features.geometryShader ? VK_PIPELINE_STAGE_GEOMETRY_SHADER_BIT : 0);

		VkPipelineCacheCreateInfo pcci = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
		vkCreatePipelineCache(_host.device, &pcci, _host.allocator, &dev.pipelineCache);

		s_validationErrors = 0;
		fillCaps(_borderColors, _layerFromVertex, _indirectCount);
		initFormats();
	}

	const Caps& getCaps() { return NULL != s_dev ? s_dev->caps : s_noCaps; }

	bool has(uint32_t _feature) { return 0 != (s_dev->caps.features & _feature); }

	void message(const char* _format, ...)
	{
		if (NULL == g_callback)
		{
			return;
		}

		char text[2048];
		va_list args;
		va_start(args, _format);
		vsnprintf(text, sizeof(text), _format, args);
		va_end(args);
		bgfx::trace(__FILE__, uint16_t(__LINE__), "nue::d3d: %s\n", text);
	}

	bool check(VkResult _result, const char* _what)
	{
		if (0 <= _result)
		{
			return true;
		}
		if (VK_ERROR_DEVICE_LOST == _result && NULL != s_dev)
		{
			s_dev->lost = true;
		}
		message("%s failed: VkResult %d", _what, int32_t(_result) );
		return false;
	}

	// ---- Memory: blocks cut with a list of free ranges. Buffers and images are apart (bufferImageGranularity).

	struct MemoryBlock
	{
		VkDeviceMemory memory;
		uint64_t       size;
		uint8_t*       map;
		uint32_t       type;
		bool           linear;
		bool           dedicated;
		std::map<uint64_t, uint64_t> free; //!< offset, size
	};

	namespace
	{
		std::mutex s_memoryMutex;
		std::vector<std::unique_ptr<MemoryBlock>> s_blocks;

		MemoryBlock* newBlock(uint32_t _type, uint64_t _size, bool _linear, bool _dedicated)
		{
			VkMemoryAllocateInfo mai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
			mai.allocationSize  = _size;
			mai.memoryTypeIndex = _type;
			VkDeviceMemory memory = VK_NULL_HANDLE;

			if (VK_SUCCESS != vkAllocateMemory(s_dev->host.device, &mai, s_dev->host.allocator, &memory) )
			{
				return NULL;
			}

			std::unique_ptr<MemoryBlock> block(new MemoryBlock{ memory, _size, NULL, _type, _linear, _dedicated, {} });

			if (0 != (s_dev->memory.memoryTypes[_type].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
			&&  VK_SUCCESS != vkMapMemory(s_dev->host.device, memory, 0, VK_WHOLE_SIZE, 0, (void**)&block->map) )
			{
				vkFreeMemory(s_dev->host.device, memory, s_dev->host.allocator);
				return NULL;
			}

			block->free[0] = _size;
			s_dev->bytes += _size;
			s_blocks.push_back(std::move(block) );
			return s_blocks.back().get();
		}

		bool cut(MemoryBlock* _block, uint64_t _size, uint64_t _align, Allocation* _out)
		{
			for (auto it = _block->free.begin(); it != _block->free.end(); ++it)
			{
				const uint64_t begin = (it->first + _align - 1) / _align * _align;
				const uint64_t end   = it->first + it->second;

				if (begin + _size > end)
				{
					continue;
				}

				const uint64_t first = it->first;
				_block->free.erase(it);
				if (first < begin)     { _block->free[first] = begin - first; }
				if (begin + _size < end) { _block->free[begin + _size] = end - begin - _size; }

				_out->block  = _block;
				_out->memory = _block->memory;
				_out->offset = begin;
				_out->size   = _size;
				_out->map    = NULL == _block->map ? NULL : _block->map + begin;
				return true;
			}
			return false;
		}
	}

	bool allocate(const VkMemoryRequirements& _req, MemoryUse _use, bool _linear, Allocation* _out)
	{
		const VkMemoryPropertyFlags host = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
		// Wanted flags, the best first. A flag to avoid keeps the small memory both sides see free for others, and write-combined memory away from readbacks.
		struct Try { VkMemoryPropertyFlags want, avoid; };
		static const Try gpu[]      = { { VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT }, { VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0 }, { 0, 0 } };
		static const Try upload[]   = { { host, VK_MEMORY_PROPERTY_HOST_CACHED_BIT | VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT }, { host, VK_MEMORY_PROPERTY_HOST_CACHED_BIT }, { host, 0 } };
		static const Try readback[] = { { host | VK_MEMORY_PROPERTY_HOST_CACHED_BIT, 0 }, { host, 0 }, { host, 0 } };
		const Try* tries = MemoryUse::Gpu == _use ? gpu : MemoryUse::Upload == _use ? upload : readback;

		std::lock_guard<std::mutex> lock(s_memoryMutex);
		uint32_t tried = 0;

		for (uint32_t tt = 0; tt < 3; ++tt)
		{
			for (uint32_t type = 0; type < s_dev->memory.memoryTypeCount; ++type)
			{
				const VkMemoryPropertyFlags flags = s_dev->memory.memoryTypes[type].propertyFlags;

				if (0 == (_req.memoryTypeBits & (1u << type) )
				||  0 != (tried & (1u << type) )
				||  tries[tt].want != (flags & tries[tt].want)
				||  0 != (flags & tries[tt].avoid)
				||  0 != (flags & (VK_MEMORY_PROPERTY_LAZILY_ALLOCATED_BIT | VK_MEMORY_PROPERTY_PROTECTED_BIT) ) )
				{
					continue;
				}
				tried |= 1u << type;

				const uint64_t heap      = s_dev->memory.memoryHeaps[s_dev->memory.memoryTypes[type].heapIndex].size;
				const uint64_t blockSize = std::min<uint64_t>(64 << 20, std::max<uint64_t>(4 << 20, heap / 32) );

				if (_req.size * 4 <= blockSize)
				{
					for (const std::unique_ptr<MemoryBlock>& block : s_blocks)
					{
						if (block->type == type && block->linear == _linear && !block->dedicated && cut(block.get(), _req.size, _req.alignment, _out) )
						{
							return true;
						}
					}

					MemoryBlock* block = newBlock(type, blockSize, _linear, false);

					if (NULL != block && cut(block, _req.size, _req.alignment, _out) )
					{
						return true;
					}
				}

				MemoryBlock* block = newBlock(type, _req.size, _linear, true);

				if (NULL != block && cut(block, _req.size, 1, _out) )
				{
					return true;
				}
			}
		}

		message("out of memory: %llu bytes", (unsigned long long)_req.size);
		return false;
	}

	void freeAllocation(Allocation& _allocation)
	{
		if (NULL == _allocation.block)
		{
			return;
		}

		std::lock_guard<std::mutex> lock(s_memoryMutex);
		MemoryBlock* block = _allocation.block;
		auto it = block->free.emplace(_allocation.offset, _allocation.size).first;
		const auto next = std::next(it);

		if (next != block->free.end() && it->first + it->second == next->first)
		{
			it->second += next->second;
			block->free.erase(next);
		}
		if (it != block->free.begin() )
		{
			const auto prev = std::prev(it);

			if (prev->first + prev->second == it->first)
			{
				prev->second += it->second;
				block->free.erase(it);
			}
		}

		_allocation = Allocation();

		if (block->free.begin()->second != block->size)
		{
			return;
		}

		// Empty. One empty block of a kind stays, so that a resource made and destroyed every frame does not go to the driver.
		uint32_t others = 0;

		for (const std::unique_ptr<MemoryBlock>& other : s_blocks)
		{
			others += other.get() != block && other->type == block->type && other->linear == block->linear && !other->dedicated
				&& !other->free.empty() && other->free.begin()->second == other->size ? 1 : 0;
		}
		if (block->dedicated || 0 < others)
		{
			vkFreeMemory(s_dev->host.device, block->memory, s_dev->host.allocator);
			s_dev->bytes -= block->size;
			s_blocks.erase(std::find_if(s_blocks.begin(), s_blocks.end(), [&](const std::unique_ptr<MemoryBlock>& _other) { return _other.get() == block; }) );
		}
	}

	// ---- The queue

	VulkanQueueScope::VulkanQueueScope(bool _submit)
	{
		s_queueMutex.lock();

		if (_submit && NULL != s_dev)
		{
			std::lock_guard<std::mutex> lock(s_dev->sharedMutex);
			++s_dev->bgfxSubmits;
		}
	}
	VulkanQueueScope::~VulkanQueueScope() { s_queueMutex.unlock(); }

	bool vulkanIsShared(VkImage _image)
	{
		if (NULL == s_dev)
		{
			return false;
		}
		std::lock_guard<std::mutex> lock(s_dev->sharedMutex);
		return 0 != s_dev->shared.count(uint64_t(_image) );
	}

	Submission::~Submission()
	{
		if (VK_NULL_HANDLE != fence)
		{
			std::lock_guard<std::mutex> lock(s_dev->submitMutex);
			s_dev->fences.push_back(fence);
		}
	}

	void resolveQueries(Recording* _recording);

	void collect()
	{
		Device& dev = *s_dev;
		std::vector<std::shared_ptr<Submission>> done; // their last counts go away after the lock

		{
			std::lock_guard<std::mutex> lock(dev.submitMutex);

			while (!dev.pending.empty() )
			{
				const VkResult result = vkGetFenceStatus(dev.host.device, dev.pending.front()->fence);

				if (VK_NOT_READY == result)
				{
					break;
				}
				if (VK_SUCCESS != result)
				{
					check(result, "vkGetFenceStatus"); // lost: nothing runs any more
				}
				for (const Ref<Recording>& recording : dev.pending.front()->recordings) { resolveQueries(recording.ptr); }
				dev.completed = dev.pending.front()->serial;
				done.push_back(std::move(dev.pending.front() ) );
				dev.pending.pop_front();
			}
		}
		done.clear();

		std::vector<Device::Garbage> garbage;
		{
			std::lock_guard<std::mutex> lock(dev.sharedMutex);

			for (size_t ii = 0; ii < dev.garbage.size();)
			{
				if (dev.garbage[ii].after <= dev.bgfxSubmits)
				{
					garbage.push_back(dev.garbage[ii]);
					dev.garbage[ii] = dev.garbage.back();
					dev.garbage.pop_back();
				}
				else
				{
					++ii;
				}
			}
		}
		for (Device::Garbage& item : garbage)
		{
			vkDestroyImage(dev.host.device, item.image, dev.host.allocator);
			freeAllocation(item.allocation);
		}
	}

	Recording* takeRecording()
	{
		collect();
		{
			std::lock_guard<std::mutex> lock(s_dev->recordingMutex);

			if (!s_dev->recordings.empty() )
			{
				Recording* recording = s_dev->recordings.back();
				s_dev->recordings.pop_back();
				return recording;
			}
		}
		return new Recording;
	}

	static Ref<Recording> takeSetup();

	Recording* lockSetup(uint64_t _bytes)
	{
		Device& dev = *s_dev;
		dev.setupMutex.lock();

		if (dev.setup && 0 != dev.setupBytes && dev.setupBytes + _bytes > (64 << 20) )
		{
			// Do not pile up the staging memory of a loading screen that never submits.
			const Ref<Recording> full = takeSetup();
			submitRecordings(&full, 1);
		}
		if (!dev.setup)
		{
			dev.setup = Ref<Recording>::adopt(takeRecording() );
			dev.setup->begin();
		}
		dev.setupBytes += _bytes;
		return dev.setup.ptr;
	}

	void unlockSetup() { s_dev->setupMutex.unlock(); }

	/// Takes the setup recording, ready to be submitted. Under setupMutex.
	static Ref<Recording> takeSetup()
	{
		Ref<Recording> setup = std::move(s_dev->setup);
		s_dev->setup      = Ref<Recording>();
		s_dev->setupBytes = 0;
		if (setup) { setup->end(); }
		return setup;
	}

	void flushSetup()
	{
		std::lock_guard<std::mutex> lock(s_dev->setupMutex);
		const Ref<Recording> setup = takeSetup();
		if (setup) { submitRecordings(&setup, 1); }
	}

	Serial submit(const std::vector<Ref<Recording>>& _recordings)
	{
		// The setup lock is held until the queue has them: a list may use a resource whose first contents another thread's submission would take along.
		std::lock_guard<std::mutex> lock(s_dev->setupMutex);
		std::vector<Ref<Recording>> all;
		all.reserve(_recordings.size() + 1);
		const Ref<Recording> setup = takeSetup();
		if (setup) { all.push_back(setup); }
		all.insert(all.end(), _recordings.begin(), _recordings.end() );
		return submitRecordings(all.data(), uint32_t(all.size() ) );
	}

	Serial submitRecordings(const Ref<Recording>* _recordings, uint32_t _num)
	{
		Device& dev = *s_dev;
		std::shared_ptr<Submission> submission = std::make_shared<Submission>();
		std::vector<VkCommandBuffer> buffers;

		for (uint32_t ii = 0; ii < _num; ++ii)
		{
			submission->recordings.push_back(_recordings[ii]);
			buffers.push_back(_recordings[ii]->pre);
			buffers.push_back(_recordings[ii]->main);
		}

		Serial serial;
		{
			std::lock_guard<std::mutex> lock(dev.submitMutex);

			if (dev.fences.empty() )
			{
				VkFenceCreateInfo fci = { VK_STRUCTURE_TYPE_FENCE_CREATE_INFO };
				check(vkCreateFence(dev.host.device, &fci, dev.host.allocator, &submission->fence), "vkCreateFence");
			}
			else
			{
				submission->fence = dev.fences.back();
				dev.fences.pop_back();
				vkResetFences(dev.host.device, 1, &submission->fence);
			}

			VkSubmitInfo si = { VK_STRUCTURE_TYPE_SUBMIT_INFO };
			si.commandBufferCount = uint32_t(buffers.size() );
			si.pCommandBuffers    = buffers.data();
			{
				VulkanQueueScope scope;
				check(vkQueueSubmit(dev.host.queue, 1, &si, submission->fence), "vkQueueSubmit");
			}

			serial = ++dev.submitted;
			submission->serial = serial;

			for (uint32_t ii = 0; ii < _num; ++ii)
			{
				for (const auto& item : _recordings[ii]->ended)
				{
					std::lock_guard<std::mutex> queryLock(item.first->mutex);
					item.first->latest = item.second;
					item.first->serial = serial;
					item.second->ready = false;
				}
			}

			dev.pending.push_back(std::move(submission) );
		}

		for (uint32_t ii = 0; ii < _num; ++ii)
		{
			if (!_recordings[ii]->discards.empty() )
			{
				std::lock_guard<std::mutex> lock(dev.bufferMutex);

				for (const auto& item : _recordings[ii]->discards)
				{
					item.first->storage = item.second;
				}
			}
		}

		++dev.submits;
		return serial;
	}

	Serial getLastSubmitted()
	{
		if (NULL == s_dev) { return 0; }
		std::lock_guard<std::mutex> lock(s_dev->submitMutex);
		return s_dev->submitted;
	}

	bool isComplete(Serial _serial)
	{
		if (NULL == s_dev || _serial <= s_dev->completed)
		{
			return true;
		}
		collect();
		return _serial <= s_dev->completed;
	}

	bool wait(Serial _serial, uint64_t _timeoutNs)
	{
		if (isComplete(_serial) )
		{
			return NULL == s_dev || !s_dev->lost;
		}

		std::shared_ptr<Submission> submission; // keeps the fence from being used again
		{
			std::lock_guard<std::mutex> lock(s_dev->submitMutex);

			for (const std::shared_ptr<Submission>& item : s_dev->pending)
			{
				if (item->serial == _serial)
				{
					submission = item;
				}
			}
		}
		if (!submission)
		{
			return _serial <= s_dev->completed && !s_dev->lost;
		}

		const VkResult result = vkWaitForFences(s_dev->host.device, 1, &submission->fence, VK_TRUE, _timeoutNs);
		if (VK_TIMEOUT != result) { check(result, "vkWaitForFences"); }
		submission.reset();
		collect();
		return VK_SUCCESS == result && !s_dev->lost;
	}

	void waitIdle()
	{
		if (NULL != s_dev)
		{
			wait(getLastSubmitted() );
		}
	}

	// ---- Barriers

	void memoryBarrier(VkCommandBuffer _cmd, VkPipelineStageFlags _src, VkAccessFlags _srcAccess, VkPipelineStageFlags _dst, VkAccessFlags _dstAccess)
	{
		VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, _srcAccess, _dstAccess };
		vkCmdPipelineBarrier(_cmd, _src, _dst, 0, 1, &mb, 0, NULL, 0, NULL);
	}

	void imageBarrier(VkCommandBuffer _cmd, Texture* _texture, VkImageLayout _from, VkImageLayout _to, VkPipelineStageFlags _src, VkAccessFlags _srcAccess, VkPipelineStageFlags _dst, VkAccessFlags _dstAccess)
	{
		VkImageMemoryBarrier imb = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, _srcAccess, _dstAccess, _from, _to, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, _texture->image,
			{ _texture->aspect, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS } };
		vkCmdPipelineBarrier(_cmd, _src, _dst, 0, 0, NULL, 0, NULL, 1, &imb);
	}

	// ---- Recordings

	Recording::Recording()
	{
		VkCommandPoolCreateInfo cpci = { VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO };
		cpci.queueFamilyIndex = s_dev->host.queueFamily;
		check(vkCreateCommandPool(s_dev->host.device, &cpci, s_dev->host.allocator, &pool), "vkCreateCommandPool");

		VkCommandBufferAllocateInfo cbai = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, NULL, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 2 };
		VkCommandBuffer buffers[2] = {};
		check(vkAllocateCommandBuffers(s_dev->host.device, &cbai, buffers), "vkAllocateCommandBuffers");
		pre  = buffers[0];
		main = buffers[1];
	}

	Recording::~Recording()
	{
		const VkDevice device = s_dev->host.device;
		const VkAllocationCallbacks* allocator = s_dev->host.allocator;
		reset();
		for (UploadChunk& chunk : chunks)          { chunk.buffer->release(); }
		for (VkDescriptorPool dp : descriptorPools) { vkDestroyDescriptorPool(device, dp, allocator); }
		for (std::vector<QueryPool>& pools : queryPools)
		{
			for (QueryPool& qp : pools) { vkDestroyQueryPool(device, qp.pool, allocator); }
		}
		vkDestroyCommandPool(device, pool, allocator);
	}

	void Recording::dispose()
	{
		if (s_dev->detaching)
		{
			delete this;
			return;
		}
		reset();
		refs = 1;
		std::lock_guard<std::mutex> lock(s_dev->recordingMutex);
		s_dev->recordings.push_back(this);
	}

	void Recording::begin()
	{
		id = s_dev->nextId++;

		// A list may be submitted again while it still runs.
		VkCommandBufferBeginInfo cbbi = { VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, NULL, VK_COMMAND_BUFFER_USAGE_SIMULTANEOUS_USE_BIT, NULL };
		check(vkBeginCommandBuffer(pre,  &cbbi), "vkBeginCommandBuffer");
		check(vkBeginCommandBuffer(main, &cbbi), "vkBeginCommandBuffer");

		// Everything before this list is finished for everything in it: the lists know nothing of each other.
		const VkAccessFlags all = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
		memoryBarrier(pre,  VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_WRITE_BIT,   VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, all);
		memoryBarrier(main, VK_PIPELINE_STAGE_TRANSFER_BIT,     VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, all);
	}

	void Recording::end()
	{
		// For bgfx's frame, which knows nothing of this one, and for the CPU.
		memoryBarrier(main, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_WRITE_BIT
			, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT | VK_PIPELINE_STAGE_HOST_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT | VK_ACCESS_HOST_READ_BIT);
		check(vkEndCommandBuffer(pre),  "vkEndCommandBuffer");
		check(vkEndCommandBuffer(main), "vkEndCommandBuffer");
	}

	namespace
	{
		struct SlotPool { std::mutex mutex; std::vector<uint32_t> free; uint32_t next = 0; };
		SlotPool& slotPool(uint32_t _kind) { static SlotPool* s_pools = new SlotPool[2]; return s_pools[_kind]; } // objects may outlive everything else
	}

	uint32_t takeSlot(uint32_t _kind)
	{
		SlotPool& pool = slotPool(_kind);
		std::lock_guard<std::mutex> lock(pool.mutex);
		if (pool.free.empty() ) { return pool.next++; }
		const uint32_t slot = pool.free.back();
		pool.free.pop_back();
		return slot;
	}

	void freeSlot(uint32_t _kind, uint32_t _slot)
	{
		SlotPool& pool = slotPool(_kind);
		std::lock_guard<std::mutex> lock(pool.mutex);
		pool.free.push_back(_slot);
	}

	void Recording::reset()
	{
		const VkDevice device = s_dev->host.device;
		const VkAllocationCallbacks* allocator = s_dev->host.allocator;

		for (VkFramebuffer fb : framebuffers) { vkDestroyFramebuffer(device, fb, allocator); }
		for (VkBufferView bv : bufferViews)   { vkDestroyBufferView(device, bv, allocator); }
		for (VkImageView iv : imageViews)     { vkDestroyImageView(device, iv, allocator); }
		framebuffers.clear();
		bufferViews.clear();
		imageViews.clear();
		discards.clear();
		ended.clear();
		results.clear();

		std::vector<Object*> objects;
		objects.swap(kept);
		for (Object* object : objects) { object->release(); }

		for (uint32_t ii = 0; ii <= descriptorPool && ii < descriptorPools.size(); ++ii)
		{
			vkResetDescriptorPool(device, descriptorPools[ii], 0);
		}
		descriptorPool = 0;

		// Chunks for one big thing go back, the usual ones stay.
		for (size_t ii = 0; ii < chunks.size();)
		{
			chunks[ii].used = 0;
			if (chunks[ii].buffer->desc.size > (4 << 20) || 16 <= ii)
			{
				chunks[ii].buffer->release();
				chunks[ii] = std::move(chunks.back() );
				chunks.pop_back();
			}
			else
			{
				++ii;
			}
		}

		for (std::vector<QueryPool>& pools : queryPools)
		{
			for (QueryPool& qp : pools) { qp.used = 0; }
		}
		vkResetCommandPool(device, pool, 0);
	}

	Transient allocUpload(Recording* _recording, uint32_t _size, uint32_t _align)
	{
		const uint32_t align = 0 == _align ? 1 : _align;
		const uint32_t size  = 0 == _size  ? 1 : _size;

		for (size_t ii = _recording->chunks.size(); 0 < ii; --ii)
		{
			UploadChunk& chunk = _recording->chunks[ii - 1];
			const uint32_t offset = (chunk.used + align - 1) / align * align;

			if (uint64_t(offset) + size <= chunk.buffer->desc.size)
			{
				chunk.used = offset + size;
				return { chunk.storage->map + offset, chunk.buffer, offset };
			}
		}

		BufferDesc desc;
		desc.size   = std::max<uint32_t>(size, 1 << 20);
		desc.use    = ~0u;
		desc.memory = Memory::Upload;
		Buffer* buffer = createBuffer(desc);

		if (NULL == buffer)
		{
			return { NULL, NULL, 0 };
		}

		_recording->chunks.push_back({ buffer->storage, buffer, size });
		return { buffer->storage->map, buffer, 0 };
	}

	// ---- The end

	void destroyZeros();
	void destroyStoragePools();

	void vulkanDetach()
	{
		if (NULL == s_dev)
		{
			return;
		}

		Device& dev = *s_dev;
		dev.detaching = true;

		{ // everything is done: the device is idle
			std::deque<std::shared_ptr<Submission>> pending;
			{
				std::lock_guard<std::mutex> lock(dev.submitMutex);
				pending.swap(dev.pending);
				dev.completed = dev.submitted;
			}
			pending.clear();
		}
		dev.setup = Ref<Recording>();
		dev.bgfxSubmits = UINT64_MAX;
		collect();

		for (Recording* recording : dev.recordings) { recording->release(); }
		dev.recordings.clear();
		destroyZeros();
		destroyPipelines();
		destroyStoragePools();

		for (VkFence fence : dev.fences) { vkDestroyFence(dev.host.device, fence, dev.host.allocator); }
		vkDestroyPipelineCache(dev.host.device, dev.pipelineCache, dev.host.allocator);

		uint32_t leaked = 0;
		for (const std::unique_ptr<MemoryBlock>& block : s_blocks)
		{
			leaked += !block->free.empty() && block->free.begin()->second == block->size ? 0 : 1;
			vkFreeMemory(dev.host.device, block->memory, dev.host.allocator);
		}
		s_blocks.clear();
		if (0 != leaked)
		{
			message("objects were not destroyed before bgfx::shutdown (%u blocks of memory still in use)", leaked);
		}

		s_dev = NULL;
		delete &dev;
	}

	void getStats(Stats* _stats)
	{
		memset(_stats, 0, sizeof(*_stats) );
		_stats->validationErrors = s_validationErrors;

		if (NULL != s_dev)
		{
			_stats->draws          = s_dev->draws;
			_stats->dispatches     = s_dev->dispatches;
			_stats->renderPasses   = s_dev->passes;
			_stats->barriers       = s_dev->barriers;
			_stats->pipelines      = s_dev->pipelines;
			_stats->descriptorSets = s_dev->sets;
			_stats->submits        = s_dev->submits;
			_stats->gpuMemory      = s_dev->bytes;
			_stats->targetLoads    = s_dev->loads;
			_stats->targetStores   = s_dev->stores;
			_stats->targetsLost    = s_dev->targetsLost;
		}
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
