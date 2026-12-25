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

	/// What the draws of the last frame made the Vulkan renderer do (all zero on other renderers): the CPU cost of a draw (docs/GFX.md "Vulkan draw cost").
	struct DrawStats
	{
		uint32_t uniformBlocks;       //!< blocks of shader constants written to GPU memory
		uint32_t uniformBlocksReused; //!< blocks a draw needed that were there already
		uint32_t uniformBytes;
		uint32_t setsCreated;         //!< descriptor sets allocated and written
		uint32_t setBinds;            //!< vkCmdBindDescriptorSets
		uint32_t vertexBinds;         //!< vkCmdBindVertexBuffers
		uint32_t pipelineBinds;       //!< vkCmdBindPipeline
		uint32_t depthBiasSets;       //!< vkCmdSetDepthBias
		uint32_t pipelinesCreated;    //!< graphics pipelines made (first use of a combination of shaders, state, vertex layout and target)
		uint32_t pipelinesSaved;      //!< of those, written to the application's cache because it did not have them yet
		uint32_t imageViewsCreated;   //!< for textures; many in every frame: the cache of views is too small
		uint32_t bufferCopies;        //!< buffer updates recorded
		uint32_t bufferBarriers;      //!< barriers between two of them
	};
	bool getDrawStats(DrawStats* _stats);

	/// GPU time of every render pass of a frame (Vulkan; a diagnostic, off unless asked for). A timestamp is written before each render pass begins and after it ends;
	/// the results come back a few frames later. On a tile based GPU a pass is a fragment job that runs when the GPU gets to it, so `gpuNs` (end minus begin) is the
	/// time from "everything before this pass is done" to "this pass is done": the cost of the pass when the GPU is busy, which is the case worth measuring.
	struct PassTime
	{
		uint64_t gpuNs;       //!< end - begin of the pass
		uint64_t startNs;     //!< begin, relative to the begin of the frame's first pass
		uint16_t view;        //!< the first view of the pass
		uint16_t framebuffer; //!< frame buffer handle index; UINT16_MAX: the window
		uint16_t width;
		uint16_t height;
		uint16_t flags;       //!< what the render pass was made with: BGFX_CLEAR_* (cleared; not written back) plus 0x2000 colour not loaded, 0x4000 depth-stencil not loaded
		uint16_t draws;       //!< draw calls submitted from the begin of this pass to the begin of the next one
		uint16_t anisoBinds;  //!< texture bindings with an anisotropic sampler (max anisotropy above 1) set up in that span; bindings a draw shares with the draw before are not counted again
		uint8_t  numColor;    //!< colour attachments
		uint8_t  colorFormat; //!< bgfx::TextureFormat of the first colour attachment (TextureFormat::Count: none)
		uint8_t  depthFormat; //!< bgfx::TextureFormat of the depth attachment (TextureFormat::Count: none or the window's)
	};

	/// Any time; takes effect at the next frame.
	void setPassTimes(bool _enable);

	/// The last frame whose results came back: up to `_max` passes in frame order. Returns the number of passes of that frame (0: nothing yet, or not Vulkan).
	/// `_serial` changes with every new frame of results; `_spanNs` is the end of the last pass minus the begin of the first.
	uint32_t getPassTimes(PassTime* _out, uint32_t _max, uint32_t* _serial, uint64_t* _spanNs);

	/// How many times the Vulkan renderer created a swap chain since bgfx::init (the first one included).
	uint32_t getSwapChainCreations();

	/// The last swap chain the Vulkan renderer created.
	struct SwapChainInfo
	{
		uint32_t creations;   //!< as getSwapChainCreations
		uint32_t width;       //!< of the images (the panel's orientation when pre-rotated)
		uint32_t height;
		uint32_t images;
		uint32_t presentMode; //!< VkPresentModeKHR: 0 immediate, 1 mailbox, 2 FIFO, 3 FIFO relaxed
		uint32_t rotation;    //!< pre-rotation in degrees
		uint32_t usage;       //!< VkImageUsageFlags of the images: 0x10 colour attachment, 0x1 transfer source, 0x2 transfer destination
	};
	void getSwapChainInfo(SwapChainInfo* _info);

	/// Vulkan images created since bgfx::init (textures and render targets; not the swap chain's): creating one on the render thread is a hitch.
	struct ImageCreations
	{
		uint32_t images;
		uint32_t renderTargets; //!< of those, the ones created as render targets
		uint64_t pixels;        //!< width x height of the first mip, summed
	};
	void getImageCreations(ImageCreations* _out);

	/// Vulkan: with `_attachmentOnly` the swap chain images are created as colour attachments and nothing else. bgfx also asks for transfer source (to read the window back:
	/// screenshots, captures) and transfer destination (to resolve a multisampled back buffer with a copy; without it the resolve is done by the render pass, same picture).
	/// On Android the driver turns the usage into flags for the system's buffer allocator, which decides things like frame buffer compression from them. Before bgfx::init.
	/// The window cannot be read back while it is on.
	void setVulkanSwapChainAttachmentOnly(bool _attachmentOnly);

	/// Vulkan: the application and engine names of VkApplicationInfo (bgfx gives "bgfx" for both). Drivers and vendor services key per-application behaviour on them.
	/// Before bgfx::init; NULL or "" keeps "bgfx". The strings are copied.
	void setVulkanApplicationInfo(const char* _applicationName, const char* _engineName);

	/// Vulkan: the largest anisotropy a sampler gets when BGFX_RESET_MAXANISOTROPY is set (the device's limit otherwise; 0: no cap). Before bgfx::init or any time.
	/// Samplers are made with it from the next frame on. It changes the picture (less sharp textures at grazing angles): the app's choice.
	void setMaxAnisotropy(float _cap);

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
