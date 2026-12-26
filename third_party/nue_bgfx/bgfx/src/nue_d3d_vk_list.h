/*
 * nue::d3d on Vulkan: a command list, for the files that record into it (_list, _hazard, _draw, _copy, _query). See nue_d3d_vk.h.
 *
 * Hazards: a list knows what it did with every buffer and texture (BufferEntry, TextureEntry) and nothing of other lists. Between lists every texture is in its home
 * layout and a full memory barrier runs, so a list can be recorded without knowing what runs before it.
 */
#ifndef BGFX_NUE_D3D_VK_LIST_H_HEADER_GUARD
#define BGFX_NUE_D3D_VK_LIST_H_HEADER_GUARD

#include "nue_d3d_vk.h"
#include <algorithm>

namespace bgfx { namespace nue { namespace d3d
{
	struct AccessState
	{
		VkPipelineStageFlags writeStages  = 0; //!< of the last write (or change of layout)
		VkAccessFlags        writeAccess  = 0;
		VkPipelineStageFlags readStages   = 0; //!< since then
		VkPipelineStageFlags syncedStages = 0; //!< these see it
		VkAccessFlags        syncedAccess = 0;
		VkImageLayout        layout       = VK_IMAGE_LAYOUT_UNDEFINED;
		uint32_t             overlap      = 0; //!< scope of beginStorageOverlap of the last write
	};

	/// Entries stay from one recording of a list to the next, so that a submission costs no memory management. entryOf() makes the ones of older recordings new.
	struct BufferEntry
	{
		uint64_t    recording = 0;     //!< Recording::id
		Buffer*     buffer  = NULL;
		Storage*    storage = NULL;
		AccessState state;
		int32_t     discard = -1;      //!< in Recording::discards
		bool        preWritten = false;
		uint8_t     stages  = 0;       //!< where it is or was bound, by Stage
		bool        vertex  = false;
		bool        index   = false;

		bool touched() const { return 0 != (state.writeStages | state.readStages); }
	};

	struct TextureEntry
	{
		uint64_t                 recording = 0;
		Texture*                 texture = NULL;
		bool                     split   = false;
		AccessState              all;
		std::vector<AccessState> subs;             //!< when split, by subresource
		uint32_t                 clears  = 0;      //!< pending ones
		uint32_t                 targets = 0;      //!< bound as colour or depth target
		uint32_t                 storage[2] = {};  //!< bound as storage: graphics, compute
		bool                     touched = false;
	};

	/// By the slot of the object. Entries never move.
	template<typename Ty>
	struct EntryTable
	{
		Ty& operator[](uint32_t _slot)
		{
			const uint32_t chunk = _slot / kChunk;
			if (chunk >= chunks.size() ) { chunks.resize(chunk + 1); }
			if (!chunks[chunk]) { chunks[chunk].reset(new Ty[kChunk]); }
			return chunks[chunk][_slot % kChunk];
		}

		static constexpr uint32_t kChunk = 256;
		std::vector<std::unique_ptr<Ty[]>> chunks;
	};

	/// The descriptor sets of a recording by what is in them. What a set names lives as long as the recording, so no handle in here can have come to mean another object.
	struct SetCache
	{
		struct Entry { uint64_t recording = 0, hash = 0; const SetLayout* layout = NULL; VkDescriptorSet set = VK_NULL_HANDLE; uint32_t first = 0; };

		static constexpr uint32_t kEntries = 2048;
		std::vector<Entry>          entries;       //!< by hash; a new one takes the place of an old one
		std::vector<DescriptorData> contents;
	};

	struct Need //!< what a command does with a resource
	{
		VkPipelineStageFlags stages;
		VkAccessFlags        access;
		bool                 write;
	};

	struct Batch //!< barriers to come
	{
		VkPipelineStageFlags src = 0, dst = 0;
		VkAccessFlags        srcAccess = 0, dstAccess = 0; //!< of buffers
		std::vector<VkImageMemoryBarrier> images;

		bool empty() const { return 0 == dst; }
	};

	struct Bound
	{
		View*         view    = NULL;
		TextureEntry* texture = NULL;
		BufferEntry*  buffer  = NULL;
		BufferEntry*  counter = NULL;
	};

	struct PendingClear
	{
		View*         view;
		TextureEntry* entry;
		uint32_t      flags;    //!< ClearFlag for depth
		bool          discard;
		VkClearValue  value;
	};

	struct Dirty
	{
		enum Enum : uint32_t
		{
			Pipeline = 0x100, Vertices = 0x200, Indices = 0x400, Viewports = 0x800, Scissors = 0x1000, Factor = 0x2000, StencilRef = 0x4000,
			AllStages = 0x3f, //!< 1 << Stage
			GraphicsStages = 0x1f,
			All = 0x7f3f
		};
	};

	struct CommandList
	{
		std::string    name;
		Ref<Recording> recording;
		bool           open = false;

		EntryTable<BufferEntry>    bufferEntries;  //!< by Buffer::slot
		EntryTable<TextureEntry>   textureEntries;
		std::vector<TextureEntry*> textures;       //!< of this recording
		std::vector<PendingClear>                  clears;
		Batch    batch;
		uint32_t epoch   = 1;     //!< goes up when something may have to be waited for that did not before
		uint32_t overlap = 0;     //!< the open scope of beginStorageOverlap, 0: none
		uint32_t overlaps = 0;
		bool     readWhileWritten = false; //!< setReadWhileWritten

