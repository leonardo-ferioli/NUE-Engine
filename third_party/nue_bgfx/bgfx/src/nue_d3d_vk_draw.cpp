/*
 * nue::d3d on Vulkan: descriptors, draws and dispatches. See nue_d3d_vk_list.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk_list.h"

#include <algorithm>

namespace bgfx { namespace nue { namespace d3d
{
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

		/// Is this view of the texture that is also the depth target? It may be when that one is read-only.
		bool isDepthTarget(const CommandList* _list, const Bound& _bound)
		{
			const Bound& depth = _list->state.depth;
			return 0 != _bound.texture->targets && depth.texture == _bound.texture && overlaps(depth.view, _bound.view);
		}

		/// Then, when only one of depth and stencil is read-only, the barriers of the target (prepareTargets) are also for the shaders: asking here would end the pass
		/// at every draw, because of the other one.
		bool isPartOfTarget(const CommandList* _list, const Bound& _bound)
		{
			const ViewDesc& target = _list->state.depth.view->desc;
			const ViewDesc& desc   = _bound.view->desc;
			return 3 != readOnlyMask(_list->state.depth.view) && 1 == desc.mips && desc.layer >= target.layer && desc.layer + desc.layers <= target.layer + target.layers;
		}

		/// The layout a texture is read in.
		VkImageLayout sampledLayout(const TextureEntry* _entry)
		{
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
					if (NULL != state.resolves[ii].view && overlaps(state.resolves[ii].view, _bound.view) ) { return true; }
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
					case BindingType::ConstantStorage:
						{
							const bool     uniform = BindingType::ConstantBuffer == binding.type;
							const uint32_t limit   = uniform ? s_dev->caps.maxConstantBufferSize : s_dev->caps.maxStorageBufferSize;
							const CommandList::State::Constant& constant = state.constants[_stage][slot];
							if (NULL != constant.entry)
							{
								need(_list, constant.entry, uniform ? fetch : read);
								out.buffer = range(constant.entry, constant.offset, constant.size, limit);
							}
							else if (NULL != _out)
							{
								out.buffer = zeroRange(limit);
							}
						}
						break;

					case BindingType::Texture:
						{
							const Bound& bound = state.textures[_stage][slot];
							VkImageView image = VK_NULL_HANDLE;
							// With setReadWhileWritten a texture that is bound as storage too stays in one layout, all of it: several views may read parts that overlap, written or not.
							const bool general = compute && _list->readWhileWritten && NULL != bound.texture && 0 != bound.texture->storage[1];

							if (NULL != bound.texture && bound.view->numeric == binding.numeric && (general || !written(_list, bound, compute, true) ) )
							{
								image = bound.view->imageView(binding.dim);
							}
							if (VK_NULL_HANDLE != image)
							{
								const bool volume = Dim::Tex3D == bound.texture->texture->desc.dim;
								const bool target = !compute && isDepthTarget(_list, bound);
								// Storage views come after textures in the shader's table (see setReadWhileWritten), so the state that stays is that of the write.
								const VkImageLayout layout = general ? VK_IMAGE_LAYOUT_GENERAL : target ? depthLayout(readOnlyMask(state.depth.view) ) : sampledLayout(bound.texture);
								if (!target || !isPartOfTarget(_list, bound) ) need(_list, bound.texture, bound.view->desc.mip, bound.view->desc.mips, volume ? 0 : bound.view->desc.layer, volume ? 1 : bound.view->desc.layers, layout, read);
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
						{ VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 4096 },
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

		/// The set with these contents: one this recording has already, or a new one.
		VkDescriptorSet findSet(CommandList* _list, const Shader* _shader, const std::vector<DescriptorData>& _data)
		{
			SetCache& cache = _list->setCache;
			if (cache.entries.empty() ) { cache.entries.resize(SetCache::kEntries); }

			const size_t bytes = _data.size() * sizeof(DescriptorData);
			uint64_t hash = uint64_t(uintptr_t(_shader->setLayout) );
			for (const DescriptorData& data : _data)
			{
				for (uint64_t word : data.words) { hash = (hash ^ word) * UINT64_C(0x9e3779b97f4a7c15); hash ^= hash >> 32; }
			}

			SetCache::Entry& entry = cache.entries[hash % SetCache::kEntries];
			if (entry.recording == _list->recording->id && entry.hash == hash && entry.layout == _shader->setLayout
			&&  0 == memcmp(&cache.contents[entry.first], _data.data(), bytes) )
			{
				return entry.set;
			}

			const VkDescriptorSet set = newSet(_list, _shader->setLayout);
			if (VK_NULL_HANDLE != set)
			{
				vkUpdateDescriptorSetWithTemplate(s_dev->host.device, set, _shader->update, _data.data() );
				++s_dev->sets;
				entry = { _list->recording->id, hash, _shader->setLayout, set, uint32_t(cache.contents.size() ) };
				cache.contents.insert(cache.contents.end(), _data.begin(), _data.end() );
			}
			return set;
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

			for (uint32_t ii = 0; ii < shader->numDynamic; ++ii)
			{
				VkDeviceSize& offset = scratch[shader->dynamic[ii] ].buffer.offset;
				if (_list->offsets[_stage][ii] != uint32_t(offset) )
				{
					_list->offsets[_stage][ii] = uint32_t(offset);
					_list->setsToBind |= bit;
				}
				offset = 0;
			}

			std::vector<DescriptorData>& last = _list->data[_stage];
			if (_list->dataLayout[_stage] == shader->setLayout && VK_NULL_HANDLE != _list->sets[_stage]
			&&  last.size() == scratch.size() && 0 == memcmp(last.data(), scratch.data(), scratch.size() * sizeof(DescriptorData) ) )
			{
				return;
			}

			last.swap(scratch);
			_list->dataLayout[_stage] = shader->setLayout;
			_list->sets[_stage]       = findSet(_list, shader, last);
			_list->setsToBind        |= bit;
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
					vkCmdBindDescriptorSets(_list->cmd(), _point, _layout, setIndex(Stage::Enum(stage) ), 1, &_list->sets[stage], shader->numDynamic, _list->offsets[stage]);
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

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
