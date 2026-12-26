/*
 * nue::d3d on Vulkan: the objects and what the nue_d3d_vk_*.cpp files share. Interface: <bgfx/nue_d3d.h>; the way it works: docs/NUE_BGFX.md.
 *
 *   _device    functions of the driver, features and caps, memory, submission, options
 *   _format    formats
 *   _resource  buffers, textures, views, samplers
 *   _spirv     reads and rewrites a module
 *   _pipeline  shaders, layouts, state objects, render passes, pipelines
 *   _list      command lists: recording, submitting, state
 *   _hazard    barriers and render passes
 *   _draw      descriptors, draws, dispatches
 *   _copy      clears, copies, resolve, mips
 *   _query     queries and markers
 *
 * Lifetime: every object is counted. The caller holds one count, a recording one on everything it uses until the GPU is done with it, a view one on its resource. So
 * the last count goes away when nobody can use the object any more, and it is deleted at once.
 */
#ifndef BGFX_NUE_D3D_VK_H_HEADER_GUARD
#define BGFX_NUE_D3D_VK_H_HEADER_GUARD

#include "nue_d3d_vk_host.h"
#include <bgfx/nue_d3d.h>

#include <atomic>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <string.h>

namespace bgfx { namespace nue { namespace d3d
{
#define NUE_VK_INSTANCE_FUNCTIONS(_x) \
	_x(vkGetDeviceProcAddr) \
	_x(vkEnumerateDeviceExtensionProperties) \
	_x(vkGetPhysicalDeviceFeatures2) \
	_x(vkGetPhysicalDeviceProperties2) \
	_x(vkGetPhysicalDeviceProperties) \
	_x(vkGetPhysicalDeviceMemoryProperties) \
	_x(vkGetPhysicalDeviceFormatProperties) \
	_x(vkGetPhysicalDeviceImageFormatProperties) \
	_x(vkGetPhysicalDeviceQueueFamilyProperties)

#define NUE_VK_DEVICE_FUNCTIONS(_x) \
	_x(vkQueueSubmit) _x(vkAllocateMemory) _x(vkFreeMemory) _x(vkMapMemory) \
	_x(vkCreateBuffer) _x(vkDestroyBuffer) _x(vkGetBufferMemoryRequirements) _x(vkBindBufferMemory) \
	_x(vkCreateImage) _x(vkDestroyImage) _x(vkGetImageMemoryRequirements) _x(vkBindImageMemory) \
	_x(vkCreateBufferView) _x(vkDestroyBufferView) _x(vkCreateImageView) _x(vkDestroyImageView) \
	_x(vkCreateSampler) _x(vkDestroySampler) _x(vkCreateShaderModule) _x(vkDestroyShaderModule) \
	_x(vkCreateDescriptorSetLayout) _x(vkDestroyDescriptorSetLayout) _x(vkCreatePipelineLayout) _x(vkDestroyPipelineLayout) \
	_x(vkCreateDescriptorUpdateTemplate) _x(vkDestroyDescriptorUpdateTemplate) _x(vkUpdateDescriptorSetWithTemplate) \
	_x(vkCreateDescriptorPool) _x(vkDestroyDescriptorPool) _x(vkResetDescriptorPool) _x(vkAllocateDescriptorSets) \
	_x(vkCreateRenderPass) _x(vkDestroyRenderPass) _x(vkCreateFramebuffer) _x(vkDestroyFramebuffer) \
	_x(vkCreatePipelineCache) _x(vkDestroyPipelineCache) _x(vkCreateGraphicsPipelines) _x(vkCreateComputePipelines) _x(vkDestroyPipeline) \
	_x(vkCreateFence) _x(vkDestroyFence) _x(vkResetFences) _x(vkGetFenceStatus) _x(vkWaitForFences) \
	_x(vkCreateQueryPool) _x(vkDestroyQueryPool) _x(vkGetQueryPoolResults) \
	_x(vkCreateCommandPool) _x(vkDestroyCommandPool) _x(vkResetCommandPool) _x(vkAllocateCommandBuffers) _x(vkBeginCommandBuffer) _x(vkEndCommandBuffer) \
	_x(vkCmdPipelineBarrier) _x(vkCmdBeginRenderPass) _x(vkCmdEndRenderPass) _x(vkCmdBindPipeline) _x(vkCmdBindDescriptorSets) \
	_x(vkCmdBindVertexBuffers) _x(vkCmdBindIndexBuffer) _x(vkCmdSetViewport) _x(vkCmdSetScissor) _x(vkCmdSetDepthBias) _x(vkCmdSetBlendConstants) \
	_x(vkCmdSetStencilReference) _x(vkCmdDraw) _x(vkCmdDrawIndexed) _x(vkCmdDrawIndirect) _x(vkCmdDrawIndexedIndirect) _x(vkCmdDispatch) \
	_x(vkCmdDispatchIndirect) _x(vkCmdCopyBuffer) _x(vkCmdCopyImage) _x(vkCmdBlitImage) _x(vkCmdCopyBufferToImage) _x(vkCmdCopyImageToBuffer) \
	_x(vkCmdFillBuffer) _x(vkCmdClearColorImage) _x(vkCmdClearDepthStencilImage) _x(vkCmdClearAttachments) _x(vkCmdResolveImage) \
	_x(vkCmdResetQueryPool) _x(vkCmdBeginQuery) _x(vkCmdEndQuery) _x(vkCmdWriteTimestamp)

#define NUE_VK_OPTIONAL_FUNCTIONS(_x) \
	_x(vkCmdDrawIndirectCountKHR) _x(vkCmdDrawIndexedIndirectCountKHR) _x(vkCmdBeginDebugUtilsLabelEXT) _x(vkCmdEndDebugUtilsLabelEXT) _x(vkSetDebugUtilsObjectNameEXT)

#define NUE_VK_DECLARE(_name) extern PFN_##_name _name;
	NUE_VK_INSTANCE_FUNCTIONS(NUE_VK_DECLARE)
	NUE_VK_DEVICE_FUNCTIONS(NUE_VK_DECLARE)
	NUE_VK_OPTIONAL_FUNCTIONS(NUE_VK_DECLARE)
#undef NUE_VK_DECLARE