		// -- What the caller set
		struct State
		{
			Shader*        shaders[Stage::Count] = {};
			InputLayout*   layout   = NULL;
			Topology::Enum topology = Topology::TriangleList;
			struct Stream   { BufferEntry* entry; uint32_t stride, offset; } streams[kMaxVertexStreams] = {};
			struct Index    { BufferEntry* entry; uint32_t offset; bool index32; } index = {};
			struct Constant { BufferEntry* entry; uint32_t offset, size; } constants[Stage::Count][kMaxConstantSlots] = {};
			Bound          textures[Stage::Count][kMaxTextureSlots];
			Sampler*       samplers[Stage::Count][kMaxSamplerSlots] = {};
			Bound          storage[2][kMaxStorageSlots];
			Bound          colors[kMaxColorTargets];
			Bound          depth;
			Bound          resolves[kMaxColorTargets]; //!< with the pass (TargetActions)
			uint32_t       numColors = 0;
			uint8_t        dropColors = 0, dropDepth = 0; //!< StoreAction::Discard, see PassKey
			uint8_t        lostColors = 0, lostDepth = 0; //!< a pass has thrown them away since
			uint32_t       numViewports = 0, numScissors = 0;
			Viewport       viewports[kMaxViewports] = {};
			ScissorRect    scissors[kMaxViewports] = {};
			const BlendState*  blend  = defaultBlend();
			const RasterState* raster = defaultRaster();
			const DepthState*  depthState = defaultDepth();
			float          factor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
			uint32_t       sampleMask = UINT32_MAX;
			uint8_t        stencilRef = 0;
		} state;

		// -- What the command buffer has
		uint32_t        dirty = Dirty::All;
		uint32_t        stageEpoch[Stage::Count] = {};
		uint32_t        inputEpoch = 0;
		std::vector<DescriptorData> data[Stage::Count];
		const SetLayout* dataLayout[Stage::Count] = {};
		VkDescriptorSet sets[Stage::Count] = {};
		uint32_t        offsets[Stage::Count][kMaxDynamic] = {}; //!< Shader::dynamic
		SetCache        setCache;
		uint32_t        setsToBind = 0;            //!< 1 << Stage
		std::vector<DescriptorData> scratch;
		const Pipeline* pipeline = NULL;
		VkPipelineLayout boundLayout = VK_NULL_HANDLE;
		VkPipeline      computePipeline = VK_NULL_HANDLE;
		VkPipelineLayout computeLayout = VK_NULL_HANDLE;
		uint32_t        pipelineViewports = 1;

		bool            inPass = false;
		PassFormats     passFormats;
		uint32_t        passReadOnly = 0;
		VkExtent2D      passExtent = {};
		uint32_t        passLayers = 1;

		// -- Queries
		std::vector<Query*> occlusion;             //!< begun
		std::vector<Ref<QueryResult>> occlusionResults;
		int32_t         segment = -1;              //!< the running one

		VkCommandBuffer cmd() const { return recording->main; }
	};

	bool recordingNow(CommandList* _list);
	BufferEntry*  entryOf(CommandList* _list, Buffer* _buffer);
	TextureEntry* entryOf(CommandList* _list, Texture* _texture);

	/// Adds the barriers a command needs to the batch, and notes what it does. Clears of the texture that still wait are done first.
	void need(CommandList* _list, BufferEntry* _entry, const Need& _need);
	void need(CommandList* _list, TextureEntry* _entry, uint32_t _mip, uint32_t _mips, uint32_t _layer, uint32_t _layers, VkImageLayout _layout, const Need& _need);
	void needSubresource(CommandList* _list, TextureEntry* _entry, uint32_t _subresource, VkImageLayout _layout, const Need& _need);
	/// Records them. No render pass may be open.
	void flushBarriers(CommandList* _list);
	uint32_t readOnlyMask(const View* _depth);               //!< 1: depth, 2: stencil
	bool overlaps(const View* _a, const View* _b);           //!< do they share texels
	void prepareTargets(CommandList* _list);                 //!< barriers of what is bound as targets
	void beginPass(CommandList* _list);
	void countPass(const PassKey& _key);                     //!< for Stats
	void endPass(CommandList* _list);
	void flushClears(CommandList* _list, TextureEntry* _entry); //!< NULL: all

	void bindView(CommandList* _list, View* _view, Bound* _bound);
	/// clearColor, clearDepth and discard. `_flags`: ClearFlag for a depth view.
	void addClear(CommandList* _list, View* _view, uint32_t _flags, bool _discard, const VkClearValue& _value);
	VkBufferView texelView(CommandList* _list, const Bound& _bound);

	constexpr Need kCopyFrom = { VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT,  false };
	constexpr Need kCopyTo   = { VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, true };

	uint32_t newQuery(Recording* _recording, QueryType::Enum _type); //!< reset in `pre`
	void openSegment(CommandList* _list);
	void closeSegment(CommandList* _list);

} } } // namespace bgfx::nue::d3d

#endif // BGFX_NUE_D3D_VK_LIST_H_HEADER_GUARD
