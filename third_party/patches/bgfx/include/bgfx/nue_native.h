/*
 * NUE patch for bgfx (third_party/patches/bgfx, applied by cmake/NueBgfxPatch.cmake): native access for modules that must record work with the OS graphics API
 * (vendor upscalers and frame generators: FSR 3, XeSS, DLSS). Not part of upstream bgfx. Documented in docs/GFX.md ("Native access and the bgfx patch").
 *
 *   scheduleNativePass     the API thread (the one that calls bgfx::frame) asks for `fn` to be run by bgfx's render thread while it records the frame that the NEXT
 *                          bgfx::frame submits, after the commands of view `_afterView` (in the frame's view order) and before the first command of any later view;
 *                          at the end of the frame when no later view has commands. One shot, at most kMaxNativePasses per frame.
 *   getNativeTextureInfo   the native object behind a bgfx texture; valid only inside a native pass (render thread).
 *   addVulkanExtension     extra Vulkan instance / device extension to request in addition to bgfx's own; before bgfx::init; an unsupported one is skipped.
 *
 * What the callback may assume: Direct3D 11 the immediate context (bgfx re-binds its own state after the pass); Direct3D 12 an open graphics command list (bgfx sets
 * its root signature and descriptor heaps again before its next draw); Vulkan a primary command buffer with NO render pass open (bgfx begins one again when needed).
 * The callback must leave the resources it uses in the state it found them (NativeTextureInfo::state).
 */
#ifndef BGFX_NUE_NATIVE_H_HEADER_GUARD
#define BGFX_NUE_NATIVE_H_HEADER_GUARD

#include <bgfx/bgfx.h>

namespace bgfx
{
namespace nue
{
	constexpr uint32_t kMaxNativePasses = 8;

	struct NativePassInfo
	{
		RendererType::Enum type;
		void*    device;            //!< ID3D11Device*, ID3D12Device*, VkDevice
		void*    commandList;       //!< ID3D11DeviceContext*, ID3D12GraphicsCommandList*, VkCommandBuffer
		void*    queue;             //!< ID3D12CommandQueue*, VkQueue; NULL on Direct3D 11
		void*    vkInstance;        //!< VkInstance (Vulkan only)
		void*    vkPhysicalDevice;  //!< VkPhysicalDevice (Vulkan only)
		uint32_t vkQueueFamily;     //!< family index of `queue` (Vulkan only)
		uint32_t frameIndex;        //!< frame in flight being recorded
	};

	typedef void (*NativePassFn)(void* _userData, const NativePassInfo* _info);

	struct NativeTextureInfo
	{
		uint64_t  resource;         //!< ID3D11Resource*, ID3D12Resource*, VkImage
		uint32_t  format;           //!< DXGI_FORMAT, VkFormat
		uint32_t  state;            //!< D3D12_RESOURCE_STATES, VkImageLayout (0 on Direct3D 11)
		uint32_t  width;
		uint32_t  height;
	};

	struct PassSlot
	{
		ViewId       afterView;
		ViewId       order;     //!< position of afterView in the view order, taken when the frame was handed to the render thread
		NativePassFn fn;
		void*        user;
	};

	/// Call from the thread that calls bgfx::frame (the API thread). Returns false when the frame is full.
	bool scheduleNativePass(ViewId _afterView, NativePassFn _fn, void* _userData);

	/// Render thread, inside a native pass.
	bool getNativeTextureInfo(TextureHandle _handle, NativeTextureInfo* _info);

	/// Before bgfx::init. The name is copied.
	void addVulkanExtension(const char* _name, bool _deviceLevel);

	/// Render pass statistics of the last frame the Vulkan renderer finished (all zero on other renderers): what a tile based GPU (Mali, Adreno, Apple) pays for.
	struct PassStats
	{
		uint32_t passes;        //!< render passes begun
		uint32_t sameTarget;    //!< of those, begun on the same framebuffer as the pass before (a break caused by a view rectangle change, a blit or compute)
		uint32_t colorLoaded;   //!< colour attachments loaded from memory (not cleared; the first pass of a frame on a swap chain loads nothing): a full read of the attachment per pass
		uint32_t colorCleared;
		uint32_t depthLoaded;   //!< depth attachments loaded from memory
		uint32_t depthCleared;
		uint32_t depthStored;   //!< depth attachments written back to memory (not BGFX_CLEAR_DISCARD_DEPTH): bandwidth for a buffer nobody reads again
		uint32_t pixels;        //!< sum of the render area of all passes, in kilopixels
		uint32_t stencilLoaded; //!< depth-stencil attachments whose depth was cleared while the stencil was loaded (a clear of the depth alone): the buffer is read all the same
	};
	bool getPassStats(PassStats* _stats);

	/// Vulkan swap chain pre-rotation (Android: a landscape picture on a portrait panel). Before bgfx::init.
	/// With `_enable`, a swap chain whose surface is rotated (VkSurfaceCapabilitiesKHR::currentTransform 90 / 180 / 270) is created in the panel's own orientation with that
	/// transform as preTransform, so the system's compositor has nothing to rotate, and everything drawn on the swap chain is rotated by the renderer instead: view
	/// rectangles, scissors and clears are mapped, and vertex shaders get a variant that turns gl_Position (pipelines for the swap chain use it). The app keeps drawing in
	/// the logical (rotated) size. What is NOT rotated: gl_FragCoord in fragment shaders that draw on the swap chain, screenshots (the panel's orientation), blits to it.
	/// `_simulateDegrees` (90, 180, 270; 0 = off) is for tests on a surface that is never rotated: the renderer behaves as if the surface were rotated by that much and
	/// creates the swap chain with the identity transform, so a capture shows the logical picture rotated clockwise by that angle. The size given to bgfx is the
	/// logical one, as on a rotated surface (width and height of the window swapped for 90 and 270).
	void setVulkanPrerotate(bool _enable, uint32_t _simulateDegrees = 0);

	/// Degrees (0, 90, 180, 270) the last swap chain the Vulkan renderer created is pre-rotated by; 0 on other renderers and when pre-rotation is off.
	uint32_t getVulkanRotation();

} // namespace nue
} // namespace bgfx

#endif // BGFX_NUE_NATIVE_H_HEADER_GUARD
