/*
 * nue::d3d on Vulkan: command lists: what is bound, hazards, descriptors, render passes, draws and dispatches. See nue_d3d_vk_list.h.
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

		BufferEntry& entry = _list->bufferEntries[_buffer];

		if (NULL == entry.buffer)
		{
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

		TextureEntry& entry = _list->textureEntries[_texture];

		if (NULL == entry.texture)
		{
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
			const VkImageSubresourceRange range = { _entry->texture->aspect, _mip, _mips, _layer, _layers };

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
		constexpr Need kDepthRead   = { kDepthStages, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT, false };

		uint32_t readOnlyMask(const View* _depth)
		{
			const uint32_t aspects = 0 != (_depth->texture->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) ? 3 : 1;
			uint32_t mask = (_depth->desc.readOnlyDepth ? 1 : 0) | (_depth->desc.readOnlyStencil ? 2 : 0);
			if (1 == aspects) { mask = 0 != (mask & 1) ? 3 : 0; } // without stencil there is one layout to read
			return mask;
		}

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

		bool overlaps(const View* _a, const View* _b)
		{
			const auto crosses = [](uint32_t _x, uint32_t _nx, uint32_t _y, uint32_t _ny) { return _x < _y + _ny && _y < _x + _nx; };
			return _a->texture.ptr == _b->texture.ptr
				&& crosses(_a->desc.mip, _a->desc.mips, _b->desc.mip, _b->desc.mips)
				&& (Dim::Tex3D == _a->texture->desc.dim || crosses(_a->desc.layer, _a->desc.layers, _b->desc.layer, _b->desc.layers) );
		}

		void needTarget(CommandList* _list, const Bound& _bound, bool _depth)
		{
			uint32_t layer, layers;
			targetRange(_bound.view, &layer, &layers);

			if (_depth)
			{
				const uint32_t readOnly = readOnlyMask(_bound.view);
				need(_list, _bound.texture, _bound.view->desc.mip, 1, layer, layers, depthLayout(readOnly), 3 == readOnly ? kDepthRead : kDepthTarget);
			}
			else
			{
				need(_list, _bound.texture, _bound.view->desc.mip, 1, layer, layers, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kColorTarget);
			}
		}

		struct Attachments
		{
			PassKey      key;
			VkImageView  views[kMaxColorTargets + 1];
			VkClearValue values[kMaxColorTargets + 1];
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
			++s_dev->passes;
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
					at.add(bound.view);
				}
			}
			if (NULL != state.depth.view)
			{
				at.key.formats.depth = state.depth.view->format;
				at.key.readOnly      = uint8_t(readOnlyMask(state.depth.view) );
				takeClears(_list, state.depth, true, &at.key.depthLoad, &at.key.stencilLoad, &at.values[at.num]);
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
	}

	void endPass(CommandList* _list)
	{
		if (_list->inPass)
		{
			closeSegment(_list);
			vkCmdEndRenderPass(_list->cmd() );
			_list->inPass = false;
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

	// ---- Lists

	CommandList* createCommandList(const char* _name)
	{
		if (NULL == s_dev)
		{
			return NULL;
		}
		CommandList* list = new CommandList;
		list->name = NULL == _name ? "" : _name;
		return list;
	}

	void destroy(CommandList* _list)
	{
		if (NULL != _list && NULL != s_dev)
		{
			if (_list->open) { end(_list); }
			delete _list;
		}
	}

	namespace
	{
		/// Everything that is bound, again, in a new recording.
		void rebind(CommandList* _list)
		{
			CommandList::State& state = _list->state;
			Recording* recording = _list->recording.ptr;
			std::unordered_map<Buffer*, BufferEntry>   buffers;
			std::unordered_map<Texture*, TextureEntry> textures;
			buffers.swap(_list->bufferEntries); // the old entries say which buffer it was
			textures.swap(_list->textureEntries);

			const auto buffer = [&](BufferEntry*& _entry) { if (NULL != _entry) { _entry = entryOf(_list, _entry->buffer); } };
			const auto bound  = [&](Bound& _bound) { bindView(_list, _bound.view, &_bound); };

			for (uint32_t stage = 0; stage < Stage::Count; ++stage)
			{
				if (NULL != state.shaders[stage]) { recording->keep(state.shaders[stage]); }

				for (CommandList::State::Constant& constant : state.constants[stage])
				{
					buffer(constant.entry);
					if (NULL != constant.entry) { constant.entry->stages |= uint8_t(1 << stage); }
				}
				for (Bound& texture : state.textures[stage])
				{
					bound(texture);
					if (NULL != texture.buffer) { texture.buffer->stages |= uint8_t(1 << stage); }
				}
				for (Sampler* sampler : state.samplers[stage]) { if (NULL != sampler) { recording->keep(sampler); } }
			}
			if (NULL != state.layout) { recording->keep(state.layout); }
			for (CommandList::State::Stream& stream : state.streams)
			{
				buffer(stream.entry);
				if (NULL != stream.entry) { stream.entry->vertex = true; }
			}
			buffer(state.index.entry);
			if (NULL != state.index.entry) { state.index.entry->index = true; }

			for (uint32_t compute = 0; compute < 2; ++compute)
			{
				for (Bound& storage : state.storage[compute])
				{
					bound(storage);
					if (NULL != storage.texture) { ++storage.texture->storage[compute]; }
					if (NULL != storage.buffer)  { storage.buffer->stages |= 0 != compute ? 1 << Stage::Compute : Dirty::GraphicsStages; }
				}
			}
			for (Bound& color : state.colors)
			{
				bound(color);
				if (NULL != color.texture) { ++color.texture->targets; }
			}
			bound(state.depth);
			if (NULL != state.depth.texture) { ++state.depth.texture->targets; }
		}

	}

	bool recordingNow(CommandList* _list) { return NULL != _list && _list->open && NULL != s_dev; }

	void begin(CommandList* _list, bool _keepState)
	{
		if (NULL == _list || NULL == s_dev || _list->open)
		{
			return;
		}

		const Ref<Recording> old = _list->recording; // what is bound lives at least until it is bound again
		_list->recording = Ref<Recording>::adopt(takeRecording() );
		_list->recording->begin();
		_list->open  = true;
		_list->dirty = Dirty::All;
		_list->epoch = 1;
		_list->overlap = 0;
		_list->inPass  = false;
		_list->inputEpoch = 0;
		_list->pipeline = NULL;
		_list->boundLayout     = VK_NULL_HANDLE;
		_list->computePipeline = VK_NULL_HANDLE;
		_list->computeLayout   = VK_NULL_HANDLE;
		_list->setsToBind = 0;
		_list->clears.clear();
		_list->occlusion.clear();
		_list->occlusionResults.clear();
		_list->segment = -1;

		for (uint32_t stage = 0; stage < Stage::Count; ++stage)
		{
			_list->stageEpoch[stage] = 0;
			_list->sets[stage]       = VK_NULL_HANDLE;
			_list->dataLayout[stage] = NULL;
		}

		if (_keepState)
		{
			rebind(_list);
		}
		else
		{
			_list->bufferEntries.clear();
			_list->textureEntries.clear();
			_list->state = CommandList::State();
		}

		if (NULL != vkCmdBeginDebugUtilsLabelEXT && !_list->name.empty() )
		{
			beginMarker(_list, _list->name.c_str() );
		}
	}

	void end(CommandList* _list)
	{
		if (!recordingNow(_list) )
		{
			return;
		}

		endPass(_list);
		_list->occlusion.clear();
		_list->occlusionResults.clear();
		flushClears(_list, NULL);

		const Need home = { VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT, false };
		for (auto& item : _list->textureEntries)
		{
			TextureEntry& entry = item.second;
			if (entry.touched && (entry.split || entry.all.layout != entry.texture->home) )
			{
				need(_list, &entry, 0, entry.texture->desc.mips, 0, entry.texture->desc.layers, entry.texture->home, home);
			}
		}
		flushBarriers(_list);

		if (NULL != vkCmdEndDebugUtilsLabelEXT && !_list->name.empty() )
		{
			endMarker(_list);
		}
		_list->recording->end();
		_list->open = false;
	}

	Serial submit(CommandList* const* _lists, uint32_t _num)
	{
		if (NULL == s_dev)
		{
			return 0;
		}

		std::vector<Ref<Recording>> recordings;
		for (uint32_t ii = 0; ii < _num; ++ii)
		{
			if (NULL != _lists[ii] && !_lists[ii]->open && _lists[ii]->recording)
			{
				recordings.push_back(_lists[ii]->recording);
			}
			else
			{
				message("submit: list %u was not recorded and ended", ii);
			}
		}
		return submit(recordings);
	}

	// ---- State

	void bindView(CommandList* _list, View* _view, Bound* _bound)
	{
		*_bound = Bound();

		if (NULL != _view)
		{
			_list->recording->keep(_view);
			_bound->view    = _view;
			_bound->texture = entryOf(_list, _view->texture.ptr);
			_bound->buffer  = entryOf(_list, _view->buffer.ptr);
			_bound->counter = entryOf(_list, _view->counter.ptr);
		}
	}

	void setShader(CommandList* _list, Stage::Enum _stage, Shader* _shader)
	{
		if (!recordingNow(_list) || Stage::Count <= _stage || _list->state.shaders[_stage] == _shader) { return; }
		if (NULL != _shader)
		{
			if (_shader->stage != _stage) { message("setShader: %s is of another stage", _shader->name.c_str() ); return; }
			_list->recording->keep(_shader);
		}
		_list->state.shaders[_stage] = _shader;
		_list->dirty |= (1u << _stage) | (Stage::Compute == _stage ? 0 : Dirty::Pipeline);
	}

	void setInputLayout(CommandList* _list, InputLayout* _layout)
	{
		if (!recordingNow(_list) || _list->state.layout == _layout) { return; }
		if (NULL != _layout) { _list->recording->keep(_layout); }
		_list->state.layout = _layout;
		_list->dirty |= Dirty::Pipeline;
	}

	void setTopology(CommandList* _list, Topology::Enum _topology)
	{
		if (!recordingNow(_list) || _list->state.topology == _topology) { return; }
		_list->state.topology = _topology;
		_list->dirty |= Dirty::Pipeline;
	}

	void setVertexBuffers(CommandList* _list, uint32_t _first, uint32_t _num, Buffer* const* _buffers, const uint32_t* _strides, const uint32_t* _offsets)
	{
		if (!recordingNow(_list) ) { return; }

		for (uint32_t ii = 0; ii < _num && _first + ii < kMaxVertexStreams; ++ii)
		{
			CommandList::State::Stream& stream = _list->state.streams[_first + ii];
			BufferEntry* entry = NULL == _buffers ? NULL : entryOf(_list, _buffers[ii]);
			const uint32_t stride = NULL == entry || NULL == _strides ? 0 : _strides[ii];
			const uint32_t offset = NULL == entry || NULL == _offsets ? 0 : _offsets[ii];

			if (stream.entry == entry && stream.stride == stride && stream.offset == offset)
			{
				continue;
			}
			_list->dirty |= Dirty::Vertices | (stream.stride != stride || (NULL == stream.entry) != (NULL == entry) ? Dirty::Pipeline : 0);
			stream = { entry, stride, offset };
			if (NULL != entry) { entry->vertex = true; }
		}
	}

	void setIndexBuffer(CommandList* _list, Buffer* _buffer, uint32_t _offset, bool _index32)
	{
		if (!recordingNow(_list) ) { return; }
		BufferEntry* entry = entryOf(_list, _buffer);
		if (NULL != entry) { entry->index = true; }
		_list->state.index = { entry, _offset, _index32 };
		_list->dirty |= Dirty::Indices;
	}

	void setConstantBuffer(CommandList* _list, Stage::Enum _stage, uint32_t _slot, Buffer* _buffer, uint32_t _offset, uint32_t _size)
	{
		if (!recordingNow(_list) || Stage::Count <= _stage || kMaxConstantSlots <= _slot) { return; }

		BufferEntry* entry = entryOf(_list, _buffer);
		uint32_t size = 0;
		if (NULL != entry)
		{
			if (_offset >= _buffer->desc.size) { entry = NULL; }
			else                               { size  = std::min(std::min(_size, _buffer->desc.size - _offset), s_dev->caps.maxConstantBufferSize); }
		}
		CommandList::State::Constant& constant = _list->state.constants[_stage][_slot];
		if (constant.entry == entry && constant.offset == _offset && constant.size == size) { return; }
		if (NULL != entry) { entry->stages |= uint8_t(1 << _stage); }
		constant = { entry, _offset, size };
		_list->dirty |= 1u << _stage;
	}

	void setTextures(CommandList* _list, Stage::Enum _stage, uint32_t _first, uint32_t _num, View* const* _views)
	{
		if (!recordingNow(_list) || Stage::Count <= _stage) { return; }

		for (uint32_t ii = 0; ii < _num && _first + ii < kMaxTextureSlots; ++ii)
		{
			Bound& bound = _list->state.textures[_stage][_first + ii];
			View* view = NULL == _views ? NULL : _views[ii];
			if (bound.view != view)
			{
				bindView(_list, view, &bound);
				if (NULL != bound.buffer) { bound.buffer->stages |= uint8_t(1 << _stage); }
				_list->dirty |= 1u << _stage;
			}
		}
	}

	void setSamplers(CommandList* _list, Stage::Enum _stage, uint32_t _first, uint32_t _num, Sampler* const* _samplers)
	{
		if (!recordingNow(_list) || Stage::Count <= _stage) { return; }

		for (uint32_t ii = 0; ii < _num && _first + ii < kMaxSamplerSlots; ++ii)
		{
			Sampler*& bound  = _list->state.samplers[_stage][_first + ii];
			Sampler* sampler = NULL == _samplers ? NULL : _samplers[ii];
			if (bound != sampler)
			{
				if (NULL != sampler) { _list->recording->keep(sampler); }
				bound = sampler;
				_list->dirty |= 1u << _stage;
			}
		}
	}

	void setStorage(CommandList* _list, bool _compute, uint32_t _first, uint32_t _num, View* const* _views, const uint32_t* _counters)
	{
		if (!recordingNow(_list) ) { return; }

		for (uint32_t ii = 0; ii < _num && _first + ii < kMaxStorageSlots; ++ii)
		{
			Bound& bound = _list->state.storage[_compute][_first + ii];
			View* view = NULL == _views ? NULL : _views[ii];

			if (bound.view != view)
			{
				if (NULL != bound.texture) { --bound.texture->storage[_compute]; }
				bindView(_list, view, &bound);
				if (NULL != bound.texture) { ++bound.texture->storage[_compute]; }
				if (NULL != bound.buffer)  { bound.buffer->stages |= _compute ? 1 << Stage::Compute : Dirty::GraphicsStages; }
				_list->dirty |= _compute ? 1u << Stage::Compute : Dirty::GraphicsStages;
			}
			if (NULL != _counters && UINT32_MAX != _counters[ii] && NULL != bound.counter)
			{
				updateBuffer(_list, bound.counter->buffer, 0, 4, &_counters[ii]);
			}
		}
	}

	void setTargets(CommandList* _list, uint32_t _num, View* const* _colors, View* _depth)
	{
		if (!recordingNow(_list) ) { return; }

		CommandList::State& state = _list->state;
		const uint32_t num = std::min(_num, s_dev->caps.maxColorTargets);
		bool changed = state.numColors != num || state.depth.view != _depth;
		for (uint32_t ii = 0; ii < num; ++ii) { changed |= state.colors[ii].view != (NULL == _colors ? NULL : _colors[ii]); }

		if (!changed)
		{
			return;
		}

		endPass(_list);
		const auto bind = [&](Bound& _bound, View* _view)
		{
			if (NULL != _bound.texture) { --_bound.texture->targets; }
			bindView(_list, _view, &_bound);
			if (NULL != _bound.texture) { ++_bound.texture->targets; }
		};
		for (uint32_t ii = 0; ii < kMaxColorTargets; ++ii)
		{
			View* view = ii < num && NULL != _colors ? _colors[ii] : NULL;
			bind(state.colors[ii], NULL != view && ViewKind::Color == view->desc.kind ? view : NULL);
		}
		bind(state.depth, NULL != _depth && ViewKind::Depth == _depth->desc.kind ? _depth : NULL);
		state.numColors = num;
		_list->dirty   |= Dirty::GraphicsStages; // which textures may be read depends on it
	}

	void setViewports(CommandList* _list, uint32_t _num, const Viewport* _viewports)
	{
		if (!recordingNow(_list) ) { return; }
		CommandList::State& state = _list->state;
		const uint32_t num = std::min(_num, kMaxViewports);
		if (num == state.numViewports && 0 == memcmp(state.viewports, _viewports, num * sizeof(Viewport) ) ) { return; }
		if (num != state.numViewports) { _list->dirty |= Dirty::Pipeline | Dirty::Scissors; }
		if (_list->inPass && 0 == _list->passFormats.num && VK_FORMAT_UNDEFINED == _list->passFormats.depth) { endPass(_list); } // the viewport is its size
		memcpy(state.viewports, _viewports, num * sizeof(Viewport) );
		state.numViewports = num;
		_list->dirty |= Dirty::Viewports;
	}

	void setScissors(CommandList* _list, uint32_t _num, const ScissorRect* _rects)
	{
		if (!recordingNow(_list) ) { return; }
		_list->state.numScissors = std::min(_num, kMaxViewports);
		memcpy(_list->state.scissors, _rects, _list->state.numScissors * sizeof(ScissorRect) );
		_list->dirty |= Dirty::Scissors;
	}

	void setBlendState(CommandList* _list, BlendState* _state, const float _factor[4], uint32_t _sampleMask)
	{
		if (!recordingNow(_list) ) { return; }
		CommandList::State& state = _list->state;
		static const float s_one[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
		const float* factor = NULL == _factor ? s_one : _factor;
		const BlendState* blend = NULL == _state ? defaultBlend() : _state;

		if (state.blend != blend || state.sampleMask != _sampleMask)
		{
			state.blend      = blend;
			state.sampleMask = _sampleMask;
			_list->dirty    |= Dirty::Pipeline;
		}
		if (0 != memcmp(state.factor, factor, sizeof(state.factor) ) )
		{
			memcpy(state.factor, factor, sizeof(state.factor) );
			_list->dirty |= Dirty::Factor;
		}
	}

	void setRasterState(CommandList* _list, RasterState* _state)
	{
		if (!recordingNow(_list) ) { return; }
		const RasterState* raster = NULL == _state ? defaultRaster() : _state;
		if (raster != _list->state.raster)
		{
			_list->state.raster = raster;
			_list->dirty |= Dirty::Pipeline | Dirty::Scissors;
		}
	}

	void setDepthState(CommandList* _list, DepthState* _state, uint8_t _stencilRef)
	{
		if (!recordingNow(_list) ) { return; }
		const DepthState* depth = NULL == _state ? defaultDepth() : _state;
		if (depth != _list->state.depthState)        { _list->state.depthState = depth;       _list->dirty |= Dirty::Pipeline; }
		if (_stencilRef != _list->state.stencilRef)  { _list->state.stencilRef = _stencilRef; _list->dirty |= Dirty::StencilRef; }
	}

	void clearState(CommandList* _list)
	{
		if (!recordingNow(_list) ) { return; }
		endPass(_list);
		_list->state = CommandList::State();
		_list->dirty = Dirty::All;
		for (auto& item : _list->textureEntries)
		{
			item.second.targets = 0;
			item.second.storage[0] = item.second.storage[1] = 0;
		}
	}

	// ---- Descriptors

	VkBufferView texelView(CommandList* _list, const Bound& _bound)
	{
		View* view = _bound.view;

		if (view->texelStorage.ptr == _bound.buffer->storage)
		{
			return view->texels;
		}

		// The buffer was discarded since the view was made.
		const Storage* storage = _bound.buffer->storage;
		VkBufferViewCreateInfo bvci = { VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, NULL, 0, storage->buffer, view->format, storage->offset + view->desc.offset, view->desc.size };
		VkBufferView texels = VK_NULL_HANDLE;
		if (check(vkCreateBufferView(s_dev->host.device, &bvci, s_dev->host.allocator, &texels), "vkCreateBufferView") )
		{
			_list->recording->bufferViews.push_back(texels);
		}
		return texels;
	}

	namespace
	{
		VkPipelineStageFlags pipelineStage(uint32_t _stage)
		{
			static const VkPipelineStageFlags s_stages[] =
			{
				VK_PIPELINE_STAGE_VERTEX_SHADER_BIT, VK_PIPELINE_STAGE_TESSELLATION_CONTROL_SHADER_BIT, VK_PIPELINE_STAGE_TESSELLATION_EVALUATION_SHADER_BIT,
				VK_PIPELINE_STAGE_GEOMETRY_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
			};
			return s_stages[_stage];
		}

		/// The layout a texture is read in: the depth target may be bound at the same time when its view is read-only.
		VkImageLayout sampledLayout(CommandList* _list, const TextureEntry* _entry, bool _graphics)
		{
			const Bound& depth = _list->state.depth;

			if (_graphics && 0 != _entry->targets && depth.texture == _entry)
			{
				return depthLayout(readOnlyMask(depth.view) );
			}
			return 0 != (_entry->texture->desc.flags & TextureFlag::Shared) ? VK_IMAGE_LAYOUT_GENERAL
				: 0 != (_entry->texture->aspect & VK_IMAGE_ASPECT_COLOR_BIT) ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
				: VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL
				;
		}

		/// Is part of this view written by the same draw or dispatch? Then it reads as empty, as Direct3D has it.
		bool written(CommandList* _list, const Bound& _bound, bool _compute, bool _checkStorage)
		{
			const CommandList::State& state = _list->state;

			if (!_compute && 0 != _bound.texture->targets)
			{
				for (uint32_t ii = 0; ii < state.numColors; ++ii)
				{
					if (NULL != state.colors[ii].view && overlaps(state.colors[ii].view, _bound.view) ) { return true; }
				}
				if (NULL != state.depth.view && state.depth.texture == _bound.texture)
				{
					const uint32_t aspect = _bound.view->desc.stencil ? 2 : 1;
					if (0 == (readOnlyMask(state.depth.view) & aspect) && overlaps(state.depth.view, _bound.view) ) { return true; }
				}
			}
			if (_checkStorage && 0 != _bound.texture->storage[_compute])
			{
				for (const Bound& storage : state.storage[_compute])
				{
					if (NULL != storage.view && storage.texture == _bound.texture && overlaps(storage.view, _bound.view) ) { return true; }
				}
			}
			return false;
		}

		VkDescriptorBufferInfo zeroRange(uint32_t _limit)
		{
			if (s_dev->nullDescriptors)
			{
				return { VK_NULL_HANDLE, 0, VK_WHOLE_SIZE };
			}
			const Buffer* zero = zeroBuffer();
			return { zero->storage->buffer, zero->storage->offset, std::min(zero->desc.size, _limit) };
		}

		VkDescriptorBufferInfo range(const BufferEntry* _entry, uint32_t _offset, uint32_t _size, uint32_t _limit)
		{
			return { _entry->storage->buffer, uint64_t(_entry->storage->offset) + _offset, std::min(_size, _limit) };
		}

		/// Asks for the barriers of everything the shader of a stage uses, and writes its descriptors to `_out` (NULL: only the barriers). Returns true when it
		/// has storage views, which have to be looked at for every draw.
		bool resolveStage(CommandList* _list, uint32_t _stage, DescriptorData* _out)
		{
			CommandList::State& state = _list->state;
			const Shader* shader  = state.shaders[_stage];
			const bool    compute = Stage::Compute == _stage;
			const VkPipelineStageFlags stage = pipelineStage(_stage);
			const Need read  = { stage, VK_ACCESS_SHADER_READ_BIT, false };
			const Need write = { stage, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT, true };
			const Need fetch = { stage, VK_ACCESS_UNIFORM_READ_BIT, false };
			const bool null  = s_dev->nullDescriptors;
			bool storageUsed = false;

			for (uint32_t bb = 0, num = uint32_t(shader->bindings.size() ); bb < num; ++bb)
			{
				const Binding& binding = shader->bindings[bb];
				DescriptorData ignored;

				for (uint32_t ii = 0; ii < binding.count; ++ii)
				{
					const uint32_t slot = binding.slot + ii;
					DescriptorData& out = NULL == _out ? ignored : _out[shader->first[bb] + ii];

					switch (binding.type)
					{
					case BindingType::ConstantBuffer:
						{
							const CommandList::State::Constant& constant = state.constants[_stage][slot];
							if (NULL != constant.entry)
							{
								need(_list, constant.entry, fetch);
								out.buffer = range(constant.entry, constant.offset, constant.size, s_dev->caps.maxConstantBufferSize);
							}
							else if (NULL != _out)
							{
								out.buffer = zeroRange(s_dev->caps.maxConstantBufferSize);
							}
						}
						break;

					case BindingType::Texture:
						{
							const Bound& bound = state.textures[_stage][slot];
							VkImageView image = VK_NULL_HANDLE;

							if (NULL != bound.texture && bound.view->numeric == binding.numeric && !written(_list, bound, compute, true) )
							{
								image = bound.view->imageView(binding.dim);
							}
							if (VK_NULL_HANDLE != image)
							{
								const bool volume = Dim::Tex3D == bound.texture->texture->desc.dim;
								const VkImageLayout layout = sampledLayout(_list, bound.texture, !compute);
								need(_list, bound.texture, bound.view->desc.mip, bound.view->desc.mips, volume ? 0 : bound.view->desc.layer, volume ? 1 : bound.view->desc.layers, layout, read);
								out.image = { VK_NULL_HANDLE, image, layout };
							}
							else if (NULL != _out)
							{
								View* zero = null ? NULL : zeroView(false, binding.numeric, binding.dim);
								out.image = { VK_NULL_HANDLE, NULL == zero ? VkImageView(VK_NULL_HANDLE) : zero->image, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
							}
						}
						break;

					case BindingType::TexelBuffer:
						{
							const Bound& bound = state.textures[_stage][slot];
							if (NULL != bound.buffer && ViewKind::Sampled == bound.view->desc.kind && bound.view->numeric == binding.numeric)
							{
								need(_list, bound.buffer, read);
								if (NULL != _out) { out.texels = texelView(_list, bound); }
							}
							else if (NULL != _out)
							{
								View* zero = null ? NULL : zeroTexelView(false, binding.numeric);
								out.texels = NULL == zero ? VkBufferView(VK_NULL_HANDLE) : zero->texels;
							}
						}
						break;

					case BindingType::RawBuffer:
						{
							const Bound& bound = state.textures[_stage][slot];
							if (NULL != bound.buffer && ViewKind::Raw == bound.view->desc.kind)
							{
								need(_list, bound.buffer, read);
								out.buffer = range(bound.buffer, bound.view->desc.offset, bound.view->desc.size, s_dev->caps.maxStorageBufferSize);
							}
							else if (NULL != _out)
							{
								out.buffer = zeroRange(s_dev->caps.maxStorageBufferSize);
							}
						}
						break;

					case BindingType::Sampler:
						if (NULL != _out)
						{
							const Sampler* sampler = state.samplers[_stage][slot];
							out.image = { NULL == sampler ? zeroSampler()->sampler : sampler->sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED };
						}
						break;

					case BindingType::StorageTexture:
						{
							const Bound& bound = state.storage[compute][slot];
							VkImageView image = VK_NULL_HANDLE;
							storageUsed = true;

							if (NULL != bound.texture && bound.view->numeric == binding.numeric && !written(_list, bound, compute, false) )
							{
								image = bound.view->imageView(binding.dim);
							}
							if (VK_NULL_HANDLE != image)
							{
								const bool volume = Dim::Tex3D == bound.texture->texture->desc.dim;
								need(_list, bound.texture, bound.view->desc.mip, 1, volume ? 0 : bound.view->desc.layer, volume ? 1 : bound.view->desc.layers, VK_IMAGE_LAYOUT_GENERAL, write);
								out.image = { VK_NULL_HANDLE, image, VK_IMAGE_LAYOUT_GENERAL };
							}
							else if (NULL != _out)
							{
								View* zero = null ? NULL : zeroView(true, binding.numeric, binding.dim);
								out.image = { VK_NULL_HANDLE, NULL == zero ? VkImageView(VK_NULL_HANDLE) : zero->image, VK_IMAGE_LAYOUT_GENERAL };
							}
						}
						break;

					case BindingType::StorageTexelBuffer:
						{
							const Bound& bound = state.storage[compute][slot];
							storageUsed = true;
							if (NULL != bound.buffer && VK_NULL_HANDLE != bound.view->texels && bound.view->numeric == binding.numeric)
							{
								need(_list, bound.buffer, write);
								if (NULL != _out) { out.texels = texelView(_list, bound); }
							}
							else if (NULL != _out)
							{
								View* zero = null ? NULL : zeroTexelView(true, binding.numeric);
								out.texels = NULL == zero ? VkBufferView(VK_NULL_HANDLE) : zero->texels;
							}
						}
						break;

					case BindingType::StorageBuffer:
					case BindingType::Counter:
						{
							const Bound& bound = state.storage[compute][slot];
							const bool counter = BindingType::Counter == binding.type;
							BufferEntry* entry = counter ? bound.counter : bound.buffer;
							storageUsed = true;
							if (NULL != entry)
							{
								need(_list, entry, write);
								out.buffer = counter ? range(entry, 0, 4, 4) : range(entry, bound.view->desc.offset, bound.view->desc.size, s_dev->caps.maxStorageBufferSize);
							}
							else if (NULL != _out)
							{
								out.buffer = zeroRange(s_dev->caps.maxStorageBufferSize);
							}
						}
						break;
					}
				}
			}
			return storageUsed;
		}

		VkDescriptorSet newSet(CommandList* _list, const SetLayout* _layout)
		{
			Recording* recording = _list->recording.ptr;

			for (uint32_t attempt = 0; attempt < 2; ++attempt)
			{
				if (recording->descriptorPool == recording->descriptorPools.size() )
				{
					static const VkDescriptorPoolSize s_sizes[] =
					{
						{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,       2048 },
						{ VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,        4096 },
						{ VK_DESCRIPTOR_TYPE_SAMPLER,              2048 },
						{ VK_DESCRIPTOR_TYPE_UNIFORM_TEXEL_BUFFER, 1024 },
						{ VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,       1024 },
						{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE,         256 },
						{ VK_DESCRIPTOR_TYPE_STORAGE_TEXEL_BUFFER,  256 },
					};
					VkDescriptorPoolCreateInfo dpci = { VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, NULL, 0, 1024, sizeof(s_sizes) / sizeof(s_sizes[0]), s_sizes };
					VkDescriptorPool pool = VK_NULL_HANDLE;
					if (!check(vkCreateDescriptorPool(s_dev->host.device, &dpci, s_dev->host.allocator, &pool), "vkCreateDescriptorPool") ) { return VK_NULL_HANDLE; }
					recording->descriptorPools.push_back(pool);
				}

				VkDescriptorSetAllocateInfo dsai = { VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, NULL, recording->descriptorPools[recording->descriptorPool], 1, &_layout->layout };
				VkDescriptorSet set = VK_NULL_HANDLE;
				if (VK_SUCCESS == vkAllocateDescriptorSets(s_dev->host.device, &dsai, &set) ) { return set; }
				++recording->descriptorPool; // full
			}
			message("no descriptor set");
			return VK_NULL_HANDLE;
		}

		/// Barriers and descriptors of a stage, as far as something changed.
		void prepareStage(CommandList* _list, uint32_t _stage)
		{
			const Shader*  shader = _list->state.shaders[_stage];
			const uint32_t bit    = 1u << _stage;

			if (0 == shader->numDescriptors)
			{
				_list->dirty &= ~bit;
				return;
			}
			if (0 == (_list->dirty & bit) )
			{
				if (_list->stageEpoch[_stage] != _list->epoch)
				{
					const bool storage = resolveStage(_list, _stage, NULL);
					_list->stageEpoch[_stage] = storage ? 0 : _list->epoch;
				}
				return;
			}

			std::vector<DescriptorData>& scratch = _list->scratch;
			scratch.resize(shader->numDescriptors);
			memset(scratch.data(), 0, scratch.size() * sizeof(DescriptorData) );
			const bool storage = resolveStage(_list, _stage, scratch.data() );
			_list->stageEpoch[_stage] = storage ? 0 : _list->epoch;
			_list->dirty &= ~bit;

			std::vector<DescriptorData>& last = _list->data[_stage];
			if (_list->dataLayout[_stage] == shader->setLayout && VK_NULL_HANDLE != _list->sets[_stage]
			&&  last.size() == scratch.size() && 0 == memcmp(last.data(), scratch.data(), scratch.size() * sizeof(DescriptorData) ) )
			{
				return;
			}

			last.swap(scratch);
			_list->dataLayout[_stage] = shader->setLayout;
			_list->sets[_stage]       = newSet(_list, shader->setLayout);
			_list->setsToBind        |= bit;
			if (VK_NULL_HANDLE != _list->sets[_stage])
			{
				vkUpdateDescriptorSetWithTemplate(s_dev->host.device, _list->sets[_stage], shader->update, last.data() );
				++s_dev->sets;
			}
		}

		// ---- Draws

		constexpr uint32_t s_graphics[3] = { Stage::Vertex, Stage::Geometry, Stage::Pixel };

		void needInputs(CommandList* _list, bool _indexed)
		{
			CommandList::State& state = _list->state;
			const uint32_t streams = NULL == state.layout ? 0 : state.layout->streams;

			for (uint32_t ii = 0; ii < kMaxVertexStreams && 0 != (streams >> ii); ++ii)
			{
				if (0 != (streams & (1u << ii) ) && NULL != state.streams[ii].entry)
				{
					need(_list, state.streams[ii].entry, { VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT, false });
				}
			}
			if (_indexed)
			{
				need(_list, state.index.entry, { VK_PIPELINE_STAGE_VERTEX_INPUT_BIT, VK_ACCESS_INDEX_READ_BIT, false });
			}
		}

		bool bindPipeline(CommandList* _list)
		{
			CommandList::State& state = _list->state;

			GraphicsKey key;
			memset(&key, 0, sizeof(key) );
			Shader* shaders[3];
			for (uint32_t ii = 0; ii < 3; ++ii)
			{
				shaders[ii] = state.shaders[s_graphics[ii] ];
				key.shaders[ii] = NULL == shaders[ii] ? 0 : shaders[ii]->id;
			}
			const Shader* last = NULL == shaders[1] ? shaders[0] : shaders[1];
			key.layout     = NULL == state.layout ? 0 : state.layout->id;
			key.blend      = state.blend->id;
			key.raster     = state.raster->id;
			key.depth      = state.depthState->id;
			key.sampleMask = state.sampleMask;
			key.readOnly   = _list->passReadOnly;
			key.topology   = state.topology;
			key.viewports  = uint8_t(last->info.viewportIndex ? std::max(1u, std::min(state.numViewports, s_dev->caps.maxViewports) ) : 1);
			key.formats    = _list->passFormats;
			for (uint32_t ii = 0, streams = NULL == state.layout ? 0 : state.layout->streams; ii < kMaxVertexStreams; ++ii)
			{
				key.strides[ii] = 0 == (streams & (1u << ii) ) ? 0 : NULL == state.streams[ii].entry ? 0xffff : uint16_t(state.streams[ii].stride);
			}

			const Pipeline* pipeline = getPipeline(key, shaders, state.layout, state.blend, state.raster, state.depthState);
			_list->dirty &= ~Dirty::Pipeline;

			if (pipeline == _list->pipeline)
			{
				return true;
			}
			_list->pipeline = pipeline;
			if (VK_NULL_HANDLE == pipeline->pipeline)
			{
				return false;
			}

			vkCmdBindPipeline(_list->cmd(), VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline->pipeline);
			_list->dirty |= Dirty::Vertices;

			if (_list->pipelineViewports != key.viewports)
			{
				_list->pipelineViewports = key.viewports;
				_list->dirty |= Dirty::Viewports | Dirty::Scissors;
			}
			if (_list->boundLayout != pipeline->layout)
			{
				_list->boundLayout = pipeline->layout;
				_list->setsToBind |= Dirty::GraphicsStages;
			}
			return true;
		}

		void bindVertices(CommandList* _list)
		{
			const CommandList::State& state = _list->state;
			VkBuffer     buffers[kMaxVertexStreams];
			VkDeviceSize offsets[kMaxVertexStreams];

			for (uint32_t ii = 0; ii < kMaxVertexStreams;)
			{
				// runs of streams the pipeline reads
				uint32_t num = 0;
				for (; ii + num < kMaxVertexStreams; ++num)
				{
					const uint32_t stream = ii + num;
					if (0 != (_list->pipeline->streams & (1u << stream) ) && NULL != state.streams[stream].entry)
					{
						const Storage* storage = state.streams[stream].entry->storage;
						const bool inside = state.streams[stream].offset < storage->size;
						buffers[num] = inside ? storage->buffer : zeroBuffer()->storage->buffer;
						offsets[num] = inside ? uint64_t(storage->offset) + state.streams[stream].offset : 0;
					}
					else if (0 != (_list->pipeline->streams & (1u << stream) ) || int32_t(stream) == _list->pipeline->zeroBinding)
					{
						buffers[num] = zeroBuffer()->storage->buffer;
						offsets[num] = 0;
					}
					else
					{
						break;
					}
				}
				if (0 != num) { vkCmdBindVertexBuffers(_list->cmd(), ii, num, buffers, offsets); }
				ii += num + 1;
			}
		}

		void setVkViewports(CommandList* _list)
		{
			const CommandList::State& state = _list->state;
			VkViewport viewports[kMaxViewports];

			for (uint32_t ii = 0; ii < _list->pipelineViewports; ++ii)
			{
				const Viewport vp = ii < state.numViewports ? state.viewports[ii] : Viewport{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
				const auto unit = [](float _value) { return std::max(0.0f, std::min(1.0f, _value) ); };
				const bool empty = !(0.0f < vp.width) || !(0.0f < vp.height); // the scissor is empty then
				// Upside down: Direct3D's clip space has y up.
				viewports[ii] = { vp.x, empty ? 1.0f : vp.y + vp.height, empty ? 1.0f : vp.width, empty ? -1.0f : -vp.height, unit(vp.minDepth), unit(vp.maxDepth) };
			}
			vkCmdSetViewport(_list->cmd(), 0, _list->pipelineViewports, viewports);
		}

		void setVkScissors(CommandList* _list)
		{
			const CommandList::State& state = _list->state;
			VkRect2D rects[kMaxViewports];

			for (uint32_t ii = 0; ii < _list->pipelineViewports; ++ii)
			{
				const bool empty = ii >= state.numViewports || !(0.0f < state.viewports[ii].width) || !(0.0f < state.viewports[ii].height);
				ScissorRect rect = { 0, 0, int32_t(_list->passExtent.width), int32_t(_list->passExtent.height) };

				if (state.raster->desc.scissor)
				{
					const ScissorRect& set = ii < state.numScissors ? state.scissors[ii] : ScissorRect{ 0, 0, 0, 0 };
					rect.left   = std::max(rect.left,   set.left);
					rect.top    = std::max(rect.top,    set.top);
					rect.right  = std::min(rect.right,  set.right);
					rect.bottom = std::min(rect.bottom, set.bottom);
				}
				rects[ii] = empty || rect.right <= rect.left || rect.bottom <= rect.top ? VkRect2D{ { 0, 0 }, { 0, 0 } }
					: VkRect2D{ { rect.left, rect.top }, { uint32_t(rect.right - rect.left), uint32_t(rect.bottom - rect.top) } };
			}
			vkCmdSetScissor(_list->cmd(), 0, _list->pipelineViewports, rects);
		}

		void bindSets(CommandList* _list, VkPipelineBindPoint _point, VkPipelineLayout _layout, uint32_t _stages)
		{
			for (uint32_t stage = 0; stage < Stage::Count; ++stage)
			{
				const Shader* shader = _list->state.shaders[stage];
				if (0 != (_list->setsToBind & _stages & (1u << stage) ) && NULL != shader && 0 != shader->numDescriptors && VK_NULL_HANDLE != _list->sets[stage])
				{
					vkCmdBindDescriptorSets(_list->cmd(), _point, _layout, setIndex(Stage::Enum(stage) ), 1, &_list->sets[stage], 0, NULL);
				}
			}
			_list->setsToBind &= ~_stages;
		}

		/// Everything a draw needs, up to the draw call itself. False: leave it out.
		bool prepareDraw(CommandList* _list, bool _indexed, BufferEntry* _args = NULL, BufferEntry* _count = NULL)
		{
			if (!recordingNow(_list) )
			{
				return false;
			}

			CommandList::State& state = _list->state;

			if (NULL == state.shaders[Stage::Vertex] || (_indexed && NULL == state.index.entry) )
			{
				return false;
			}

			// 1. What has to be waited for. Twice when the first look ended the render pass to clear something.
			for (uint32_t stage : s_graphics)
			{
				if (NULL != state.shaders[stage]) { prepareStage(_list, stage); }
			}
			if (_list->inputEpoch != _list->epoch || 0 != (_list->dirty & (Dirty::Vertices | Dirty::Indices | Dirty::Pipeline) ) )
			{
				needInputs(_list, _indexed);
				_list->inputEpoch = _indexed ? _list->epoch : 0;
			}
			const Need indirect = { VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT, false };
			if (NULL != _args)  { need(_list, _args,  indirect); }
			if (NULL != _count) { need(_list, _count, indirect); }

			if (!_list->batch.empty() )
			{
				endPass(_list);
			}
			if (!_list->inPass)
			{
				prepareTargets(_list);
				flushBarriers(_list);
				beginPass(_list);
			}

			// 2. What the command buffer does not have yet.
			if (0 != (_list->dirty & Dirty::Pipeline) && !bindPipeline(_list) )
			{
				return false;
			}
			if (VK_NULL_HANDLE == _list->pipeline->pipeline)
			{
				return false;
			}
			if (0 != (_list->setsToBind & Dirty::GraphicsStages) )
			{
				bindSets(_list, VK_PIPELINE_BIND_POINT_GRAPHICS, _list->boundLayout, Dirty::GraphicsStages);
			}

			const VkCommandBuffer cmd = _list->cmd();
			if (0 != (_list->dirty & Dirty::Vertices) )   { bindVertices(_list); }
			if (0 != (_list->dirty & Dirty::Viewports) )  { setVkViewports(_list); }
			if (0 != (_list->dirty & (Dirty::Scissors | Dirty::Viewports) ) ) { setVkScissors(_list); }
			if (0 != (_list->dirty & Dirty::Factor) )     { vkCmdSetBlendConstants(cmd, state.factor); }
			if (0 != (_list->dirty & Dirty::StencilRef) ) { vkCmdSetStencilReference(cmd, VK_STENCIL_FACE_FRONT_AND_BACK, state.stencilRef); }
			_list->dirty &= ~(Dirty::Vertices | Dirty::Viewports | Dirty::Scissors | Dirty::Factor | Dirty::StencilRef);

			if (_indexed && 0 != (_list->dirty & Dirty::Indices) )
			{
				const Storage* storage = state.index.entry->storage;
				vkCmdBindIndexBuffer(cmd, storage->buffer, uint64_t(storage->offset) + state.index.offset, state.index.index32 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
				_list->dirty &= ~Dirty::Indices;
			}
			++s_dev->draws;
			return true;
		}
	}

	void draw(CommandList* _list, uint32_t _numVertices, uint32_t _firstVertex, uint32_t _numInstances, uint32_t _firstInstance)
	{
		if (prepareDraw(_list, false) ) { vkCmdDraw(_list->cmd(), _numVertices, _numInstances, _firstVertex, _firstInstance); }
	}

	void drawIndexed(CommandList* _list, uint32_t _numIndices, uint32_t _firstIndex, int32_t _baseVertex, uint32_t _numInstances, uint32_t _firstInstance)
	{
		if (prepareDraw(_list, true) ) { vkCmdDrawIndexed(_list->cmd(), _numIndices, _numInstances, _firstIndex, _baseVertex, _firstInstance); }
	}

	namespace
	{
		void indirectDraws(CommandList* _list, bool _indexed, Buffer* _args, uint32_t _offset, uint32_t _num, uint32_t _stride)
		{
			if (!recordingNow(_list) || NULL == _args || 0 == _num) { return; }
			BufferEntry* args = entryOf(_list, _args);
			if (!prepareDraw(_list, _indexed, args) ) { return; }

			const bool multi = 1 < _num && s_dev->host.features.multiDrawIndirect;
			for (uint32_t ii = 0; ii < (multi ? 1 : _num); ++ii)
			{
				const VkDeviceSize offset = uint64_t(args->storage->offset) + _offset + uint64_t(ii) * _stride;
				(_indexed ? vkCmdDrawIndexedIndirect : vkCmdDrawIndirect)(_list->cmd(), args->storage->buffer, offset, multi ? _num : 1, _stride);
			}
		}
	}

	void drawIndirect(CommandList* _list, Buffer* _args, uint32_t _offset, uint32_t _num, uint32_t _stride)        { indirectDraws(_list, false, _args, _offset, _num, _stride); }
	void drawIndexedIndirect(CommandList* _list, Buffer* _args, uint32_t _offset, uint32_t _num, uint32_t _stride) { indirectDraws(_list, true,  _args, _offset, _num, _stride); }

	void drawIndirectCount(CommandList* _list, bool _indexed, Buffer* _args, uint32_t _offset, Buffer* _count, uint32_t _countOffset, uint32_t _max, uint32_t _stride)
	{
		if (!recordingNow(_list) || NULL == _args || NULL == _count || !has(Feature::IndirectCount) ) { return; }
		BufferEntry* args  = entryOf(_list, _args);
		BufferEntry* count = entryOf(_list, _count);
		if (!prepareDraw(_list, _indexed, args, count) ) { return; }
		(_indexed ? vkCmdDrawIndexedIndirectCountKHR : vkCmdDrawIndirectCountKHR)(_list->cmd()
			, args->storage->buffer,  uint64_t(args->storage->offset)  + _offset
			, count->storage->buffer, uint64_t(count->storage->offset) + _countOffset, _max, _stride);
	}

	static bool prepareDispatch(CommandList* _list, BufferEntry* _args)
	{
		if (!recordingNow(_list) || NULL == _list->state.shaders[Stage::Compute]) { return false; }

		Shader* shader = _list->state.shaders[Stage::Compute];
		const VkPipeline pipeline = getComputePipeline(shader);
		if (VK_NULL_HANDLE == pipeline) { return false; }

		prepareStage(_list, Stage::Compute);
		if (NULL != _args) { need(_list, _args, { VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT, VK_ACCESS_INDIRECT_COMMAND_READ_BIT, false }); }
		endPass(_list);
		flushBarriers(_list);

		if (pipeline != _list->computePipeline)
		{
			vkCmdBindPipeline(_list->cmd(), VK_PIPELINE_BIND_POINT_COMPUTE, pipeline);
			_list->computePipeline = pipeline;
		}
		if (shader->pipelineLayout != _list->computeLayout)
		{
			_list->computeLayout = shader->pipelineLayout;
			_list->setsToBind   |= 1u << Stage::Compute;
		}
		bindSets(_list, VK_PIPELINE_BIND_POINT_COMPUTE, shader->pipelineLayout, 1u << Stage::Compute);
		++s_dev->dispatches;
		return true;
	}

	void dispatch(CommandList* _list, uint32_t _x, uint32_t _y, uint32_t _z)
	{
		if (0 != _x && 0 != _y && 0 != _z && prepareDispatch(_list, NULL) ) { vkCmdDispatch(_list->cmd(), _x, _y, _z); }
	}

	void dispatchIndirect(CommandList* _list, Buffer* _args, uint32_t _offset)
	{
		if (!recordingNow(_list) || NULL == _args) { return; }
		BufferEntry* args = entryOf(_list, _args);
		if (prepareDispatch(_list, args) ) { vkCmdDispatchIndirect(_list->cmd(), args->storage->buffer, uint64_t(args->storage->offset) + _offset); }
	}

	void beginStorageOverlap(CommandList* _list)
	{
		if (recordingNow(_list) ) { _list->overlap = ++_list->overlaps; }
	}

	void endStorageOverlap(CommandList* _list)
	{
		if (recordingNow(_list) ) { _list->overlap = 0; }
	}

	// ---- Memory for one recording

	Transient allocTransient(CommandList* _list, uint32_t _size, uint32_t _align)
	{
		return recordingNow(_list) ? allocUpload(_list->recording.ptr, _size, std::max(16u, _align) ) : Transient{ NULL, NULL, 0 };
	}

	void* mapDiscard(CommandList* _list, Buffer* _buffer)
	{
		if (!recordingNow(_list) || NULL == _buffer || Memory::Upload != _buffer->desc.memory) { return NULL; }

		BufferEntry* entry = entryOf(_list, _buffer);
		const Ref<Storage> storage = createStorage(_buffer->desc.size, _buffer->desc.use, Memory::Upload, true);
		if (!storage) { return NULL; }

		Recording* recording = _list->recording.ptr;
		storage->addRef();
		recording->keepNew(storage.ptr);
		entry->storage = storage.ptr;
		entry->state   = AccessState();
		if (0 > entry->discard)
		{
			entry->discard = int32_t(recording->discards.size() );
			recording->discards.push_back({ _buffer, storage });
		}
		else
		{
			recording->discards[size_t(entry->discard)].second = storage;
		}

		_list->dirty |= entry->stages | (entry->vertex ? Dirty::Vertices : 0) | (entry->index ? Dirty::Indices : 0);
		return storage->map;
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
