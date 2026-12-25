/*
 * nue::d3d on Vulkan: buffers, textures, views, samplers and the stand-ins for empty slots. See nue_d3d_vk.h.
 */
#include "bgfx_p.h"

#if BGFX_CONFIG_RENDERER_VULKAN
#include "nue_d3d_vk.h"

#include <algorithm>

namespace bgfx { namespace nue { namespace d3d
{
	// ---- Storage of buffers. Small upload memory comes from pages with places of one size: a constant buffer that is discarded a thousand times a frame costs a list
	// operation each time, and its places share a few VkBuffers.

	namespace
	{
		constexpr uint32_t kPoolMin    = 256;       // also the largest alignment a device may ask for
		constexpr uint32_t kPools      = 9;         // 256 bytes .. 64 KB
		constexpr uint32_t kPoolPage   = 1 << 20;

		struct Place { VkBuffer buffer; uint32_t offset; uint8_t* map; };
		struct Pool
		{
			std::mutex         mutex;
			std::vector<Place> free;
			std::vector<std::pair<VkBuffer, Allocation>> pages;
		} s_pools[kPools];

		VkBufferUsageFlags bufferUsage(uint32_t _use)
		{
			return VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT
				| (0 != (_use & BufferUse::Vertex)       ? VK_BUFFER_USAGE_VERTEX_BUFFER_BIT        : 0)
				| (0 != (_use & BufferUse::Index)        ? VK_BUFFER_USAGE_INDEX_BUFFER_BIT         : 0)
				| (0 != (_use & BufferUse::Constant)     ? VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_STORAGE_BUFFER_BIT : 0) // or as BindingType::ConstantStorage
				| (0 != (_use & BufferUse::TexelBuffer)  ? VK_BUFFER_USAGE_UNIFORM_TEXEL_BUFFER_BIT : 0)
				| (0 != (_use & BufferUse::Storage)      ? VK_BUFFER_USAGE_STORAGE_BUFFER_BIT       : 0)
				| (0 != (_use & BufferUse::StorageTexel) ? VK_BUFFER_USAGE_STORAGE_TEXEL_BUFFER_BIT : 0)
				| (0 != (_use & BufferUse::Indirect)     ? VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT      : 0)
				;
		}

		bool newVkBuffer(uint32_t _size, uint32_t _use, Memory::Enum _memory, VkBuffer* _buffer, Allocation* _allocation)
		{
			const VkDevice device = s_dev->host.device;
			VkBufferCreateInfo bci = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
			bci.size        = (uint64_t(_size) + 3) & ~UINT64_C(3); // fills and raw views work in 32 bits
			bci.usage       = bufferUsage(_use);
			bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

			if (!check(vkCreateBuffer(device, &bci, s_dev->host.allocator, _buffer), "vkCreateBuffer") )
			{
				return false;
			}

			VkMemoryRequirements req;
			vkGetBufferMemoryRequirements(device, *_buffer, &req);

			if (!allocate(req, Memory::Gpu == _memory ? MemoryUse::Gpu : Memory::Upload == _memory ? MemoryUse::Upload : MemoryUse::Readback, true, _allocation)
			||  !check(vkBindBufferMemory(device, *_buffer, _allocation->memory, _allocation->offset), "vkBindBufferMemory") )
			{
				freeAllocation(*_allocation);
				vkDestroyBuffer(device, *_buffer, s_dev->host.allocator);
				*_buffer = VK_NULL_HANDLE;
				return false;
			}
			return true;
		}
	}

	Ref<Storage> createStorage(uint32_t _size, uint32_t _use, Memory::Enum _memory, bool _pooled)
	{
		Ref<Storage> storage = Ref<Storage>::adopt(new Storage);
		storage->size = _size;

		if (_pooled && Memory::Upload == _memory && _size <= (kPoolMin << (kPools - 1) ) )
		{
			uint32_t index = 0;
			while ( (kPoolMin << index) < _size) { ++index; }

			Pool& pool = s_pools[index];
			std::lock_guard<std::mutex> lock(pool.mutex);

			if (pool.free.empty() )
			{
				VkBuffer   buffer = VK_NULL_HANDLE;
				Allocation allocation;

				if (!newVkBuffer(kPoolPage, ~0u, Memory::Upload, &buffer, &allocation) )
				{
					return Ref<Storage>();
				}
				for (uint32_t offset = kPoolPage; 0 < offset; offset -= kPoolMin << index)
				{
					pool.free.push_back({ buffer, offset - (kPoolMin << index), allocation.map + offset - (kPoolMin << index) });
				}
				pool.pages.push_back({ buffer, allocation });
			}

			const Place place = pool.free.back();
			pool.free.pop_back();
			storage->pool   = int32_t(index);
			storage->buffer = place.buffer;
			storage->offset = place.offset;
			storage->map    = place.map;
			return storage;
		}

		if (!newVkBuffer(_size, _use, _memory, &storage->buffer, &storage->allocation) )
		{
			return Ref<Storage>();
		}
		storage->map = Memory::Gpu == _memory ? NULL : storage->allocation.map;
		return storage;
	}

	Storage::~Storage()
	{
		if (0 <= pool)
		{
			std::lock_guard<std::mutex> lock(s_pools[pool].mutex);
			s_pools[pool].free.push_back({ buffer, offset, map });
		}
		else if (VK_NULL_HANDLE != buffer)
		{
			vkDestroyBuffer(s_dev->host.device, buffer, s_dev->host.allocator);
			freeAllocation(allocation);
		}
	}

