/*
 * nue::d3d on Vulkan: what renderer_vk.cpp calls. bgfx makes the instance, the device and the queue; nue_d3d_vk_*.cpp use them. Interface: <bgfx/nue_d3d.h>.
 */
#ifndef BGFX_NUE_D3D_VK_HOST_H_HEADER_GUARD
#define BGFX_NUE_D3D_VK_HOST_H_HEADER_GUARD

#ifndef VK_NO_PROTOTYPES
#	define VK_NO_PROTOTYPES
#endif
#include <vulkan-local/vulkan_core.h>

namespace bgfx { namespace nue { namespace d3d
{
	struct VulkanHost
	{
		PFN_vkGetInstanceProcAddr    getInstanceProcAddr;
		VkInstance                   instance;
		uint32_t                     instanceApiVersion;
		VkPhysicalDevice             physicalDevice;
		VkDevice                     device;
		VkQueue                      queue;
		uint32_t                     queueFamily;
		const VkAllocationCallbacks* allocator;
		VkPhysicalDeviceFeatures     features;       //!< enabled
		bool                         validation;     //!< the layer is loaded
	};

	/// bgfx::Init::debug or Options::validation: the instance gets the validation layer and the debug report callback.
	bool vulkanWantsValidation();
	/// After bgfx chose its features and extensions: turns on what the interface needs and the device has. `_next` is the chain of VkDeviceCreateInfo.
	void vulkanChooseFeatures(const VulkanHost& _host, const VkPhysicalDeviceFeatures& _supported, VkPhysicalDeviceFeatures& _features, const void*& _next);
	/// Then: its device extensions, skipping the ones that are in the list.
	void vulkanAddExtensions(const char** _names, uint32_t& _num, uint32_t _max);
	void vulkanAttach(const VulkanHost& _host, bool _borderColors, bool _layerFromVertex, bool _indirectCount);
	/// The device is idle and about to go.
	void vulkanDetach();
	void vulkanMessage(VkDebugReportFlagsEXT _flags, const char* _message);
	/// The image of a Shared texture: it is in VK_IMAGE_LAYOUT_GENERAL when bgfx gets it, not undefined.
	bool vulkanIsShared(VkImage _image);

	/// Around everything that uses the queue (vkQueueSubmit, vkQueuePresentKHR, vkDeviceWaitIdle).
	struct VulkanQueueScope
	{
		VulkanQueueScope(bool _submit = false); //!< _submit: a frame of bgfx
		~VulkanQueueScope();
	};

} } } // namespace bgfx::nue::d3d

#endif // BGFX_NUE_D3D_VK_HOST_H_HEADER_GUARD