	struct Recording;

	// ---- Counted objects

	struct Object
	{
		virtual ~Object() {}
		void addRef() { refs.fetch_add(1, std::memory_order_relaxed); }
		void release() { if (1 == refs.fetch_sub(1, std::memory_order_acq_rel) ) { dispose(); } }
		virtual void dispose() { delete this; }

		std::atomic<uint32_t> refs{ 1 };
		std::atomic<uint64_t> keptBy{ 0 }; //!< the last recording that keeps it (Recording::id)
	};

	template<typename Ty>
	struct Ref
	{
		Ref() : ptr(NULL) {}
		explicit Ref(Ty* _ptr) : ptr(_ptr) { if (ptr) { ptr->addRef(); } }
		Ref(const Ref& _other) : Ref(_other.ptr) {}
		Ref(Ref&& _other) noexcept : ptr(_other.ptr) { _other.ptr = NULL; }
		~Ref() { if (ptr) { ptr->release(); } }
		Ref& operator=(Ref _other) noexcept { Ty* old = ptr; ptr = _other.ptr; _other.ptr = old; return *this; }
		static Ref adopt(Ty* _ptr) { Ref ref; ref.ptr = _ptr; return ref; }
		Ty* operator->() const { return ptr; }
		explicit operator bool() const { return NULL != ptr; }

		Ty* ptr;
	};

	// ---- Memory

	struct MemoryBlock;
	struct Allocation
	{
		MemoryBlock*   block  = NULL;
		VkDeviceMemory memory = VK_NULL_HANDLE;
		uint64_t       offset = 0;
		uint64_t       size   = 0;
		uint8_t*       map    = NULL;
	};
	enum class MemoryUse { Gpu, Upload, Readback };
	bool allocate(const VkMemoryRequirements& _req, MemoryUse _use, bool _linear, Allocation* _out);
	void freeAllocation(Allocation& _allocation);

	// ---- Formats