	void destroyStoragePools()
	{
		for (Pool& pool : s_pools)
		{
			for (auto& page : pool.pages)
			{
				vkDestroyBuffer(s_dev->host.device, page.first, s_dev->host.allocator);
				freeAllocation(page.second);
			}
			pool.pages.clear();
			pool.free.clear();
		}
	}

	// ---- Buffers

	Buffer* createBuffer(const BufferDesc& _desc)
	{
		if (NULL == s_dev || 0 == _desc.size)
		{
			return NULL;
		}

		Ref<Storage> storage = createStorage(_desc.size, _desc.use, _desc.memory, true);

		if (!storage)
		{
			return NULL;
		}

		Buffer* buffer = new Buffer;
		buffer->desc      = _desc;
		buffer->desc.data = NULL;
		buffer->storage   = storage;

		if (NULL != _desc.data)
		{
			if (NULL != storage->map)
			{
				memcpy(storage->map, _desc.data, _desc.size);
			}
			else
			{
				Recording* setup = lockSetup(_desc.size);
				const Transient memory = allocUpload(setup, _desc.size, 16);

				if (NULL != memory.data)
				{
					memcpy(memory.data, _desc.data, _desc.size);
					const VkBufferCopy copy = { memory.offset, 0, _desc.size };
					vkCmdCopyBuffer(setup->main, memory.buffer->storage->buffer, storage->buffer, 1, &copy);
					setup->keep(storage.ptr);
				}
				unlockSetup();
			}
		}
		return buffer;
	}

	void destroy(Buffer* _buffer) { if (NULL != _buffer && NULL != s_dev) { _buffer->release(); } }

	Ref<Storage> currentStorage(Buffer* _buffer)
	{
		if (Memory::Upload != _buffer->desc.memory)
		{
			return _buffer->storage; // never changes
		}
		std::lock_guard<std::mutex> lock(s_dev->bufferMutex);
		return _buffer->storage;
	}

	void* getPointer(Buffer* _buffer)
	{
		return NULL == _buffer || NULL == s_dev ? NULL : currentStorage(_buffer)->map;
	}

	uint32_t getSize(const Buffer* _buffer) { return NULL == _buffer ? 0 : _buffer->desc.size; }

	// ---- Textures

	VkSampleCountFlagBits vkSamples(uint32_t _samples)
	{
		return VkSampleCountFlagBits(0 == _samples ? 1 : _samples);
	}

	CopySize copySize(const Texture* _texture, uint32_t _subresource, const Box* _box, uint32_t _aspect)
	{
		const FormatDesc& fd = formatDesc(_texture->desc.format);
		const uint32_t mip = _subresource % _texture->desc.mips;
		const uint32_t width  = NULL == _box ? _texture->mipWidth(mip)  : _box->right  - _box->left;
		const uint32_t height = NULL == _box ? _texture->mipHeight(mip) : _box->bottom - _box->top;
		const uint32_t depth  = NULL == _box ? _texture->mipDepth(mip)  : _box->back   - _box->front;
		const uint32_t bytes  = 0 != (_aspect & ClearFlag::Stencil) ? 1 : fd.blockBytes;
		return { (height + fd.blockHeight - 1) / fd.blockHeight, depth, (width + fd.blockWidth - 1) / fd.blockWidth * bytes };
	}

	VkBufferImageCopy bufferImageCopy(const Texture* _texture, uint32_t _subresource, const Box* _box, uint64_t _offset, uint32_t _rowPitch, uint32_t _slicePitch, VkImageAspectFlags _aspect)
	{
		const FormatDesc& fd = formatDesc(_texture->desc.format);
		const uint32_t mip   = _subresource % _texture->desc.mips;
		const uint32_t layer = _subresource / _texture->desc.mips;
		const uint32_t bytes = VK_IMAGE_ASPECT_STENCIL_BIT == _aspect ? 1 : fd.blockBytes;
		const uint32_t slice = 0 == _rowPitch ? 0 : _slicePitch / _rowPitch;

		VkBufferImageCopy copy = {};
		copy.bufferOffset      = _offset;
		copy.bufferRowLength   = _rowPitch / bytes * fd.blockWidth;
		copy.bufferImageHeight = slice * fd.blockHeight;
		copy.imageSubresource  = { _aspect, mip, layer, 1 };
		if (NULL == _box)
		{
			copy.imageExtent = { _texture->mipWidth(mip), _texture->mipHeight(mip), _texture->mipDepth(mip) };
		}
		else
		{
			// The last blocks of a small mip stick out of it: Direct3D's boxes count them whole, Vulkan's extents stop at the edge.
			copy.imageOffset = { int32_t(_box->left), int32_t(_box->top), int32_t(_box->front) };
			copy.imageExtent =
			{
				std::min(_box->right,  _texture->mipWidth(mip) )  - _box->left,
				std::min(_box->bottom, _texture->mipHeight(mip) ) - _box->top,
				_box->back - _box->front,
			};
		}
		// 0 means tight; a length below the copy's is only possible with one row or slice, where it does not matter
		if (copy.bufferRowLength   < copy.imageExtent.width)  { copy.bufferRowLength   = 0; }
		if (copy.bufferImageHeight < copy.imageExtent.height) { copy.bufferImageHeight = 0; }
		return copy;
	}

