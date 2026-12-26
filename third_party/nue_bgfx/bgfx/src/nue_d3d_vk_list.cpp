/*
 * nue::d3d on Vulkan: command lists: recording, submitting, and what is bound. See nue_d3d_vk_list.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk_list.h"

#include <algorithm>

namespace bgfx { namespace nue { namespace d3d
{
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
			for (Bound& resolve : state.resolves)
			{
				bound(resolve);
				if (NULL != resolve.texture) { ++resolve.texture->targets; }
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
			else                               { size  = std::min(_size, _buffer->desc.size - _offset); } // a uniform block may see less of it: resolveStage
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

	void setReadWhileWritten(CommandList* _list, bool _allowed)
	{
		if (_list->readWhileWritten != _allowed)
		{
			_list->readWhileWritten = _allowed;
			_list->dirty |= 1u << Stage::Compute;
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

	namespace
	{
		/// The view that a target may be resolved into with its pass, or NULL.
		View* resolveView(const View* _color, View* _resolve)
		{
			if (NULL == _color || NULL == _resolve) { return NULL; }

			const Texture* from = _color->texture.ptr;
			const Texture* to   = _resolve->texture.ptr;
			const uint32_t fromMip = _color->desc.mip, toMip = _resolve->desc.mip;

			if (ViewKind::Color != _resolve->desc.kind || 1 == from->desc.samples || 1 != to->desc.samples || _color->format != _resolve->format || _color->desc.layers != _resolve->desc.layers
			||  from->mipWidth(fromMip) != to->mipWidth(toMip) || from->mipHeight(fromMip) != to->mipHeight(toMip) )
			{
				message("setTargets: the resolve view does not fit its target");
				return NULL;
			}
			return _resolve;
		}

		/// As if the caller had cleared or discarded right after setTargets.
		void loadActions(CommandList* _list, uint32_t _num, View* const* _colors, View* _depth, const TargetActions& _actions)
		{
			for (uint32_t ii = 0; ii < _num; ++ii)
			{
				if      (LoadAction::Clear   == _actions.color[ii].load) { clearColor(_list, _colors[ii], _actions.color[ii].clear); }
				else if (LoadAction::Discard == _actions.color[ii].load) { discard(_list, _colors[ii]); }
			}
			if (NULL == _depth || ViewKind::Depth != _depth->desc.kind) { return; }

			const auto flags = [&](LoadAction::Enum _load)
			{
				return (_load == _actions.depthLoad ? ClearFlag::Depth : 0) | (_load == _actions.stencilLoad && 0 != (_depth->texture->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) ? ClearFlag::Stencil : 0);
			};
			if (0 != flags(LoadAction::Clear) )   { clearDepth(_list, _depth, flags(LoadAction::Clear), _actions.clearDepth, _actions.clearStencil); }
			if (0 != flags(LoadAction::Discard) ) { addClear(_list, _depth, flags(LoadAction::Discard), true, VkClearValue{}); }
		}
	}

	void setTargets(CommandList* _list, uint32_t _num, View* const* _colors, View* _depth, const TargetActions* _actions)
	{
		if (!recordingNow(_list) ) { return; }

		CommandList::State& state = _list->state;
		const uint32_t num = std::min(_num, s_dev->caps.maxColorTargets);
		bool changed = state.numColors != num || state.depth.view != _depth;

		uint8_t dropColors = 0, dropDepth = 0;
		View* resolves[kMaxColorTargets] = {};
		for (uint32_t ii = 0; ii < num; ++ii)
		{
			const View* color = NULL == _colors ? NULL : _colors[ii];
			if (NULL != _actions && NULL != color)
			{
				dropColors  |= StoreAction::Discard == _actions->color[ii].store ? uint8_t(1 << ii) : 0;
				resolves[ii] = resolveView(color, _actions->color[ii].resolve);
			}
			changed |= state.colors[ii].view != color || state.resolves[ii].view != resolves[ii];
		}
		if (NULL != _actions && NULL != _depth && ViewKind::Depth == _depth->desc.kind)
		{
			dropDepth = uint8_t( ( (StoreAction::Discard == _actions->depthStore ? 1 : 0) | (StoreAction::Discard == _actions->stencilStore ? 2 : 0) ) & ~readOnlyMask(_depth) );
		}
		changed |= dropColors != state.dropColors || dropDepth != state.dropDepth;

		if (!changed)
		{
			if (NULL != _actions) { loadActions(_list, NULL == _colors ? 0 : num, _colors, _depth, *_actions); }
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
			bind(state.resolves[ii], NULL != state.colors[ii].view ? resolves[ii] : NULL);
		}
		bind(state.depth, NULL != _depth && ViewKind::Depth == _depth->desc.kind ? _depth : NULL);
		state.numColors  = num;
		state.dropColors = dropColors;
		state.dropDepth  = dropDepth;
		state.lostColors = state.lostDepth = 0;
		_list->dirty    |= Dirty::GraphicsStages; // which textures may be read depends on it
		if (NULL != _actions) { loadActions(_list, NULL == _colors ? 0 : num, _colors, _depth, *_actions); }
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