	struct FormatDesc
	{
		VkFormat vk;
		uint8_t  blockWidth, blockHeight, blockBytes;
		uint8_t  components;
		Numeric::Enum numeric;
		VkImageAspectFlags aspect;
		Format::Enum srgbTwin;  //!< the same bits with or without sRGB
	};
	const FormatDesc& formatDesc(Format::Enum _format);
	VkFormat vkFormat(Format::Enum _format);          //!< what the device has for it (D24S8 may be D32S8)
	void     initFormats();
	/// One texel of a colour format from the values of a clear. `_raw`: they are bits, not numbers (ClearUnorderedAccessViewUint). Returns the bytes, 0: not a plain format.
	uint32_t packTexel(Format::Enum _format, const uint32_t _values[4], bool _raw, uint8_t _out[16]);
	VkClearColorValue clearValue(Format::Enum _format, const uint32_t _values[4], bool _raw);

	// ---- Resources

	/// Where the bytes of a buffer are. mapDiscard gives a buffer another one.
	struct Storage : Object
	{
		~Storage() override;

		VkBuffer   buffer   = VK_NULL_HANDLE;
		uint32_t   offset   = 0;             //!< in `buffer`
		uint32_t   size     = 0;
		uint8_t*   map      = NULL;
		int32_t    pool     = -1;            //!< size class; -1: owns `buffer`
		Allocation allocation;
	};
	Ref<Storage> createStorage(uint32_t _size, uint32_t _use, Memory::Enum _memory, bool _pooled);

	/// A small number that no other live object of the kind has: lists keep what they know of buffers and textures in tables by it.
	uint32_t takeSlot(uint32_t _kind);
	void     freeSlot(uint32_t _kind, uint32_t _slot);
	template<uint32_t Kind>
	struct Slot
	{
		Slot() : index(takeSlot(Kind) ) {}
		~Slot() { freeSlot(Kind, index); }
		Slot(const Slot&) = delete;
		Slot& operator=(const Slot&) = delete;

		const uint32_t index;
	};

	struct Buffer : Object
	{
		Slot<0>      slot;
		BufferDesc   desc;
		Ref<Storage> storage;                //!< under Device::bufferMutex when another list may be submitted
	};
	Ref<Storage> currentStorage(Buffer* _buffer);

	struct Texture : Object
	{
		~Texture() override;

		Slot<1>            slot;
		TextureDesc        desc;
		VkImage            image  = VK_NULL_HANDLE;
		VkFormat           format = VK_FORMAT_UNDEFINED;
		VkImageAspectFlags aspect = 0;
		VkImageLayout      home   = VK_IMAGE_LAYOUT_GENERAL; //!< between lists
		Allocation         allocation;

		uint32_t numSubresources() const { return desc.mips * desc.layers; }
		uint32_t mipWidth(uint32_t _mip)  const { return max1(desc.width  >> _mip); }
		uint32_t mipHeight(uint32_t _mip) const { return max1(desc.height >> _mip); }
		uint32_t mipDepth(uint32_t _mip)  const { return max1(desc.depth  >> _mip); }
		uint32_t barrierLayers(uint32_t _layers) const { return Dim::Tex3D == desc.dim ? VK_REMAINING_ARRAY_LAYERS : _layers; } //!< all slices are one layer there
		static uint32_t max1(uint32_t _value) { return 0 == _value ? 1 : _value; }
	};

	struct View : Object
	{
		~View() override;
		VkImageView imageView(Dim::Enum _dim);              //!< for a shader that declares this shape; VK_NULL_HANDLE when it does not fit

		ViewDesc     desc;
		uint64_t     id = 0;
		Ref<Texture> texture;
		Ref<Buffer>  buffer;
		VkFormat     format  = VK_FORMAT_UNDEFINED;
		Numeric::Enum numeric = Numeric::Float;
		VkImageView  image   = VK_NULL_HANDLE;              //!< of desc.dim
		std::atomic<uint64_t> other[10] = {};               //!< of other shapes, by Dim
		Ref<Storage> texelStorage;                          //!< what `texels` was made for
		VkBufferView texels  = VK_NULL_HANDLE;
		Ref<Buffer>  counter;
	};