	static void uploadContents(Texture* _texture, const SubresourceData* _data)
	{
		const TextureDesc& desc = _texture->desc;
		const FormatDesc&  fd   = formatDesc(desc.format);
		uint64_t total = 0;

		for (uint32_t mip = 0; mip < desc.mips; ++mip)
		{
			const CopySize size = copySize(_texture, mip, NULL, 0);
			total += uint64_t(size.rowBytes) * size.rows * size.slices * desc.layers;
		}

		Recording* setup = lockSetup(total);
		setup->keep(_texture);
		imageBarrier(setup->main, _texture, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL
			, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);

		for (uint32_t sub = 0; sub < _texture->numSubresources(); ++sub)
		{
			const CopySize size = copySize(_texture, sub, NULL, 0);
			const uint64_t bytes = uint64_t(size.rowBytes) * size.rows * size.slices;
			const Transient memory = NULL == _data[sub].data || UINT32_MAX < bytes ? Transient{ NULL, NULL, 0 } : allocUpload(setup, uint32_t(bytes), 12 == fd.blockBytes ? 48 : 16);

			if (NULL == memory.data)
			{
				continue;
			}
			for (uint32_t slice = 0; slice < size.slices; ++slice)
			{
				for (uint32_t row = 0; row < size.rows; ++row)
				{
					memcpy( (uint8_t*)memory.data + (uint64_t(slice) * size.rows + row) * size.rowBytes
						, (const uint8_t*)_data[sub].data + uint64_t(slice) * _data[sub].slicePitch + uint64_t(row) * _data[sub].rowPitch, size.rowBytes);
				}
			}

			const VkBufferImageCopy copy = bufferImageCopy(_texture, sub, NULL, memory.offset, size.rowBytes, size.rowBytes * size.rows, _texture->aspect & ~VK_IMAGE_ASPECT_STENCIL_BIT);
			vkCmdCopyBufferToImage(setup->main, memory.buffer->storage->buffer, _texture->image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
		}

		imageBarrier(setup->main, _texture, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, _texture->home
			, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
		unlockSetup();
	}

	Texture* createTexture(const TextureDesc& _desc)
	{
		if (NULL == s_dev || Format::Unknown == _desc.format || Format::Count <= _desc.format
		||  0 == _desc.width || 0 == _desc.height || 0 == _desc.depth || 0 == _desc.layers)
		{
			return NULL;
		}

		const FormatDesc& fd = formatDesc(_desc.format);
		const bool depth = 0 != (fd.aspect & VK_IMAGE_ASPECT_DEPTH_BIT);
		const bool is3d  = Dim::Tex3D == _desc.dim;
		const bool is1d  = Dim::Tex1D == _desc.dim || Dim::Tex1DArray == _desc.dim;

		Ref<Texture> texture = Ref<Texture>::adopt(new Texture);
		TextureDesc& desc = texture->desc;
		desc = _desc;
		desc.data    = NULL;
		desc.dim     = is3d ? Dim::Tex3D : is1d ? Dim::Tex1D : Dim::Tex2D;
		desc.samples = std::max(1u, _desc.samples);

		uint32_t fullChain = 1;
		for (uint32_t size = std::max(std::max(_desc.width, _desc.height), is3d ? _desc.depth : 1); 1 < size; size >>= 1) { ++fullChain; }
		desc.mips = 0 == _desc.mips ? fullChain : std::min(_desc.mips, fullChain);

		texture->format = vkFormat(_desc.format);
		texture->aspect = fd.aspect;

		const bool twin = fd.srgbTwin != _desc.format;
		const VkFormat twins[2] = { texture->format, vkFormat(fd.srgbTwin) };
		VkImageFormatListCreateInfo iflci = { VK_STRUCTURE_TYPE_IMAGE_FORMAT_LIST_CREATE_INFO, NULL, 2, twins };

		VkImageCreateInfo ici = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
		ici.flags = 0
			| (0 != (desc.flags & TextureFlag::Cube) ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0)
			| (is3d && 0 != (desc.flags & TextureFlag::ColorTarget) ? VK_IMAGE_CREATE_2D_ARRAY_COMPATIBLE_BIT : 0)
			| (!depth && (twin || 0 != (desc.flags & TextureFlag::OtherFormats) ) ? VK_IMAGE_CREATE_MUTABLE_FORMAT_BIT | VK_IMAGE_CREATE_EXTENDED_USAGE_BIT : 0)
			;
		if (twin && 0 == (desc.flags & TextureFlag::OtherFormats) && s_dev->formatList)
		{
			ici.pNext = &iflci;
		}
		ici.imageType     = is3d ? VK_IMAGE_TYPE_3D : is1d ? VK_IMAGE_TYPE_1D : VK_IMAGE_TYPE_2D;
		ici.format        = texture->format;
		ici.extent        = { desc.width, is1d ? 1 : desc.height, is3d ? desc.depth : 1 };
		ici.mipLevels     = desc.mips;
		ici.arrayLayers   = desc.layers;
		ici.samples       = vkSamples(desc.samples);
		ici.tiling        = VK_IMAGE_TILING_OPTIMAL;
		ici.usage         = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT
			| (0 != (desc.flags & (TextureFlag::Sampled | TextureFlag::Shared) ) ? VK_IMAGE_USAGE_SAMPLED_BIT : 0)
			| (0 != (desc.flags & TextureFlag::ColorTarget) ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT             : 0)
			| (0 != (desc.flags & TextureFlag::DepthTarget) ? VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT     : 0)
			| (0 != (desc.flags & TextureFlag::Storage)     ? VK_IMAGE_USAGE_STORAGE_BIT                      : 0)
			;
		ici.sharingMode   = VK_SHARING_MODE_EXCLUSIVE;
		ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

		VkImageFormatProperties ifp;
		if (VK_SUCCESS != vkGetPhysicalDeviceImageFormatProperties(s_dev->host.physicalDevice, ici.format, ici.imageType, ici.tiling, ici.usage, ici.flags, &ifp)
		||  0 == (ifp.sampleCounts & ici.samples) || ifp.maxExtent.width < ici.extent.width || ifp.maxExtent.height < ici.extent.height || ifp.maxExtent.depth < ici.extent.depth
		||  ifp.maxArrayLayers < ici.arrayLayers || ifp.maxMipLevels < ici.mipLevels)
		{
			message("createTexture: the GPU has no such texture (format %d, %ux%ux%u, %u layers, %u mips, %u samples, flags 0x%x)"
				, desc.format, desc.width, desc.height, desc.depth, desc.layers, desc.mips, desc.samples, desc.flags);
			return NULL;
		}

		const VkDevice device = s_dev->host.device;
		if (!check(vkCreateImage(device, &ici, s_dev->host.allocator, &texture->image), "vkCreateImage") )
		{
			texture->image = VK_NULL_HANDLE;
			return NULL;
		}

		VkMemoryRequirements req;
		vkGetImageMemoryRequirements(device, texture->image, &req);

		if (!allocate(req, MemoryUse::Gpu, false, &texture->allocation)
		||  !check(vkBindImageMemory(device, texture->image, texture->allocation.memory, texture->allocation.offset), "vkBindImageMemory") )
		{
			return NULL;
		}

		texture->home = 0 != (desc.flags & TextureFlag::Shared)      ? VK_IMAGE_LAYOUT_GENERAL
			:           0 != (desc.flags & TextureFlag::Sampled)     ? (depth ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL)
			:           0 != (desc.flags & TextureFlag::ColorTarget) ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL
			:           0 != (desc.flags & TextureFlag::DepthTarget) ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL
			:           VK_IMAGE_LAYOUT_GENERAL
			;

		if (0 != (desc.flags & TextureFlag::Shared) )
		{
			std::lock_guard<std::mutex> lock(s_dev->sharedMutex);
			s_dev->shared.insert(uint64_t(texture->image) );
		}

		if (NULL != _desc.data && 1 == desc.samples)
		{
			if (0 != (texture->aspect & VK_IMAGE_ASPECT_STENCIL_BIT) )
			{
				message("createTexture: first contents of a depth-stencil texture are not supported (use copyBufferToTexture for each part)");
			}
			uploadContents(texture.ptr, _desc.data);
		}
		else
		{
			Recording* setup = lockSetup(0);
			setup->keep(texture.ptr);
			imageBarrier(setup->main, texture.ptr, VK_IMAGE_LAYOUT_UNDEFINED, texture->home
				, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT);
			unlockSetup();
		}

		Texture* result = texture.ptr;
		result->addRef();
		return result;
	}

	Texture::~Texture()
	{
		if (VK_NULL_HANDLE == image)
		{
			return;
		}
		if (0 != (desc.flags & TextureFlag::Shared) )
		{
			// bgfx does not say when a frame that used it is done; it waits for its oldest frame before it sends a new one.
			std::lock_guard<std::mutex> lock(s_dev->sharedMutex);
			s_dev->shared.erase(uint64_t(image) );
			s_dev->garbage.push_back({ s_dev->bgfxSubmits + BGFX_CONFIG_MAX_FRAME_LATENCY + 2, image, allocation });
			return;
		}
		vkDestroyImage(s_dev->host.device, image, s_dev->host.allocator);
		freeAllocation(allocation);
	}

	void destroy(Texture* _texture) { if (NULL != _texture && NULL != s_dev) { _texture->release(); } }

	void getDesc(const Texture* _texture, TextureDesc* _desc) { *_desc = _texture->desc; }

	TextureHandle getBgfxTexture(Texture* _texture)
	{
		if (NULL == s_dev || NULL == _texture || 0 == (_texture->desc.flags & TextureFlag::Shared) || Dim::Tex2D != _texture->desc.dim || 1 != _texture->desc.samples)
		{
			return BGFX_INVALID_HANDLE;
		}

		TextureFormat::Enum format = TextureFormat::Unknown;
		switch (_texture->desc.format)
		{
		case Format::R8Unorm:      format = TextureFormat::R8;       break;
		case Format::RG8Unorm:     format = TextureFormat::RG8;      break;
		case Format::RGBA8Unorm:
		case Format::RGBA8Srgb:    format = TextureFormat::RGBA8;    break;
		case Format::BGRA8Unorm:
		case Format::BGRA8Srgb:    format = TextureFormat::BGRA8;    break;
		case Format::R16Float:     format = TextureFormat::R16F;     break;
		case Format::RG16Float:    format = TextureFormat::RG16F;    break;
		case Format::RGBA16Float:  format = TextureFormat::RGBA16F;  break;
		case Format::RGBA16Unorm:  format = TextureFormat::RGBA16;   break;
		case Format::R32Float:     format = TextureFormat::R32F;     break;
		case Format::RG32Float:    format = TextureFormat::RG32F;    break;
		case Format::RGBA32Float:  format = TextureFormat::RGBA32F;  break;
		case Format::RGB10A2Unorm: format = TextureFormat::RGB10A2;  break;
		case Format::RG11B10Float: format = TextureFormat::RG11B10F; break;
		default: return BGFX_INVALID_HANDLE;
		}

		// The commands that bring the image to its layout have to run before bgfx's frame.
		flushSetup();

		return createTexture2D(uint16_t(_texture->desc.width), uint16_t(_texture->desc.height), 1 < _texture->desc.mips, uint16_t(_texture->desc.layers), format
			, BGFX_TEXTURE_NONE | BGFX_SAMPLER_NONE, NULL, uint64_t(_texture->image) );
	}

	// ---- Views

	static VkImageViewType viewType(Dim::Enum _dim)
	{
		switch (_dim)
		{
		case Dim::Tex1D:                          return VK_IMAGE_VIEW_TYPE_1D;
		case Dim::Tex1DArray:                     return VK_IMAGE_VIEW_TYPE_1D_ARRAY;
		case Dim::Tex2DArray:
		case Dim::Tex2DMSArray:                   return VK_IMAGE_VIEW_TYPE_2D_ARRAY;
		case Dim::Tex3D:                          return VK_IMAGE_VIEW_TYPE_3D;
		case Dim::Cube:                           return VK_IMAGE_VIEW_TYPE_CUBE;
		case Dim::CubeArray:                      return VK_IMAGE_VIEW_TYPE_CUBE_ARRAY;
		default:                                  return VK_IMAGE_VIEW_TYPE_2D;
		}
	}

	static VkImageView newImageView(const View* _view, Dim::Enum _dim)
	{
		const Texture*  texture = _view->texture.ptr;
		const ViewDesc& desc    = _view->desc;
		const bool multisampled = 1 < texture->desc.samples;
		const bool wantsMs      = Dim::Tex2DMS == _dim || Dim::Tex2DMSArray == _dim;
		const bool is3d = Dim::Tex3D == texture->desc.dim;
		const bool is1d = Dim::Tex1D == texture->desc.dim;
		const bool slices = is3d && ViewKind::Color == desc.kind;
		uint32_t layers = desc.layers;

		if (ViewKind::Color != desc.kind && ViewKind::Depth != desc.kind && multisampled != wantsMs) { return VK_NULL_HANDLE; }
		if (!slices && is3d != (Dim::Tex3D == _dim) )                                              { return VK_NULL_HANDLE; }
		if (is1d != (Dim::Tex1D == _dim || Dim::Tex1DArray == _dim) )                              { return VK_NULL_HANDLE; }

		switch (_dim)
		{
		case Dim::Tex1D: case Dim::Tex2D: case Dim::Tex2DMS:
			layers = 1;
			break;
		case Dim::Cube:
			if (6 > layers || 0 == (texture->desc.flags & TextureFlag::Cube) ) { return VK_NULL_HANDLE; }
			layers = 6;
			break;
		case Dim::CubeArray:
			if (6 > layers || 0 == (texture->desc.flags & TextureFlag::Cube) || !has(Feature::CubeArray) ) { return VK_NULL_HANDLE; }
			layers = layers / 6 * 6;
			break;
		default:
			break;
		}

		static const VkComponentSwizzle s_swizzle[] =
		{
			VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_G, VK_COMPONENT_SWIZZLE_B, VK_COMPONENT_SWIZZLE_A, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ONE
		};
		VkImageUsageFlags usage = 0;
		VkImageAspectFlags aspect = texture->aspect;
		VkImageViewCreateInfo ivci = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };

		switch (desc.kind)
		{
		case ViewKind::Storage: usage = VK_IMAGE_USAGE_STORAGE_BIT; break;
		case ViewKind::Color:   usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT; break;
		case ViewKind::Depth:   usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT; break;
		default:
			usage = VK_IMAGE_USAGE_SAMPLED_BIT;
			if (0 != (aspect & (VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT) ) )
			{
				aspect = desc.stencil ? VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
			}
			for (uint32_t ii = 0; ii < 4; ++ii)
			{
				uint32_t source = std::min<uint32_t>(desc.swizzle[ii], 5);
				if (VK_FORMAT_R4G4B4A4_UNORM_PACK16 == _view->format && 4 > source) { source = (source + 1) % 4; }
				(&ivci.components.r)[ii] = s_swizzle[source];
			}
			break;
		}

		VkImageViewUsageCreateInfo ivuci = { VK_STRUCTURE_TYPE_IMAGE_VIEW_USAGE_CREATE_INFO, NULL, usage };
		ivci.pNext            = &ivuci;
		ivci.image            = texture->image;
		ivci.viewType         = slices && Dim::Tex3D == _dim ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : viewType(_dim);
		ivci.format           = _view->format;
		ivci.subresourceRange = { aspect, desc.mip, desc.mips, is3d && !slices ? 0 : desc.layer, is3d && !slices ? 1 : layers };

		VkImageView view = VK_NULL_HANDLE;
		return check(vkCreateImageView(s_dev->host.device, &ivci, s_dev->host.allocator, &view), "vkCreateImageView") ? view : VK_NULL_HANDLE;
	}

	VkImageView View::imageView(Dim::Enum _dim)
	{
		if (_dim == desc.dim)
		{
			return image;
		}

		constexpr uint64_t none = UINT64_MAX; // tried: it does not fit
		uint64_t have = other[_dim].load();

		if (0 == have)
		{
			const VkImageView view = newImageView(this, _dim);
			uint64_t expected = 0;
			have = VK_NULL_HANDLE == view ? none : uint64_t(view);

			if (!other[_dim].compare_exchange_strong(expected, have) )
			{
				if (VK_NULL_HANDLE != view) { vkDestroyImageView(s_dev->host.device, view, s_dev->host.allocator); }
				have = expected;
			}
		}
		return none == have ? VkImageView(VK_NULL_HANDLE) : VkImageView(have);
	}

	View* createView(Texture* _texture, const ViewDesc& _desc)
	{
		if (NULL == s_dev || NULL == _texture || ViewKind::Raw == _desc.kind || Dim::Buffer == _desc.dim)
		{
			return NULL;
		}

		const TextureDesc& td = _texture->desc;
		const bool target = ViewKind::Sampled != _desc.kind;
		const bool slices = Dim::Tex3D == td.dim;
		Ref<View> view = Ref<View>::adopt(new View);
		ViewDesc& desc = view->desc;
		desc         = _desc;
		view->id     = s_dev->nextId++;
		view->texture = Ref<Texture>(_texture);

		if (desc.mip >= td.mips)
		{
			return NULL;
		}
		const uint32_t numLayers = slices ? _texture->mipDepth(desc.mip) : td.layers;
		if (desc.layer >= numLayers)
		{
			return NULL;
		}
		desc.mips   = target ? 1 : std::min(desc.mips, td.mips - desc.mip);
		desc.layers = std::min(desc.layers, numLayers - desc.layer);
		if (Dim::Tex1D == desc.dim || Dim::Tex2D == desc.dim || Dim::Tex2DMS == desc.dim) { desc.layers = 1; }

		if (0 != (_texture->aspect & VK_IMAGE_ASPECT_COLOR_BIT) )
		{
			desc.format   = Format::Unknown == desc.format ? td.format : desc.format;
			view->format  = vkFormat(desc.format);
			view->numeric = formatDesc(desc.format).numeric;
			if (desc.format != td.format && desc.format != formatDesc(td.format).srgbTwin && 0 == (td.flags & TextureFlag::OtherFormats) )
			{
				message("createView: another format needs TextureFlag::OtherFormats");
				return NULL;
			}
			const FormatInfo has = getFormatInfo(td.format), wants = getFormatInfo(desc.format);
			if (has.blockBytes != wants.blockBytes || has.blockWidth != wants.blockWidth || has.blockHeight != wants.blockHeight)
			{
				message("createView: format %d has another size than the texture's", desc.format);
				return NULL;
			}
		}
		else
		{
			desc.format   = td.format;
			view->format  = _texture->format;
			view->numeric = desc.stencil ? Numeric::Uint : Numeric::Float;
		}

		view->image = newImageView(view.ptr, desc.dim);
		if (VK_NULL_HANDLE == view->image)
		{
			message("createView: the texture has no such view (kind %d, shape %d)", desc.kind, desc.dim);
			return NULL;
		}

		View* result = view.ptr;
		result->addRef();
		return result;
	}

	View* createView(Buffer* _buffer, const ViewDesc& _desc)
	{
		if (NULL == s_dev || NULL == _buffer || _desc.offset >= _buffer->desc.size || (ViewKind::Sampled != _desc.kind && ViewKind::Raw != _desc.kind && ViewKind::Storage != _desc.kind) )
		{
			return NULL;
		}

		Ref<View> view = Ref<View>::adopt(new View);
		view->desc      = _desc;
		view->desc.dim  = Dim::Buffer;
		view->desc.size = std::min(_desc.size, _buffer->desc.size - _desc.offset);
		view->id        = s_dev->nextId++;
		view->buffer    = Ref<Buffer>(_buffer);

		if (Format::Unknown != _desc.format)
		{
			view->format  = vkFormat(_desc.format);
			view->numeric = formatDesc(_desc.format).numeric;

			// whole texels, and not more than the device can show
			const uint32_t bytes = std::max<uint32_t>(1, formatDesc(_desc.format).blockBytes);
			view->desc.size = uint32_t(std::min<uint64_t>(view->desc.size / bytes, s_dev->caps.maxTexelBufferElements) * bytes);

			const Ref<Storage> storage = currentStorage(_buffer);
			VkBufferViewCreateInfo bvci = { VK_STRUCTURE_TYPE_BUFFER_VIEW_CREATE_INFO, NULL, 0, storage->buffer, view->format, storage->offset + _desc.offset, view->desc.size };
			if (0 == view->desc.size || !check(vkCreateBufferView(s_dev->host.device, &bvci, s_dev->host.allocator, &view->texels), "vkCreateBufferView") )
			{
				view->texels = VK_NULL_HANDLE;
				return NULL;
			}
			view->texelStorage = storage;
		}
		else if (ViewKind::Sampled == _desc.kind)
		{
			return NULL;
		}

		if (_desc.counter)
		{
			const uint32_t zero[4] = {};
			BufferDesc bd;
			bd.size = 4;
			bd.use  = BufferUse::Storage | BufferUse::Indirect;
			bd.data = zero;
			view->counter = Ref<Buffer>::adopt(createBuffer(bd) );
			if (!view->counter) { return NULL; }
		}

		View* result = view.ptr;
		result->addRef();
		return result;
	}

	View::~View()
	{
		const VkDevice device = s_dev->host.device;
		const VkAllocationCallbacks* allocator = s_dev->host.allocator;
		if (VK_NULL_HANDLE != image)  { vkDestroyImageView(device, image, allocator); }
		if (VK_NULL_HANDLE != texels) { vkDestroyBufferView(device, texels, allocator); }
		for (std::atomic<uint64_t>& view : other)
		{
			if (0 != view && UINT64_MAX != view) { vkDestroyImageView(device, VkImageView(view.load() ), allocator); }
		}
	}

	void destroy(View* _view) { if (NULL != _view && NULL != s_dev) { _view->release(); } }

	// ---- Samplers. A device may allow only 4000 of them, so equal ones are the same; like in Direct3D (4096) they stay.

	VkCompareOp vkCompare(Compare::Enum _compare)
	{
		static const VkCompareOp s_compare[] =
		{
			VK_COMPARE_OP_NEVER, VK_COMPARE_OP_LESS, VK_COMPARE_OP_EQUAL, VK_COMPARE_OP_LESS_OR_EQUAL,
			VK_COMPARE_OP_GREATER, VK_COMPARE_OP_NOT_EQUAL, VK_COMPARE_OP_GREATER_OR_EQUAL, VK_COMPARE_OP_ALWAYS
		};
		return s_compare[_compare & 7];
	}

	namespace
	{
		std::mutex s_samplerMutex;
		std::unordered_map<std::string, Sampler*> s_samplers;

		VkSampler newSampler(const SamplerDesc& _desc)
		{
			const auto filter = [](Filter::Enum _filter) { return Filter::Linear == _filter ? VK_FILTER_LINEAR : VK_FILTER_NEAREST; };
			const auto address = [](Address::Enum _address)
			{
				static const VkSamplerAddressMode s_address[] =
				{
					VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
					VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER, VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE
				};
				return Address::MirrorOnce == _address && !s_dev->mirrorClamp ? VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT : s_address[_address];
			};

			VkSamplerCreateInfo sci = { VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
			sci.magFilter        = filter(_desc.magFilter);
			sci.minFilter        = filter(_desc.minFilter);
			sci.mipmapMode       = Filter::Linear == _desc.mipFilter ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
			sci.addressModeU     = address(_desc.addressU);
			sci.addressModeV     = address(_desc.addressV);
			sci.addressModeW     = address(_desc.addressW);
			sci.mipLodBias       = std::max(-s_dev->caps.maxLodBias, std::min(s_dev->caps.maxLodBias, _desc.lodBias) );
			sci.anisotropyEnable = 1 < _desc.anisotropy && 1 < s_dev->caps.maxAnisotropy;
			sci.maxAnisotropy    = sci.anisotropyEnable ? float(std::min(_desc.anisotropy, s_dev->caps.maxAnisotropy) ) : 1.0f;
			sci.compareEnable    = _desc.comparison;
			sci.compareOp        = vkCompare(_desc.compare);
			sci.minLod           = std::max(0.0f, _desc.minLod);
			sci.maxLod           = std::max(sci.minLod, _desc.maxLod);

			VkSamplerCustomBorderColorCreateInfoEXT scbcci = { VK_STRUCTURE_TYPE_SAMPLER_CUSTOM_BORDER_COLOR_CREATE_INFO_EXT };
			VkSamplerReductionModeCreateInfo srmci = { VK_STRUCTURE_TYPE_SAMPLER_REDUCTION_MODE_CREATE_INFO };

			if (Address::Border == _desc.addressU || Address::Border == _desc.addressV || Address::Border == _desc.addressW)
			{
				const float* bc = _desc.border;
				const auto is = [&](float _rgb, float _a) { return bc[0] == _rgb && bc[1] == _rgb && bc[2] == _rgb && bc[3] == _a; };

				if (is(0.0f, 0.0f) || is(0.0f, 1.0f) || is(1.0f, 1.0f) || !s_dev->anyBorder)
				{
					sci.borderColor = 0.5f > bc[3] ? VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK
						: 1.5f > bc[0] + bc[1] + bc[2] ? VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK
						: VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE
						;
				}
				else
				{
					sci.borderColor = VK_BORDER_COLOR_FLOAT_CUSTOM_EXT;
					memcpy(scbcci.customBorderColor.float32, bc, sizeof(float) * 4);
					scbcci.format = VK_FORMAT_UNDEFINED;
					scbcci.pNext  = sci.pNext;
					sci.pNext     = &scbcci;
				}
			}
			if (Reduction::Average != _desc.reduction && has(Feature::MinMaxFilter) && !_desc.comparison)
			{
				srmci.reductionMode = Reduction::Minimum == _desc.reduction ? VK_SAMPLER_REDUCTION_MODE_MIN : VK_SAMPLER_REDUCTION_MODE_MAX;
				srmci.pNext = sci.pNext;
				sci.pNext   = &srmci;
			}

			VkSampler sampler = VK_NULL_HANDLE;
			return check(vkCreateSampler(s_dev->host.device, &sci, s_dev->host.allocator, &sampler), "vkCreateSampler") ? sampler : VK_NULL_HANDLE;
		}
	}

	Sampler::~Sampler()
	{
		if (VK_NULL_HANDLE != sampler) { vkDestroySampler(s_dev->host.device, sampler, s_dev->host.allocator); }
	}

	Sampler* createSampler(const SamplerDesc& _desc)
	{
		if (NULL == s_dev)
		{
			return NULL;
		}

		const uint8_t small[] =
		{
			_desc.minFilter, _desc.magFilter, _desc.mipFilter, _desc.addressU, _desc.addressV, _desc.addressW, _desc.comparison, _desc.compare, _desc.reduction
		};
		const float  floats[] = { _desc.lodBias, _desc.minLod, _desc.maxLod, _desc.border[0], _desc.border[1], _desc.border[2], _desc.border[3], float(_desc.anisotropy) };
		std::string key( (const char*)small, sizeof(small) );
		key.append( (const char*)floats, sizeof(floats) );

		std::lock_guard<std::mutex> lock(s_samplerMutex);
		Sampler*& sampler = s_samplers[key];

		if (NULL == sampler)
		{
			const VkSampler vk = newSampler(_desc);
			if (VK_NULL_HANDLE == vk)
			{
				s_samplers.erase(key);
				return NULL;
			}
			sampler = new Sampler;
			sampler->sampler = vk;
		}
		sampler->addRef();
		return sampler;
	}

	void destroy(Sampler* _sampler) { if (NULL != _sampler && NULL != s_dev) { _sampler->release(); } }

	// ---- What an empty slot shows

	View* zeroView(bool _storage, Numeric::Enum _numeric, Dim::Enum _dim)
	{
		std::lock_guard<std::mutex> lock(s_dev->zeroMutex);
		View*& view = s_dev->zeroViews[_storage][_numeric][_dim];

		if (NULL == view)
		{
			static const Format::Enum s_formats[2][3] =
			{
				{ Format::RGBA8Unorm, Format::RGBA8Uint, Format::RGBA8Sint },
				{ Format::R32Float,   Format::R32Uint,   Format::R32Sint   }, // what every device can write, and what atomics need
			};
			const bool cube  = Dim::Cube == _dim || Dim::CubeArray == _dim;
			const bool multi = Dim::Tex2DMS == _dim || Dim::Tex2DMSArray == _dim;
			const uint32_t zero[4] = {};
			SubresourceData data[6];
			for (SubresourceData& sd : data) { sd = { zero, 4, 4 }; }

			TextureDesc td;
			td.dim     = Dim::Tex3D == _dim ? Dim::Tex3D : Dim::Tex1D == _dim || Dim::Tex1DArray == _dim ? Dim::Tex1D : Dim::Tex2D;
			td.format  = s_formats[_storage][_numeric];
			td.flags   = (_storage ? TextureFlag::Storage : TextureFlag::Sampled) | (cube ? TextureFlag::Cube : 0) | (multi ? TextureFlag::ColorTarget : 0);
			td.layers  = cube ? 6 : 1;
			td.samples = multi ? 4 : 1; // every device has 4; what it holds is undefined
			td.data    = multi ? NULL : data;

			Texture* texture = createTexture(td);
			ViewDesc vd;
			vd.kind = _storage ? ViewKind::Storage : ViewKind::Sampled;
			vd.dim  = _dim;
			view = createView(texture, vd);
			destroy(texture);
		}
		return view;
	}

	View* zeroTexelView(bool _storage, Numeric::Enum _numeric)
	{
		Buffer* buffer = zeroBuffer();
		std::lock_guard<std::mutex> lock(s_dev->zeroMutex);
		View*& view = s_dev->zeroTexels[_storage][_numeric];

		if (NULL == view)
		{
			static const Format::Enum s_format[] = { Format::R32Float, Format::R32Uint, Format::R32Sint };
			ViewDesc vd;
			vd.kind   = _storage ? ViewKind::Storage : ViewKind::Sampled;
			vd.dim    = Dim::Buffer;
			vd.format = s_format[_numeric];
			vd.size   = 16;
			view = createView(buffer, vd);
		}
		return view;
	}

	Buffer* zeroBuffer()
	{
		std::lock_guard<std::mutex> lock(s_dev->zeroMutex);

		if (NULL == s_dev->zeroBuffer)
		{
			const std::vector<uint8_t> zero(65536);
			BufferDesc bd;
			bd.size = uint32_t(zero.size() );
			bd.use  = ~0u;
			bd.data = zero.data();
			s_dev->zeroBuffer = createBuffer(bd);
		}
		return s_dev->zeroBuffer;
	}

	Sampler* zeroSampler()
	{
		std::lock_guard<std::mutex> lock(s_dev->zeroMutex);

		if (NULL == s_dev->zeroSampler)
		{
			s_dev->zeroSampler = createSampler(SamplerDesc() );
		}
		return s_dev->zeroSampler;
	}

	void destroyZeros()
	{
		Device& dev = *s_dev;
		for (auto& kind : dev.zeroViews)
		{
			for (auto& numeric : kind)
			{
				for (View*& view : numeric) { destroy(view); view = NULL; }
			}
		}
		for (auto& kind : dev.zeroTexels)
		{
			for (View*& view : kind) { destroy(view); view = NULL; }
		}
		destroy(dev.zeroBuffer);
		destroy(dev.zeroSampler);

		for (auto& item : s_samplers) { item.second->release(); }
		s_samplers.clear();
	}

} } } // namespace bgfx::nue::d3d

#endif // BGFX_CONFIG_RENDERER_VULKAN
