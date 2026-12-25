/*
 * nue::d3d on Vulkan: clears, copies, resolves and mips. See nue_d3d_vk_list.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk_list.h"

#include <algorithm>

namespace bgfx { namespace nue { namespace d3d
{
	namespace
	{
		/// The barriers asked for so far, outside of a render pass.
		void startCopy(CommandList* _list)
		{
			endPass(_list);
			flushBarriers(_list);
		}

		uint64_t at(const BufferEntry* _entry, uint32_t _offset) { return uint64_t(_entry->storage->offset) + _offset; }

		VkImageAspectFlags copyAspect(const Texture* _texture, uint32_t _aspect)
		{
			if (0 != (_texture->aspect & VK_IMAGE_ASPECT_COLOR_BIT) ) { return VK_IMAGE_ASPECT_COLOR_BIT; }
			return 0 != (_aspect & ClearFlag::Stencil) ? VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
		}

		bool validBox(const Texture* _texture, uint32_t _subresource, const Box* _box)
		{
			if (_subresource >= _texture->numSubresources() )
			{
				message("copy: the texture has no subresource %u", _subresource);
				return false;
			}
			if (NULL == _box)
			{
				return true;
			}
			const uint32_t mip = _subresource % _texture->desc.mips;
			return _box->left < _box->right && _box->top < _box->bottom && _box->front < _box->back
				&& _box->left < _texture->mipWidth(mip) && _box->top < _texture->mipHeight(mip) && _box->back <= _texture->mipDepth(mip);
		}

		/// Does the copy, or the draws after it, meet a target of the open render pass?
		void addClear(CommandList* _list, View* _view, uint32_t _flags, bool _discard, const VkClearValue& _value)
		{
			_list->recording->keep(_view);
			TextureEntry* entry = entryOf(_list, _view->texture.ptr);
			const bool depth = ViewKind::Depth == _view->desc.kind;

			if (_list->inPass && 0 != entry->targets)
			{
				const CommandList::State& state = _list->state;
				const uint32_t mip = _view->desc.mip;
				const bool whole = _list->passExtent.width == _view->texture->mipWidth(mip) && _list->passExtent.height == _view->texture->mipHeight(mip) && _list->passLayers == _view->desc.layers;

				for (uint32_t ii = 0; ii <= state.numColors && whole && !_discard; ++ii)
				{
					const Bound& bound = ii == state.numColors ? state.depth : state.colors[ii];

					if (bound.view == _view && !_view->desc.readOnlyDepth && !_view->desc.readOnlyStencil)
					{
						const VkImageAspectFlags aspect = !depth ? VK_IMAGE_ASPECT_COLOR_BIT
							: (0 != (_flags & ClearFlag::Depth) ? VK_IMAGE_ASPECT_DEPTH_BIT : 0) | (0 != (_flags & ClearFlag::Stencil) ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);
						const VkClearAttachment clear = { aspect, ii, _value };
						const VkClearRect rect = { { { 0, 0 }, _list->passExtent }, 0, _list->passLayers };
						vkCmdClearAttachments(_list->cmd(), 1, &clear, 1, &rect);
						return;
					}
				}
				endPass(_list);
			}

			_list->clears.push_back({ _view, entry, _flags, _discard, _value });
			++entry->clears;
			++_list->epoch; // whoever reads it has to look again
		}
	}

	// ---- Clears

	void clearColor(CommandList* _list, View* _color, const float _rgba[4])
	{
		if (!recordingNow(_list) || NULL == _color || ViewKind::Color != _color->desc.kind) { return; }

		VkClearValue value = {};
		for (uint32_t ii = 0; ii < 4; ++ii)
		{
			switch (_color->numeric)
			{
			case Numeric::Uint: value.color.uint32[ii] = 0.0f < _rgba[ii] ? uint32_t(std::min(_rgba[ii], 4294967040.0f) ) : 0; break;
			case Numeric::Sint: value.color.int32[ii]  = int32_t(std::max(-2147483648.0f, std::min(_rgba[ii], 2147483520.0f) ) ); break;
			default:            value.color.float32[ii] = _rgba[ii]; break;
			}
		}
		addClear(_list, _color, 0, false, value);
	}

	void clearDepth(CommandList* _list, View* _depth, uint32_t _flags, float _depthValue, uint8_t _stencilValue)
	{
		if (!recordingNow(_list) || NULL == _depth || ViewKind::Depth != _depth->desc.kind) { return; }

		const uint32_t flags = _flags & (ClearFlag::Depth | (0 != (_depth->texture->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) ? ClearFlag::Stencil : 0) );
		if (0 != flags)
		{
			VkClearValue value = {};
			value.depthStencil = { std::max(0.0f, std::min(1.0f, _depthValue) ), _stencilValue };
			addClear(_list, _depth, flags, false, value);
		}
	}

	void discard(CommandList* _list, View* _target)
	{
		if (recordingNow(_list) && NULL != _target && (ViewKind::Color == _target->desc.kind || ViewKind::Depth == _target->desc.kind) )
		{
			addClear(_list, _target, ClearFlag::Depth | ClearFlag::Stencil, true, VkClearValue{});
		}
	}

	namespace
	{
		void clearBufferView(CommandList* _list, View* _view, const uint32_t _values[4], bool _raw)
		{
			uint8_t  texel[16] = {};
			uint32_t bytes = 4;
			if (Format::Unknown == _view->desc.format) { memcpy(texel, _values, 4); }
			else                                       { bytes = packTexel(_view->desc.format, _values, _raw, texel); }
			if (0 == bytes) { return; }

			// As 32 bits, when it repeats there.
			uint8_t word[4];
			bool fill = 4 >= bytes || (0 == memcmp(texel, texel + 4, bytes - 4) && 0 == bytes % 4);
			for (uint32_t ii = 0; ii < 4; ++ii) { word[ii] = texel[ii % bytes]; }

			BufferEntry* entry = entryOf(_list, _view->buffer.ptr);
			const uint64_t offset = at(entry, _view->desc.offset);
			uint32_t size = _view->desc.size / bytes * bytes;
			if (Format::Unknown == _view->desc.format) { size &= ~3u; }
			fill &= 0 == (offset & 3) && 0 == (size & 3);
			if (0 == size) { return; }

			if (fill)
			{
				uint32_t value;
				memcpy(&value, word, 4);
				need(_list, entry, kCopyTo);
				startCopy(_list);
				vkCmdFillBuffer(_list->cmd(), entry->storage->buffer, offset, size, value);
				return;
			}

			const uint32_t chunk = std::min(size, (64u << 10) / bytes * bytes);
			const Transient memory = allocUpload(_list->recording.ptr, chunk, 16);
			if (NULL == memory.data) { return; }
			for (uint32_t ii = 0; ii < chunk; ii += bytes) { memcpy( (uint8_t*)memory.data + ii, texel, bytes); }

			std::vector<VkBufferCopy> copies;
			for (uint32_t done = 0; done < size; done += chunk) { copies.push_back({ memory.offset, offset + done, std::min(chunk, size - done) }); }
			need(_list, entry, kCopyTo);
			startCopy(_list);
			vkCmdCopyBuffer(_list->cmd(), memory.buffer->storage->buffer, entry->storage->buffer, uint32_t(copies.size() ), copies.data() );
		}

		void clearTextureView(CommandList* _list, View* _view, const uint32_t _values[4], bool _raw)
		{
			Texture* texture = _view->texture.ptr;
			TextureEntry* entry = entryOf(_list, texture);
			const ViewDesc& desc = _view->desc;
			const bool volume = Dim::Tex3D == texture->desc.dim;
			const uint32_t layer  = volume ? 0 : desc.layer;
			const uint32_t layers = volume ? 1 : desc.layers;
			const bool slices = volume && (0 != desc.layer || desc.layers != texture->mipDepth(desc.mip) );

			if (desc.format == texture->desc.format && !slices)
			{
				need(_list, entry, desc.mip, 1, layer, layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kCopyTo);
				startCopy(_list);
				const VkClearColorValue value = clearValue(desc.format, _values, _raw);
				const VkImageSubresourceRange range = { VK_IMAGE_ASPECT_COLOR_BIT, desc.mip, 1, layer, layers };
				vkCmdClearColorImage(_list->cmd(), texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &value, 1, &range);
				return;
			}

			// The view has another format than the image, or shows a few slices: write the bits.
			uint8_t texel[16];
			const uint32_t bytes = packTexel(desc.format, _values, _raw, texel);
			const uint32_t width = texture->mipWidth(desc.mip), height = texture->mipHeight(desc.mip);
			const uint64_t size  = uint64_t(width) * height * bytes;
			const Transient memory = 0 == bytes || UINT32_MAX < size ? Transient{ NULL, NULL, 0 } : allocUpload(_list->recording.ptr, uint32_t(size), 12 == bytes ? 48 : 16);
			if (NULL == memory.data) { return; }
			for (uint64_t ii = 0; ii < size; ii += bytes) { memcpy( (uint8_t*)memory.data + ii, texel, bytes); }

			std::vector<VkBufferImageCopy> copies;
			for (uint32_t ii = 0; ii < desc.layers; ++ii)
			{
				VkBufferImageCopy copy = {};
				copy.bufferOffset     = memory.offset;
				copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, desc.mip, volume ? 0 : desc.layer + ii, 1 };
				copy.imageOffset.z    = volume ? int32_t(desc.layer + ii) : 0;
				copy.imageExtent      = { width, height, 1 };
				copies.push_back(copy);
			}
			need(_list, entry, desc.mip, 1, layer, layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kCopyTo);
			startCopy(_list);
			vkCmdCopyBufferToImage(_list->cmd(), memory.buffer->storage->buffer, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size() ), copies.data() );
		}

		void clearStorage(CommandList* _list, View* _view, const uint32_t _values[4], bool _raw)
		{
			if (!recordingNow(_list) || NULL == _view || ViewKind::Storage != _view->desc.kind) { return; }
			_list->recording->keep(_view);
			if (_view->buffer) { clearBufferView(_list, _view, _values, _raw); }
			else               { clearTextureView(_list, _view, _values, _raw); }
		}
	}

	void clearStorageUint(CommandList* _list, View* _view, const uint32_t _values[4]) { clearStorage(_list, _view, _values, true); }

	void clearStorageFloat(CommandList* _list, View* _view, const float _values[4])
	{
		uint32_t bits[4];
		memcpy(bits, _values, sizeof(bits) );
		clearStorage(_list, _view, bits, false);
	}

	// ---- Buffers

	void copyBuffer(CommandList* _list, Buffer* _dst, uint32_t _dstOffset, Buffer* _src, uint32_t _srcOffset, uint32_t _size)
	{
		if (!recordingNow(_list) || NULL == _dst || NULL == _src || 0 == _size) { return; }
		if (uint64_t(_dstOffset) + _size > _dst->desc.size || uint64_t(_srcOffset) + _size > _src->desc.size)
		{
			message("copyBuffer: %u bytes do not fit", _size);
			return;
		}

		BufferEntry* src = entryOf(_list, _src);
		BufferEntry* dst = entryOf(_list, _dst);
		need(_list, src, kCopyFrom);
		need(_list, dst, kCopyTo);
		startCopy(_list);
		const VkBufferCopy copy = { at(src, _srcOffset), at(dst, _dstOffset), _size };
		vkCmdCopyBuffer(_list->cmd(), src->storage->buffer, dst->storage->buffer, 1, &copy);
	}

	void updateBuffer(CommandList* _list, Buffer* _dst, uint32_t _offset, uint32_t _size, const void* _data)
	{
		if (!recordingNow(_list) || NULL == _dst || 0 == _size || NULL == _data) { return; }
		if (uint64_t(_offset) + _size > _dst->desc.size)
		{
			message("updateBuffer: %u bytes do not fit", _size);
			return;
		}

		const Transient memory = allocUpload(_list->recording.ptr, _size, 16);
		if (NULL == memory.data) { return; }
		memcpy(memory.data, _data, _size);

		BufferEntry* dst = entryOf(_list, _dst);
		const VkBufferCopy copy = { memory.offset, at(dst, _offset), _size };
		VkCommandBuffer cmd = _list->cmd();

		if (!dst->touched() )
		{
			// Nothing in this list used it yet: it goes before the list, and no render pass has to end for it.
			cmd = _list->recording->pre;
			if (dst->preWritten) { memoryBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT); }
			dst->preWritten = true;
		}
		else
		{
			need(_list, dst, kCopyTo);
			startCopy(_list);
		}
		vkCmdCopyBuffer(cmd, memory.buffer->storage->buffer, dst->storage->buffer, 1, &copy);
	}

	void copyCounter(CommandList* _list, Buffer* _dst, uint32_t _offset, View* _storage)
	{
		if (recordingNow(_list) && NULL != _storage && _storage->counter)
		{
			_list->recording->keep(_storage);
			copyBuffer(_list, _dst, _offset, _storage->counter.ptr, 0, 4);
		}
	}

	// ---- Textures

	void copyBufferToTexture(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, const Box* _box, Buffer* _src, uint32_t _offset, uint32_t _rowPitch, uint32_t _slicePitch, uint32_t _aspect)
	{
		if (!recordingNow(_list) || NULL == _dst || NULL == _src || !validBox(_dst, _dstSubresource, _box) ) { return; }

		BufferEntry*  src = entryOf(_list, _src);
		TextureEntry* dst = entryOf(_list, _dst);
		need(_list, src, kCopyFrom);
		needSubresource(_list, dst, _dstSubresource, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kCopyTo);
		startCopy(_list);
		const VkBufferImageCopy copy = bufferImageCopy(_dst, _dstSubresource, _box, at(src, _offset), _rowPitch, _slicePitch, copyAspect(_dst, _aspect) );
		vkCmdCopyBufferToImage(_list->cmd(), src->storage->buffer, _dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
	}

	void copyTextureToBuffer(CommandList* _list, Buffer* _dst, uint32_t _offset, uint32_t _rowPitch, uint32_t _slicePitch, Texture* _src, uint32_t _srcSubresource, const Box* _box, uint32_t _aspect)
	{
		if (!recordingNow(_list) || NULL == _dst || NULL == _src || !validBox(_src, _srcSubresource, _box) ) { return; }

		TextureEntry* src = entryOf(_list, _src);
		BufferEntry*  dst = entryOf(_list, _dst);
		needSubresource(_list, src, _srcSubresource, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kCopyFrom);
		need(_list, dst, kCopyTo);
		startCopy(_list);
		const VkBufferImageCopy copy = bufferImageCopy(_src, _srcSubresource, _box, at(dst, _offset), _rowPitch, _slicePitch, copyAspect(_src, _aspect) );
		vkCmdCopyImageToBuffer(_list->cmd(), _src->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, dst->storage->buffer, 1, &copy);
	}

	void updateTexture(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, const Box* _box, const void* _data, uint32_t _rowPitch, uint32_t _slicePitch)
	{
		if (!recordingNow(_list) || NULL == _dst || NULL == _data || !validBox(_dst, _dstSubresource, _box) ) { return; }

		const CopySize size  = copySize(_dst, _dstSubresource, _box, 0);
		const uint64_t bytes = uint64_t(size.rowBytes) * size.rows * size.slices;
		const Transient memory = UINT32_MAX < bytes ? Transient{ NULL, NULL, 0 } : allocUpload(_list->recording.ptr, uint32_t(bytes), 12 == formatDesc(_dst->desc.format).blockBytes ? 48 : 16);
		if (NULL == memory.data) { return; }

		for (uint32_t slice = 0; slice < size.slices; ++slice)
		{
			for (uint32_t row = 0; row < size.rows; ++row)
			{
				memcpy( (uint8_t*)memory.data + (uint64_t(slice) * size.rows + row) * size.rowBytes, (const uint8_t*)_data + uint64_t(slice) * _slicePitch + uint64_t(row) * _rowPitch, size.rowBytes);
			}
		}

		TextureEntry* dst = entryOf(_list, _dst);
		if (dst->touched || 0 != dst->clears)
		{
			copyBufferToTexture(_list, _dst, _dstSubresource, _box, memory.buffer, memory.offset, size.rowBytes, size.rowBytes * size.rows, 0);
			return;
		}

		// Before the list, as in updateBuffer.
		const uint32_t mips = _dst->desc.mips;
		VkImageMemoryBarrier imb = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, NULL, 0, VK_ACCESS_TRANSFER_WRITE_BIT, _dst->home, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
			, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, _dst->image, { _dst->aspect, _dstSubresource % mips, 1, _dstSubresource / mips, _dst->barrierLayers(1) } };
		const VkCommandBuffer cmd = _list->recording->pre;
		vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &imb);
		const VkBufferImageCopy copy = bufferImageCopy(_dst, _dstSubresource, _box, memory.offset, size.rowBytes, size.rowBytes * size.rows, copyAspect(_dst, 0) );
		vkCmdCopyBufferToImage(cmd, memory.buffer->storage->buffer, _dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
		std::swap(imb.oldLayout, imb.newLayout);
		imb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
		imb.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
		vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &imb);
	}

	namespace
	{
		/// For what vkCmdCopyImage does not do: between depth and colour, or a small mip of a compressed texture into one of another size.
		void copyThroughBuffer(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, const Box& _dstBox, Texture* _src, uint32_t _srcSubresource, const Box& _srcBox)
		{
			const CopySize size = copySize(_src, _srcSubresource, &_srcBox, 0);
			BufferDesc desc;
			desc.size = size.rowBytes * size.rows * size.slices;
			Buffer* buffer = createBuffer(desc);
			if (NULL == buffer) { return; }
			copyTextureToBuffer(_list, buffer, 0, size.rowBytes, size.rowBytes * size.rows, _src, _srcSubresource, &_srcBox, 0);
			copyBufferToTexture(_list, _dst, _dstSubresource, &_dstBox, buffer, 0, size.rowBytes, size.rowBytes * size.rows, 0);
			buffer->release(); // the recording has it
		}
	}

	void copyTexture(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, uint32_t _dstX, uint32_t _dstY, uint32_t _dstZ, Texture* _src, uint32_t _srcSubresource, const Box* _box)
	{
		if (!recordingNow(_list) || NULL == _dst || NULL == _src || !validBox(_src, _srcSubresource, _box) || !validBox(_dst, _dstSubresource, NULL) ) { return; }

		const FormatDesc& sf = formatDesc(_src->desc.format);
		const FormatDesc& df = formatDesc(_dst->desc.format);
		const uint32_t srcMip = _srcSubresource % _src->desc.mips, srcLayer = _srcSubresource / _src->desc.mips;
		const uint32_t dstMip = _dstSubresource % _dst->desc.mips, dstLayer = _dstSubresource / _dst->desc.mips;
		const Box whole = { 0, 0, 0, _src->mipWidth(srcMip), _src->mipHeight(srcMip), _src->mipDepth(srcMip) };
		const Box& box  = NULL == _box ? whole : *_box;

		if (sf.blockBytes != df.blockBytes || _src->desc.samples != _dst->desc.samples)
		{
			message("copyTexture: formats of another size, or another number of samples");
			return;
		}

		const uint32_t blocksX = (box.right - box.left + sf.blockWidth - 1) / sf.blockWidth, blocksY = (box.bottom - box.top + sf.blockHeight - 1) / sf.blockHeight;
		const Box dstBox = { _dstX, _dstY, _dstZ, _dstX + blocksX * df.blockWidth, _dstY + blocksY * df.blockHeight, _dstZ + box.back - box.front };
		VkExtent3D extent = { std::min(box.right, whole.right) - box.left, std::min(box.bottom, whole.bottom) - box.top, box.back - box.front };

		if (_dstX + (blocksX - 1) * df.blockWidth >= _dst->mipWidth(dstMip) || _dstY + (blocksY - 1) * df.blockHeight >= _dst->mipHeight(dstMip) || dstBox.back > _dst->mipDepth(dstMip) )
		{
			message("copyTexture: the box does not fit");
			return;
		}

		const bool sameKind = _src->aspect == _dst->aspect && (0 != (_src->aspect & VK_IMAGE_ASPECT_COLOR_BIT) || _src->format == _dst->format);
		const bool edge = 1 < sf.blockWidth && 1 < df.blockWidth && (_dstX + extent.width > _dst->mipWidth(dstMip) || _dstY + extent.height > _dst->mipHeight(dstMip)
			|| ( (extent.width % sf.blockWidth != 0 && _dstX + extent.width != _dst->mipWidth(dstMip) ) || (extent.height % sf.blockHeight != 0 && _dstY + extent.height != _dst->mipHeight(dstMip) ) ) );

		if (1 == _src->desc.samples && (!sameKind || edge) )
		{
			copyThroughBuffer(_list, _dst, _dstSubresource, dstBox, _src, _srcSubresource, box);
			return;
		}
		if (!sameKind)
		{
			message("copyTexture: between multisampled depth and colour");
			return;
		}

		TextureEntry* src = entryOf(_list, _src);
		TextureEntry* dst = entryOf(_list, _dst);
		const bool same = src == dst && _srcSubresource == _dstSubresource;
		const VkImageLayout from = same ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
		const VkImageLayout to   = same ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
		if (same)
		{
			needSubresource(_list, dst, _dstSubresource, to, { VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_TRANSFER_WRITE_BIT, true });
		}
		else
		{
			needSubresource(_list, src, _srcSubresource, from, kCopyFrom);
			needSubresource(_list, dst, _dstSubresource, to, kCopyTo);
		}
		startCopy(_list);

		VkImageCopy copy = {};
		copy.srcSubresource = { _src->aspect, srcMip, srcLayer, 1 };
		copy.srcOffset      = { int32_t(box.left), int32_t(box.top), int32_t(box.front) };
		copy.dstSubresource = { _dst->aspect, dstMip, dstLayer, 1 };
		copy.dstOffset      = { int32_t(_dstX), int32_t(_dstY), int32_t(_dstZ) };
		copy.extent         = extent;
		vkCmdCopyImage(_list->cmd(), _src->image, from, _dst->image, to, 1, &copy);
	}

	void copyResource(CommandList* _list, Texture* _dst, Texture* _src)
	{
		if (!recordingNow(_list) || NULL == _dst || NULL == _src || _dst == _src) { return; }

		const TextureDesc& sd = _src->desc;
		const TextureDesc& dd = _dst->desc;
		if (sd.dim != dd.dim || sd.width != dd.width || sd.height != dd.height || sd.depth != dd.depth || sd.layers != dd.layers || sd.mips != dd.mips || sd.samples != dd.samples)
		{
			message("copyResource: the textures have not the same shape");
			return;
		}
		if (_src->aspect != _dst->aspect || formatDesc(sd.format).blockWidth != formatDesc(dd.format).blockWidth || formatDesc(sd.format).blockBytes != formatDesc(dd.format).blockBytes)
		{
			for (uint32_t ii = 0; ii < _src->numSubresources(); ++ii) { copyTexture(_list, _dst, ii, 0, 0, 0, _src, ii); }
			return;
		}

		need(_list, entryOf(_list, _src), 0, sd.mips, 0, sd.layers, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kCopyFrom);
		need(_list, entryOf(_list, _dst), 0, dd.mips, 0, dd.layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kCopyTo);
		startCopy(_list);

		std::vector<VkImageCopy> copies;
		for (uint32_t mip = 0; mip < sd.mips; ++mip)
		{
			VkImageCopy copy = {};
			copy.srcSubresource = { _src->aspect, mip, 0, sd.layers };
			copy.dstSubresource = { _dst->aspect, mip, 0, sd.layers };
			copy.extent         = { _src->mipWidth(mip), _src->mipHeight(mip), _src->mipDepth(mip) };
			copies.push_back(copy);
		}
		vkCmdCopyImage(_list->cmd(), _src->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, _dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size() ), copies.data() );
	}

	// ---- Resolve

	namespace
	{
		/// With a render pass, which averages in the format of the views and not in that of the images.
		void resolveInPass(CommandList* _list, TextureEntry* _dst, uint32_t _dstSubresource, TextureEntry* _src, uint32_t _srcSubresource, VkFormat _format)
		{
			const Need target = { VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, true };
			needSubresource(_list, _src, _srcSubresource, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, target);
			needSubresource(_list, _dst, _dstSubresource, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, target);
			startCopy(_list);

			const VkDevice device = s_dev->host.device;
			const VkAllocationCallbacks* allocator = s_dev->host.allocator;
			VkImageView views[2] = {};
			for (uint32_t ii = 0; ii < 2; ++ii)
			{
				const Texture* texture = (0 == ii ? _src : _dst)->texture;
				const uint32_t sub = 0 == ii ? _srcSubresource : _dstSubresource;
				VkImageViewUsageCreateInfo ivuci = { VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO, NULL, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT };
				VkImageViewCreateInfo ivci = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, &ivuci, 0, texture->image, VK_IMAGE_VIEW_TYPE_2D, _format, {}
					, { VK_IMAGE_ASPECT_COLOR_BIT, sub % texture->desc.mips, 1, sub / texture->desc.mips, 1 } };
				if (!check(vkCreateImageView(device, &ivci, allocator, &views[ii]), "vkCreateImageView") ) { return; }
				_list->recording->imageViews.push_back(views[ii]);
			}

			PassKey key;
			memset(&key, 0, sizeof(key) );
			key.formats.num       = 1;
			key.formats.colors[0] = _format;
			key.formats.samples   = _src->texture->desc.samples;
			key.resolve           = 1;
			const VkRenderPass pass = getRenderPass(key);
			const uint32_t mip = _dstSubresource % _dst->texture->desc.mips;
			const VkExtent2D extent = { _dst->texture->mipWidth(mip), _dst->texture->mipHeight(mip) };
			VkFramebufferCreateInfo fci = { VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, NULL, 0, pass, 2, views, extent.width, extent.height, 1 };
			VkFramebuffer frameBuffer = VK_NULL_HANDLE;
			if (!check(vkCreateFramebuffer(device, &fci, allocator, &frameBuffer), "vkCreateFramebuffer") ) { return; }
			_list->recording->framebuffers.push_back(frameBuffer);

			VkRenderPassBeginInfo rpbi = { VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, NULL, pass, frameBuffer, { { 0, 0 }, extent }, 0, NULL };
			vkCmdBeginRenderPass(_list->cmd(), &rpbi, VK_SUBPASS_CONTENTS_INLINE);
			vkCmdEndRenderPass(_list->cmd() );
			++s_dev->passes;
		}
	}

	void resolve(CommandList* _list, Texture* _dst, uint32_t _dstSubresource, Texture* _src, uint32_t _srcSubresource, Format::Enum _format)
	{
		if (!recordingNow(_list) || NULL == _dst || NULL == _src || !validBox(_dst, _dstSubresource, NULL) || !validBox(_src, _srcSubresource, NULL) ) { return; }
		if (1 == _src->desc.samples)
		{
			copyTexture(_list, _dst, _dstSubresource, 0, 0, 0, _src, _srcSubresource);
			return;
		}

		const uint32_t srcMip = _srcSubresource % _src->desc.mips, dstMip = _dstSubresource % _dst->desc.mips;
		if (0 == (_src->aspect & _dst->aspect & VK_IMAGE_ASPECT_COLOR_BIT) || 1 != _dst->desc.samples
		||  _src->mipWidth(srcMip) != _dst->mipWidth(dstMip) || _src->mipHeight(srcMip) != _dst->mipHeight(dstMip) )
		{
			message("resolve: colour textures of the same size only");
			return;
		}

		TextureEntry* src = entryOf(_list, _src);
		TextureEntry* dst = entryOf(_list, _dst);
		const VkFormat format = Format::Unknown == _format ? _src->format : vkFormat(_format);

		if (format != _src->format || format != _dst->format)
		{
			if (0 == (_src->desc.flags & _dst->desc.flags & TextureFlag::ColorTarget) )
			{
				message("resolve: in another format than the textures' it needs TextureFlag::ColorTarget on both");
				return;
			}
			resolveInPass(_list, dst, _dstSubresource, src, _srcSubresource, format);
			return;
		}

		needSubresource(_list, src, _srcSubresource, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kCopyFrom);
		needSubresource(_list, dst, _dstSubresource, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kCopyTo);
		startCopy(_list);
		VkImageResolve ir = {};
		ir.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, srcMip, _srcSubresource / _src->desc.mips, 1 };
		ir.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, dstMip, _dstSubresource / _dst->desc.mips, 1 };
		ir.extent         = { _src->mipWidth(srcMip), _src->mipHeight(srcMip), 1 };
		vkCmdResolveImage(_list->cmd(), _src->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, _dst->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ir);
	}

	// ---- Mips

	void generateMips(CommandList* _list, View* _view)
	{
		if (!recordingNow(_list) || NULL == _view || !_view->texture || ViewKind::Sampled != _view->desc.kind) { return; }

		Texture* texture = _view->texture.ptr;
		VkFormatProperties fp = {};
		vkGetPhysicalDeviceFormatProperties(s_dev->host.physicalDevice, texture->format, &fp);
		const VkFormatFeatureFlags blit = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT;

		if (0 == (texture->aspect & VK_IMAGE_ASPECT_COLOR_BIT) || 1 != texture->desc.samples || blit != (fp.optimalTilingFeatures & blit) )
		{
			message("generateMips: not possible for format %d", texture->desc.format);
			return;
		}

		const VkFilter filter = 0 != (fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
		const bool volume = Dim::Tex3D == texture->desc.dim;
		const uint32_t layer = volume ? 0 : _view->desc.layer, layers = volume ? 1 : _view->desc.layers;
		TextureEntry* entry = entryOf(_list, texture);

		for (uint32_t mip = _view->desc.mip + 1; mip < _view->desc.mip + _view->desc.mips; ++mip)
		{
			need(_list, entry, mip - 1, 1, layer, layers, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kCopyFrom);
			need(_list, entry, mip,     1, layer, layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kCopyTo);
			startCopy(_list);
			VkImageBlit ib = {};
			ib.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, mip - 1, layer, layers };
			ib.srcOffsets[1]  = { int32_t(texture->mipWidth(mip - 1) ), int32_t(texture->mipHeight(mip - 1) ), int32_t(texture->mipDepth(mip - 1) ) };
			ib.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, mip, layer, layers };
			ib.dstOffsets[1]  = { int32_t(texture->mipWidth(mip) ), int32_t(texture->mipHeight(mip) ), int32_t(texture->mipDepth(mip) ) };
			vkCmdBlitImage(_list->cmd(), texture->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &ib, filter);
		}
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