	struct Sampler : Object
	{
		~Sampler() override;
		VkSampler sampler = VK_NULL_HANDLE;
	};

	// ---- Shaders and state

	struct SpirvInfo
	{
		std::vector<uint32_t> code;
		uint32_t inputs      = 0;     //!< locations read (vertex shader)
		uint8_t  inputNumeric[32] = {};
		uint32_t outputs     = 0;     //!< locations written (pixel shader)
		bool     viewportIndex = false;
		bool     dualSource  = false;
	};
	/// Checks the table against the module and rewrites set to `_set` and the binding numbers to the places in the table.
	bool readSpirv(const ShaderDesc& _desc, uint32_t _set, SpirvInfo* _info, std::string* _error);

	struct SetLayout //!< one per different table, for ever
	{
		VkDescriptorSetLayout layout = VK_NULL_HANDLE;
	};

	union DescriptorData //!< what the update template reads
	{
		VkDescriptorImageInfo  image;
		VkDescriptorBufferInfo buffer;
		VkBufferView           texels;
		uint64_t               words[3];
	};

	/// Per stage. Vertex and pixel shaders together may have 8 on every device (maxDescriptorSetUniformBuffersDynamic); the stages between them do without.
	constexpr uint32_t kMaxDynamic = 4;

	struct Shader : Object
	{
		~Shader() override;

		uint64_t                   id = 0;
		Stage::Enum                stage = Stage::Vertex;
		SpirvInfo                  info;
		std::string                name;
		std::string                entryPoint;
		VkShaderModule             module = VK_NULL_HANDLE;
		std::vector<Binding>       bindings;
		std::vector<uint32_t>      first;             //!< of each binding, in the array of descriptors
		uint32_t                   numDescriptors = 0;
		uint32_t                   numDynamic = 0;    //!< constant buffers whose offset is given when the set is bound: titles change little else between draws,
		uint32_t                   dynamic[kMaxDynamic] = {}; //!< and then the set stays the same. Places in the array of descriptors
		SetLayout*                 setLayout = NULL;
		VkDescriptorUpdateTemplate update = VK_NULL_HANDLE;
		// compute
		VkPipelineLayout           pipelineLayout = VK_NULL_HANDLE;
		std::atomic<uint64_t>      computePipeline{ 0 };
	};

	struct InputLayout : Object
	{
		uint64_t                   id = 0;
		std::vector<VertexElement> elements;
		uint32_t                   streams = 0;       //!< mask
	};

	// State objects are made once and stay: they are small and a game has few.
	struct BlendState  { uint32_t id; BlendDesc  desc; };
	struct RasterState { uint32_t id; RasterDesc desc; };
	struct DepthState  { uint32_t id; DepthDesc  desc; };
	const BlendState*  defaultBlend();
	const RasterState* defaultRaster();
	const DepthState*  defaultDepth();

	struct PassFormats //!< what makes render passes compatible
	{
		VkFormat colors[kMaxColorTargets] = {};
		VkFormat depth   = VK_FORMAT_UNDEFINED;
		uint32_t samples = 1;
		uint32_t num     = 0;
	};
	struct PassKey
	{
		PassFormats formats;
		uint8_t colorLoad[kMaxColorTargets] = {}; //!< VkAttachmentLoadOp
		uint8_t depthLoad   = 0;
		uint8_t stencilLoad = 0;
		uint8_t readOnly    = 0;                  //!< depth: 1, stencil: 2
		uint8_t resolve     = 0;                  //!< mask of the colours that have a second attachment with one sample
		uint8_t resolveLoad = 0;                  //!< those are larger than the pass: keep the rest
		uint8_t dropColors  = 0;                  //!< mask: not stored
		uint8_t dropDepth   = 0;                  //!< depth: 1, stencil: 2
		uint8_t pad[1]      = {};
	};
	VkRenderPass getRenderPass(const PassKey& _key);
	VkImageLayout depthLayout(uint32_t _readOnly);

