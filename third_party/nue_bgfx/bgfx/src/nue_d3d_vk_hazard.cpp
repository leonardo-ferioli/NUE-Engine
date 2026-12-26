/*
 * nue::d3d on Vulkan: what a list did with every resource, the barriers that follow from it, and render passes. See nue_d3d_vk_list.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk_list.h"

#include <algorithm>

namespace bgfx { namespace nue { namespace d3d
{
	// ---- Hazards

	BufferEntry* entryOf(CommandList* _list, Buffer* _buffer)
	{
		if (NULL == _buffer)
		{
			return NULL;
		}

		BufferEntry& entry = _list->bufferEntries[_buffer->slot.index];

		if (entry.recording != _list->recording->id)
		{
			entry = BufferEntry();
			entry.recording = _list->recording->id;
			const Ref<Storage> storage = currentStorage(_buffer);
			_list->recording->keep(_buffer);
			_list->recording->keep(storage.ptr);
			entry.buffer  = _buffer;
			entry.storage = storage.ptr;
		}
		return &entry;
	}

	TextureEntry* entryOf(CommandList* _list, Texture* _texture)
	{
		if (NULL == _texture)
		{
			return NULL;
		}

		TextureEntry& entry = _list->textureEntries[_texture->slot.index];

		if (entry.recording != _list->recording->id)
		{
			std::vector<AccessState> subs = std::move(entry.subs); // for its memory
			entry = TextureEntry();
			entry.subs      = std::move(subs);
			entry.recording = _list->recording->id;
			_list->textures.push_back(&entry);
			_list->recording->keep(_texture);
			entry.texture    = _texture;
			entry.all.layout = _texture->home;
		}
		return &entry;
	}

	namespace
	{
		constexpr VkAccessFlags kWrites = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
			| VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_HOST_WRITE_BIT | VK_ACCESS_MEMORY_WRITE_BIT;

		struct Wait { VkPipelineStageFlags stages; VkAccessFlags access; };

		/// Goes from one use of a resource to the next. True: a barrier from `_wait` to the new use is needed.
		bool step(AccessState& _state, VkImageLayout _layout, const Need& _need, uint32_t _overlap, Wait* _wait)
		{
			const bool moves = _layout != _state.layout;

			if (_need.write || moves)
			{
				if (_need.write && !moves && 0 != _overlap && _state.overlap == _overlap && 0 == _state.readStages)
				{
					// The caller said that these writes do not collide.
					_state.writeStages |= _need.stages;
					_state.writeAccess |= _need.access & kWrites;
					return false;
				}

				_wait->stages = _state.writeStages | _state.readStages;
				_wait->access = _state.writeAccess;
				const bool first = 0 == _wait->stages;
				// The first use in a list comes after the barrier at its start; the same stage chains to that one and waits for nothing else.
				if (first) { _wait->stages = _need.stages; }

				_state.layout       = _layout;
				_state.writeStages  = _need.stages;
				_state.writeAccess  = _need.write ? _need.access & kWrites : 0;
				_state.readStages   = _need.write ? 0 : _need.stages;
				_state.syncedStages = _need.write ? 0 : _need.stages;
				_state.syncedAccess = _need.write ? 0 : _need.access;
				_state.overlap      = _need.write ? _overlap : 0;
				return moves || !first;
			}

			_state.readStages |= _need.stages;

			if (0 == _state.writeStages
			|| (0 == (_need.stages & ~_state.syncedStages) && 0 == (_need.access & ~_state.syncedAccess) ) )
			{
				return false;
			}

			_wait->stages = _state.writeStages;
			_wait->access = _state.writeAccess;
			// What was synced before has to be seen by the new pairs of stage and access too.
			_state.syncedStages |= _need.stages;
			_state.syncedAccess |= _need.access;
			return true;
		}

		bool same(const AccessState& _a, const AccessState& _b)
		{
			return _a.writeStages == _b.writeStages && _a.writeAccess == _b.writeAccess && _a.readStages == _b.readStages
				&& _a.syncedStages == _b.syncedStages && _a.syncedAccess == _b.syncedAccess && _a.layout == _b.layout && _a.overlap == _b.overlap;
		}

		void addImage(CommandList* _list, const TextureEntry* _entry, uint32_t _mip, uint32_t _mips, uint32_t _layer, uint32_t _layers
			, VkImageLayout _from, VkImageLayout _to, const Wait& _wait, const AccessState& _now, const Need& _need)
		{
			Batch& batch = _list->batch;
			const VkImageSubresourceRange range = { _entry->texture->aspect, _mip, _mips, _layer, _entry->texture->barrierLayers(_layers) };

			for (VkImageMemoryBarrier& other : batch.images)
			{
				const VkImageSubresourceRange& has = other.subresourceRange;
				if (other.image != _entry->texture->image || has.baseMipLevel >= _mip + _mips || _mip >= has.baseMipLevel + has.levelCount
				||  has.baseArrayLayer >= _layer + _layers || _layer >= has.baseArrayLayer + has.layerCount)
				{
					continue;
				}
				if (0 == memcmp(&has, &range, sizeof(range) ) )
				{
					// The same command needs it in two ways: one barrier to the last layout for both.
					other.newLayout      = _to;
					other.dstAccessMask |= _need.access;
					batch.dst           |= _need.stages;
					return;
				}
				flushBarriers(_list); // part of it: one after the other
				break;
			}

			batch.src |= _wait.stages;
			batch.dst |= _need.stages;
			VkImageMemoryBarrier imb = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
			imb.srcAccessMask       = _wait.access;
			imb.dstAccessMask       = _need.access | _now.syncedAccess;
			imb.oldLayout           = _from;
			imb.newLayout           = _to;
			imb.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			imb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			imb.image               = _entry->texture->image;
			imb.subresourceRange    = range;
			batch.dst |= _now.syncedStages;
			batch.images.push_back(imb);
		}
	}

	/// Only writes of shaders may overlap (beginStorageOverlap).
	static uint32_t overlapOf(const CommandList* _list, const Need& _need) { return 0 != (_need.access & VK_ACCESS_SHADER_WRITE_BIT) ? _list->overlap : 0; }

	void need(CommandList* _list, BufferEntry* _entry, const Need& _need)
	{
		Wait wait;
		if (_need.write) { ++_list->epoch; }

		if (step(_entry->state, VK_IMAGE_LAYOUT_UNDEFINED, _need, overlapOf(_list, _need), &wait) )
		{
			Batch& batch = _list->batch;
			batch.src       |= wait.stages;
			batch.srcAccess |= wait.access;
			batch.dst       |= _need.stages | _entry->state.syncedStages;
			batch.dstAccess |= _need.access | _entry->state.syncedAccess;
		}
	}

	void need(CommandList* _list, TextureEntry* _entry, uint32_t _mip, uint32_t _mips, uint32_t _layer, uint32_t _layers, VkImageLayout _layout, const Need& _need)
	{
		if (0 != _entry->clears)
		{
			flushClears(_list, _entry);
		}
		_entry->touched = true;

		// What most textures are to a list: read, and nothing else. All of it is noted then, which a later write waits for a little longer.
		if (!_need.write && !_entry->split && 0 == _entry->all.writeStages && _entry->all.layout == _layout)
		{
			_entry->all.readStages |= _need.stages;
			return;
		}

		const TextureDesc& desc = _entry->texture->desc;
		const bool whole = 0 == _mip && desc.mips == _mips && 0 == _layer && desc.layers == _layers;
		Wait wait;

		if (whole && !_entry->split)
		{
			const VkImageLayout from = _entry->all.layout;
			if (_need.write || from != _layout) { ++_list->epoch; }

			if (step(_entry->all, _layout, _need, overlapOf(_list, _need), &wait) )
			{
				addImage(_list, _entry, 0, desc.mips, 0, desc.layers, from, _layout, wait, _entry->all, _need);
			}
			return;
		}

		if (!_entry->split)
		{
			_entry->subs.assign(_entry->texture->numSubresources(), _entry->all);
			_entry->split = true;
		}

		for (uint32_t mip = _mip; mip < _mip + _mips; ++mip)
		{
			for (uint32_t layer = _layer; layer < _layer + _layers;)
			{
				// neighbours in the same state go together
				AccessState& first = _entry->subs[mip + layer * desc.mips];
				const AccessState before = first;
				uint32_t num = 1;
				while (layer + num < _layer + _layers && same(before, _entry->subs[mip + (layer + num) * desc.mips]) ) { ++num; }

				if (_need.write || before.layout != _layout) { ++_list->epoch; }
				const bool barrier = step(first, _layout, _need, overlapOf(_list, _need), &wait);
				if (barrier) { addImage(_list, _entry, mip, 1, layer, num, before.layout, _layout, wait, first, _need); }

				const AccessState after = first;
				for (uint32_t ii = 1; ii < num; ++ii) { _entry->subs[mip + (layer + ii) * desc.mips] = after; }
				layer += num;
			}
		}

		if (whole)
		{
			bool equal = true;
			for (const AccessState& sub : _entry->subs) { equal &= same(sub, _entry->subs[0]); }
			if (equal)
			{
				_entry->all   = _entry->subs[0];
				_entry->split = false;
			}
		}
	}

	void needSubresource(CommandList* _list, TextureEntry* _entry, uint32_t _subresource, VkImageLayout _layout, const Need& _need)
	{
		const uint32_t mips = _entry->texture->desc.mips;
		need(_list, _entry, _subresource % mips, 1, _subresource / mips, 1, _layout, _need);
	}

	void flushBarriers(CommandList* _list)
	{
		Batch& batch = _list->batch;

		if (batch.empty() )
		{
			return;
		}
		if (_list->inPass)
		{
			endPass(_list);
		}

		VkMemoryBarrier mb = { VK_STRUCTURE_TYPE_MEMORY_BARRIER, NULL, batch.srcAccess, batch.dstAccess };
		vkCmdPipelineBarrier(_list->cmd(), batch.src, batch.dst, 0, 0 != batch.dstAccess ? 1 : 0, &mb, 0, NULL, uint32_t(batch.images.size() ), batch.images.data() );
		++s_dev->barriers;
		batch.src = batch.dst = 0;
		batch.srcAccess = batch.dstAccess = 0;
		batch.images.clear();
	}

	// ---- Render passes

	namespace
	{
		constexpr Need kColorTarget = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, true };
		constexpr VkPipelineStageFlags kDepthStages = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
		constexpr Need kDepthTarget = { kDepthStages, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, true };
		/// One of depth and stencil is only read, by the shaders too.
		constexpr Need kDepthHalf   = { VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, true };
		constexpr Need kDepthRead   = { kDepthStages, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT, false };

	}

	static bool hasStencil(VkFormat _format)
	{
		return VK_FORMAT_D24_UNORM_S8_UINT == _format || VK_FORMAT_D32_SFLOAT_S8_UINT == _format || VK_FORMAT_D16_UNORM_S8_UINT == _format;
	}

	uint32_t readOnlyMask(const View* _depth)
	{
		const uint32_t aspects = 0 != (_depth->texture->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) ? 3 : 1;
		uint32_t mask = (_depth->desc.readOnlyDepth ? 1 : 0) | (_depth->desc.readOnlyStencil ? 2 : 0);
		if (1 == aspects) { mask = 0 != (mask & 1) ? 3 : 0; } // without stencil there is one layout to read
		return mask;
	}

	namespace
	{
		/// The layers that a view of a target covers, as subresources of the image.
		void targetRange(const View* _view, uint32_t* _layer, uint32_t* _layers)
		{
			const bool slices = Dim::Tex3D == _view->texture->desc.dim;
			*_layer  = slices ? 0 : _view->desc.layer;
			*_layers = slices ? 1 : _view->desc.layers;
		}

		bool sameTarget(const View* _a, const View* _b)
		{
			return _a == _b || (_a->texture.ptr == _b->texture.ptr && _a->desc.mip == _b->desc.mip && _a->desc.layer == _b->desc.layer
				&& _a->desc.layers == _b->desc.layers && _a->format == _b->format);
		}

	}

	bool overlaps(const View* _a, const View* _b)
	{
		const auto crosses = [](uint32_t _x, uint32_t _nx, uint32_t _y, uint32_t _ny) { return _x < _y + _ny && _y < _x + _nx; };
		return _a->texture.ptr == _b->texture.ptr
			&& crosses(_a->desc.mip, _a->desc.mips, _b->desc.mip, _b->desc.mips)
			&& (Dim::Tex3D == _a->texture->desc.dim || crosses(_a->desc.layer, _a->desc.layers, _b->desc.layer, _b->desc.layers) );
	}

	namespace
	{
		void needTarget(CommandList* _list, const Bound& _bound, bool _depth)
		{
			uint32_t layer, layers;
			targetRange(_bound.view, &layer, &layers);

			if (_depth)
			{
				const uint32_t readOnly = readOnlyMask(_bound.view);
				need(_list, _bound.texture, _bound.view->desc.mip, 1, layer, layers, depthLayout(readOnly), 3 == readOnly ? kDepthRead : 0 == readOnly ? kDepthTarget : kDepthHalf);
			}
			else
			{
				need(_list, _bound.texture, _bound.view->desc.mip, 1, layer, layers, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kColorTarget);
			}
		}

		struct Attachments
		{
			PassKey      key;
			VkImageView  views[kMaxColorTargets * 2 + 1];
			VkClearValue values[kMaxColorTargets * 2 + 1];
			uint32_t     num;
			VkExtent2D   extent;
			uint32_t     layers;

			Attachments() { memset(this, 0, sizeof(*this) ); key.formats.samples = 1; extent = { UINT32_MAX, UINT32_MAX }; layers = UINT32_MAX; }

			void add(const View* _view)
			{
				const uint32_t mip = _view->desc.mip;
				extent.width  = std::min(extent.width,  _view->texture->mipWidth(mip) );
				extent.height = std::min(extent.height, _view->texture->mipHeight(mip) );
				layers        = std::min(layers, _view->desc.layers);
				key.formats.samples = _view->texture->desc.samples;
				views[num++]  = _view->image;
			}

			/// After all others.
			void addResolve(const View* _view, uint32_t _color)
			{
				const uint32_t mip = _view->desc.mip;
				key.resolve     |= uint8_t(1 << _color);
				key.resolveLoad |= extent.width < _view->texture->mipWidth(mip) || extent.height < _view->texture->mipHeight(mip) ? 1 : 0;
				views[num++]     = _view->image;
			}
		};

		void beginVkPass(CommandList* _list, const Attachments& _at)
		{
			const VkRenderPass pass = getRenderPass(_at.key);
			VkFramebufferCreateInfo fci = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, NULL, 0, pass, _at.num, _at.views, _at.extent.width, _at.extent.height, _at.layers };
			VkFramebuffer frameBuffer = VK_NULL_HANDLE;
			check(vkCreateFramebuffer(s_dev->host.device, &fci, s_dev->host.allocator, &frameBuffer), "vkCreateFramebuffer");
			_list->recording->framebuffers.push_back(frameBuffer);

			VkRenderPassBeginInfo rpbi = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, NULL, pass, frameBuffer, { { 0, 0 }, _at.extent }, _at.num, _at.values };
			vkCmdBeginRenderPass(_list->cmd(), &rpbi, VK_SUBPASS_CONTENTS_INLINE);
			countPass(_at.key);
		}

		/// Gives the clears that wait for this target to the pass that is about to begin.
		void takeClears(CommandList* _list, const Bound& _bound, bool _depth, uint8_t* _load, uint8_t* _stencilLoad, VkClearValue* _value)
		{
			for (size_t ii = 0; ii < _list->clears.size() && 0 != _bound.texture->clears;)
			{
				const PendingClear clear = _list->clears[ii];

				if (clear.entry != _bound.texture || !sameTarget(clear.view, _bound.view) )
				{
					++ii;
					continue;
				}

				const uint8_t load = clear.discard ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : VK_ATTACHMENT_LOAD_OP_CLEAR;
				if (!_depth)
				{
					*_load = load;
					_value->color = clear.value.color;
				}
				else
				{
					if (0 != (clear.flags & ClearFlag::Depth) )   { *_load        = load; _value->depthStencil.depth   = clear.value.depthStencil.depth; }
					if (0 != (clear.flags & ClearFlag::Stencil) ) { *_stencilLoad = load; _value->depthStencil.stencil = clear.value.depthStencil.stencil; }
				}
				_list->clears.erase(_list->clears.begin() + ptrdiff_t(ii) );
				--clear.entry->clears;
			}
		}
	}

	/// Before the barriers of a draw: what is left of older clears of the targets has to run on its own when it is not for exactly this view.
	void prepareTargets(CommandList* _list)
	{
		CommandList::State& state = _list->state;

		// A pass clears what all its targets have: with targets of several sizes the clears go alone.
		const View* first = NULL;
		bool uniform = true;
		for (uint32_t ii = 0; ii <= state.numColors; ++ii)
		{
			const View* view = ii == state.numColors ? state.depth.view : state.colors[ii].view;
			if (NULL == view) { continue; }
			if (NULL == first) { first = view; }
			uniform &= first->texture->mipWidth(first->desc.mip) == view->texture->mipWidth(view->desc.mip)
				&& first->texture->mipHeight(first->desc.mip) == view->texture->mipHeight(view->desc.mip) && first->desc.layers == view->desc.layers;
		}

		const auto prepare = [&](const Bound& _bound, bool _depth)
		{
			if (NULL == _bound.view)
			{
				return;
			}

			bool other = 0 != _bound.texture->clears && (!uniform || (_depth && 0 != readOnlyMask(_bound.view) ) );
			for (const PendingClear& clear : _list->clears)
			{
				other |= clear.entry == _bound.texture && !sameTarget(clear.view, _bound.view);
			}
			if (other)
			{
				flushClears(_list, _bound.texture);
			}

			const uint32_t clears = _bound.texture->clears; // the pass does these
			_bound.texture->clears = 0;
			needTarget(_list, _bound, _depth);
			_bound.texture->clears = clears;
		};

		for (uint32_t ii = 0; ii < state.numColors; ++ii) { prepare(state.colors[ii], false); }
		prepare(state.depth, true);
		for (uint32_t ii = 0; ii < state.numColors; ++ii)
		{
			if (NULL != state.resolves[ii].view) { needTarget(_list, state.resolves[ii], false); }
		}
	}

	void countPass(const PassKey& _key)
	{
		uint32_t loads = 0, stores = 0;
		for (uint32_t ii = 0; ii < _key.formats.num; ++ii)
		{
			if (VK_FORMAT_UNDEFINED == _key.formats.colors[ii]) { continue; }
			loads  += VK_ATTACHMENT_LOAD_OP_LOAD == _key.colorLoad[ii] ? 1 : 0;
			stores += (0 == (_key.dropColors & (1 << ii) ) ? 1 : 0) + (0 != (_key.resolve & (1 << ii) ) ? 1 : 0);
		}
		if (VK_FORMAT_UNDEFINED != _key.formats.depth)
		{
			const uint32_t parts = hasStencil(_key.formats.depth) ? 3 : 1;
			loads  += VK_ATTACHMENT_LOAD_OP_LOAD == _key.depthLoad || (3 == parts && VK_ATTACHMENT_LOAD_OP_LOAD == _key.stencilLoad) ? 1 : 0;
			stores += 0 != (parts & ~(_key.dropDepth | _key.readOnly) ) ? 1 : 0;
		}
		s_dev->loads  += loads;
		s_dev->stores += stores;
		++s_dev->passes;
	}

	namespace
	{
		/// A target of the pass that begins has to be loaded, but a pass before has thrown it away.
		void lostTarget(uint8_t& _lost, uint8_t _bit, uint8_t& _load)
		{
			if (0 != (_lost & _bit) && VK_ATTACHMENT_LOAD_OP_LOAD == _load)
			{
				if (0 == s_dev->targetsLost++) { message("a target is drawn on again after StoreAction::Discard: something ended its render pass, or it has to be stored"); }
				_load = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
			}
			_lost &= uint8_t(~_bit);
		}
	}

	void beginPass(CommandList* _list)
	{
		CommandList::State& state = _list->state;
		Attachments at;
		at.key.formats.num = state.numColors;

		for (uint32_t ii = 0; ii < state.numColors; ++ii)
		{
			const Bound& bound = state.colors[ii];
			if (NULL != bound.view)
			{
				at.key.formats.colors[ii] = bound.view->format;
				takeClears(_list, bound, false, &at.key.colorLoad[ii], NULL, &at.values[at.num]);
				lostTarget(state.lostColors, uint8_t(1 << ii), at.key.colorLoad[ii]);
				at.add(bound.view);
			}
		}
		if (NULL != state.depth.view)
		{
			at.key.formats.depth = state.depth.view->format;
			at.key.readOnly      = uint8_t(readOnlyMask(state.depth.view) );
			takeClears(_list, state.depth, true, &at.key.depthLoad, &at.key.stencilLoad, &at.values[at.num]);
			lostTarget(state.lostDepth, 1, at.key.depthLoad);
			lostTarget(state.lostDepth, 2, at.key.stencilLoad);
			at.add(state.depth.view);
		}
		if (0 == at.num)
		{
			// Only storage views: the viewport says how large the picture is.
			const VkPhysicalDeviceLimits& limits = s_dev->properties.limits;
			const Viewport& vp = state.viewports[0];
			const float width = 0 == state.numViewports ? 1.0f : vp.x + vp.width, height = 0 == state.numViewports ? 1.0f : vp.y + vp.height;
			at.extent = { std::max(1u, std::min(limits.maxFramebufferWidth, uint32_t(std::max(1.0f, width) ) ) ), std::max(1u, std::min(limits.maxFramebufferHeight, uint32_t(std::max(1.0f, height) ) ) ) };
			at.layers = 1;
		}
		at.key.dropColors = state.dropColors;
		at.key.dropDepth  = state.dropDepth;
		for (uint32_t ii = 0; ii < state.numColors; ++ii)
		{
			if (NULL != state.resolves[ii].view) { at.addResolve(state.resolves[ii].view, ii); }
		}

		beginVkPass(_list, at);
		_list->inPass       = true;
		_list->passExtent   = at.extent;
		_list->passLayers   = at.layers;
		_list->dirty       |= Dirty::Scissors;

		if (0 != memcmp(&_list->passFormats, &at.key.formats, sizeof(PassFormats) ) || _list->passReadOnly != at.key.readOnly)
		{
			_list->passFormats  = at.key.formats;
			_list->passReadOnly = at.key.readOnly;
			_list->dirty       |= Dirty::Pipeline;
		}
		if (!_list->occlusion.empty() )
		{
			openSegment(_list);
		}
	}

	void endPass(CommandList* _list)
	{
		if (_list->inPass)
		{
			closeSegment(_list);
			vkCmdEndRenderPass(_list->cmd() );
			_list->inPass = false;
			_list->state.lostColors = _list->state.dropColors;
			_list->state.lostDepth  = _list->state.dropDepth;

			if (0 != _list->passReadOnly && !s_dev->storeNone && VK_FORMAT_UNDEFINED != _list->passFormats.depth)
			{
				// The pass stored the depth that it only read: for Vulkan that is a write.
				memoryBarrier(_list->cmd(), VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
					, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT
					, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_TRANSFER_READ_BIT);
			}
		}
	}

	void flushClears(CommandList* _list, TextureEntry* _entry)
	{
		if (_list->clears.empty() )
		{
			return;
		}

		std::vector<PendingClear> todo;
		for (size_t ii = 0; ii < _list->clears.size();)
		{
			if (NULL == _entry || _list->clears[ii].entry == _entry)
			{
				todo.push_back(_list->clears[ii]);
				--_list->clears[ii].entry->clears;
				_list->clears.erase(_list->clears.begin() + ptrdiff_t(ii) );
			}
			else
			{
				++ii;
			}
		}

		// The barriers that a draw has collected so far are for other textures and stay for later.
		Batch waiting;
		std::swap(waiting, _list->batch);

		for (const PendingClear& clear : todo)
		{
			if (clear.discard)
			{
				continue;
			}

			Bound bound;
			bound.view    = clear.view;
			bound.texture = clear.entry;
			const bool depth = ViewKind::Depth == clear.view->desc.kind;
			uint32_t layer, layers;
			targetRange(clear.view, &layer, &layers);
			need(_list, clear.entry, clear.view->desc.mip, 1, layer, layers, depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, depth ? kDepthTarget : kColorTarget);
			endPass(_list);
			flushBarriers(_list);

			Attachments at;
			if (depth)
			{
				at.key.formats.depth = clear.view->format;
				at.key.depthLoad     = 0 != (clear.flags & ClearFlag::Depth)   ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
				at.key.stencilLoad   = 0 != (clear.flags & ClearFlag::Stencil) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;
			}
			else
			{
				at.key.formats.num       = 1;
				at.key.formats.colors[0] = clear.view->format;
				at.key.colorLoad[0]      = VK_ATTACHMENT_LOAD_OP_CLEAR;
			}
			at.values[0] = clear.value;
			at.add(clear.view);
			beginVkPass(_list, at);
			vkCmdEndRenderPass(_list->cmd() );
		}

		std::swap(waiting, _list->batch);
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