	struct GraphicsKey
	{
		uint64_t shaders[3];     //!< vertex, geometry, pixel
		uint64_t layout;
		uint32_t blend, raster, depth;
		uint32_t sampleMask;
		uint32_t readOnly;
		uint8_t  topology;
		uint8_t  viewports;
		uint8_t  pad[2];
		uint16_t strides[kMaxVertexStreams]; //!< of the streams the layout uses; 0xffff: nothing bound
		PassFormats formats;
	};
	struct Pipeline { VkPipeline pipeline = VK_NULL_HANDLE; VkPipelineLayout layout = VK_NULL_HANDLE; uint32_t streams = 0; int32_t zeroBinding = -1; };
	const Pipeline* getPipeline(const GraphicsKey& _key, Shader* const _shaders[3], const InputLayout* _layout, const BlendState* _blend, const RasterState* _raster, const DepthState* _depth);
	VkPipeline getComputePipeline(Shader* _shader);
	void destroyPipelines();
	uint32_t setIndex(Stage::Enum _stage);

	// ---- Queries

	struct QueryResult : Object
	{
		QueryType::Enum type = QueryType::Occlusion;
		std::vector<uint32_t> segments;               //!< indices in the recording's queries
		std::atomic<bool> ready{ false };
		uint64_t value = 0;
	};
	struct Query : Object
	{
		QueryType::Enum  type = QueryType::Occlusion;
		std::mutex       mutex;
		Ref<QueryResult> latest;
		Serial           serial = 0;
	};

	// ---- What one recording of a list owns. Goes back to the device when the GPU is done and the list has begun again.

	struct UploadChunk { Ref<Storage> storage; Buffer* buffer; uint32_t used; };
	struct QueryPool   { VkQueryPool pool; uint32_t used; };
	constexpr uint32_t kQueriesPerPool = 128;

	struct Recording : Object
	{
		Recording();
		~Recording() override;
		void dispose() override;          //!< back to the device's free ones
		void begin();
		void end();
		void reset(); //!< the GPU is done
		/// A count until the GPU is done. Once per object is enough, and what is bound at every draw is nearly always here: this has to be cheap.
		/// With several recordings at once an object may get in twice, which does no harm.
		void keep(Object* _object)
		{
			if (id == _object->keptBy.load(std::memory_order_relaxed) ) { return; }
			_object->keptBy.store(id, std::memory_order_relaxed);
			_object->addRef();
			kept.push_back(_object);
		}
		void keepNew(Object* _object) { kept.push_back(_object); } //!< takes the caller's count

		VkCommandPool   pool = VK_NULL_HANDLE;
		VkCommandBuffer pre  = VK_NULL_HANDLE; //!< runs before `main`: uploads that nothing before them in the list needs to see late, query resets
		VkCommandBuffer main = VK_NULL_HANDLE;

		std::vector<Object*>          kept;
		uint64_t                      id = 0;  //!< another one each time it begins
		std::vector<VkDescriptorPool> descriptorPools;
		uint32_t                      descriptorPool = 0;
		std::vector<UploadChunk>      chunks;
		std::vector<VkFramebuffer>    framebuffers;
		std::vector<VkBufferView>     bufferViews;
		std::vector<VkImageView>      imageViews;
		std::vector<QueryPool>        queryPools[2]; //!< by QueryType
		std::vector<Ref<QueryResult>> results;
		std::vector<std::pair<Query*, Ref<QueryResult>>> ended;        //!< for submit
		std::vector<std::pair<Buffer*, Ref<Storage>>>    discards;     //!< for submit: the newest storage of each
	};

	/// Upload memory of a recording.
	Transient allocUpload(Recording* _recording, uint32_t _size, uint32_t _align);

	struct Submission
	{
		~Submission();
		Serial  serial = 0;
		VkFence fence  = VK_NULL_HANDLE;
		std::vector<Ref<Recording>> recordings;
	};

	// ---- The device

	struct Device
	{
		VulkanHost host;
		Caps       caps;
		VkPhysicalDeviceProperties       properties;
		VkPhysicalDeviceMemoryProperties memory;
		bool       nullDescriptors  = false;
		bool       anyBorder        = false;
		bool       divisor          = false;
		bool       mirrorClamp      = false;
		bool       formatList       = false;         //!< VkImageFormatListCreateInfo
		uint32_t   disabled         = 0;             //!< Options::disableFeatures
		bool       storeNone        = false;         //!< a pass can leave its read-only depth alone
		uint64_t   timestampMask    = ~UINT64_C(0);
		VkPipelineCache pipelineCache = VK_NULL_HANDLE;
		VkPipelineStageFlags shaderStages = 0;       //!< of all graphics shaders the device has

		bool                  detaching = false;
		std::atomic<bool>     lost{ false };
		std::atomic<uint64_t> nextId{ 1 };

		std::mutex bufferMutex;                      //!< Buffer::storage

		std::mutex                              submitMutex;
		std::deque<std::shared_ptr<Submission>> pending;
		std::vector<VkFence>                    fences;
		Serial                                  submitted = 0;
		std::atomic<Serial>                     completed{ 0 };

		std::mutex              recordingMutex;
		std::vector<Recording*> recordings;          //!< free ones

		std::mutex     setupMutex;                   //!< first contents of resources, run before the next submission
		Ref<Recording> setup;
		uint64_t       setupBytes = 0;

		std::mutex               sharedMutex;        //!< images bgfx may still draw with
		uint64_t                 bgfxSubmits = 0;
		std::unordered_set<uint64_t> shared;
		struct Garbage { uint64_t after; VkImage image; Allocation allocation; };
		std::vector<Garbage>     garbage;

		// stand-ins for empty slots
		std::mutex    zeroMutex;
		View*         zeroViews[2][3][10] = {};      //!< sampled or storage, by numeric and shape
		View*         zeroTexels[2][3] = {};
		Buffer*       zeroBuffer = NULL;
		Sampler*      zeroSampler = NULL;

		std::atomic<uint64_t> draws{ 0 }, dispatches{ 0 }, passes{ 0 }, barriers{ 0 }, pipelines{ 0 }, sets{ 0 }, submits{ 0 }, bytes{ 0 }, loads{ 0 }, stores{ 0 }, targetsLost{ 0 };
	};
	extern Device* s_dev;

	bool has(uint32_t _feature);
	bool check(VkResult _result, const char* _what); //!< false and a message when it failed; notes a lost device
	void message(const char* _format, ...);

	Recording* takeRecording();
	Recording* lockSetup(uint64_t _bytes);           //!< the recording that runs before the next submission; unlockSetup after
	void       unlockSetup();
	Serial     submit(const std::vector<Ref<Recording>>& _recordings); //!< the setup first
	void       flushSetup();                         //!< submits it
	Serial     submitRecordings(const Ref<Recording>* _recordings, uint32_t _num);
	void       collect();                            //!< takes back what the GPU is done with

	void memoryBarrier(VkCommandBuffer _cmd, VkPipelineStageFlags _src, VkAccessFlags _srcAccess, VkPipelineStageFlags _dst, VkAccessFlags _dstAccess);
	void imageBarrier(VkCommandBuffer _cmd, Texture* _texture, VkImageLayout _from, VkImageLayout _to, VkPipelineStageFlags _src, VkAccessFlags _srcAccess, VkPipelineStageFlags _dst, VkAccessFlags _dstAccess);

	View*    zeroView(bool _storage, Numeric::Enum _numeric, Dim::Enum _dim);
	View*    zeroTexelView(bool _storage, Numeric::Enum _numeric);
	Buffer*  zeroBuffer();
	Sampler* zeroSampler();

	VkSampleCountFlagBits vkSamples(uint32_t _samples);
	VkCompareOp           vkCompare(Compare::Enum _compare);
	VkBufferImageCopy     bufferImageCopy(const Texture* _texture, uint32_t _subresource, const Box* _box, uint64_t _offset, uint32_t _rowPitch, uint32_t _slicePitch, VkImageAspectFlags _aspect);
	/// Bytes of a box of texels with tight rows (or the given pitches) and what has to be copied.
	struct CopySize { uint32_t rows, slices, rowBytes; };
	CopySize copySize(const Texture* _texture, uint32_t _subresource, const Box* _box, uint32_t _aspect);

} } } // namespace bgfx::nue::d3d

#endif // BGFX_NUE_D3D_VK_H_HEADER_GUARD
