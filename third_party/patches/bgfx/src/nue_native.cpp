/*
 * NUE patch for bgfx: bgfx/nue_native.h (see there). The renderers call into this file through nue_native_p.h.
 */
#include "bgfx_p.h"
#include "nue_native_p.h"

#include <string>
#include <vector>

namespace bgfx
{
#if BGFX_CONFIG_RENDERER_DIRECT3D11
	namespace d3d11 { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif
#if BGFX_CONFIG_RENDERER_DIRECT3D12
	namespace d3d12 { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif
#if BGFX_CONFIG_RENDERER_VULKAN
	namespace vk { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif
#if BGFX_CONFIG_RENDERER_METAL
	namespace mtl { bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info); }
#endif

namespace nue
{
	namespace
	{
		bx::Mutex s_mutex;
		PassSlot  s_pending[kMaxNativePasses];
		uint32_t  s_numPending = 0;

		std::vector<std::string>& extensions(bool _deviceLevel)
		{
			static std::vector<std::string> instance;
			static std::vector<std::string> device;
			return _deviceLevel ? device : instance;
		}
	}

	bool scheduleNativePass(ViewId _afterView, NativePassFn _fn, void* _userData)
	{
		if (NULL == _fn
		||  _afterView >= BGFX_CONFIG_MAX_VIEWS)
		{
			return false;
		}

		bx::MutexScope scope(s_mutex);

		if (s_numPending >= kMaxNativePasses)
		{
			return false;
		}

		s_pending[s_numPending++] = { _afterView, 0, _fn, _userData };
		return true;
	}

	void takePending(PassSlot* _slots, uint32_t* _count, const ViewId* _viewOrder)
	{
		bx::MutexScope scope(s_mutex);
		*_count = s_numPending;

		for (uint32_t ii = 0; ii < s_numPending; ++ii)
		{
			_slots[ii]       = s_pending[ii];
			_slots[ii].order = _viewOrder[s_pending[ii].afterView];
		}

		s_numPending = 0;
	}

	bool getNativeTextureInfo(TextureHandle _handle, NativeTextureInfo* _info)
	{
		if (NULL == _info
		||  !isValid(_handle) )
		{
			return false;
		}

		bx::memSet(_info, 0, sizeof(*_info) );

		switch (getRendererType() )
		{
#if BGFX_CONFIG_RENDERER_DIRECT3D11
		case RendererType::Direct3D11: return d3d11::nueTextureInfo(_handle, _info);
#endif
#if BGFX_CONFIG_RENDERER_DIRECT3D12
		case RendererType::Direct3D12: return d3d12::nueTextureInfo(_handle, _info);
#endif
#if BGFX_CONFIG_RENDERER_VULKAN
		case RendererType::Vulkan:     return vk::nueTextureInfo(_handle, _info);
#endif
#if BGFX_CONFIG_RENDERER_METAL
		case RendererType::Metal:      return mtl::nueTextureInfo(_handle, _info);
#endif
		default: break;
		}

		return false;
	}

	void addVulkanExtension(const char* _name, bool _deviceLevel)
	{
		if (NULL == _name
		||  '\0' == _name[0])
		{
			return;
		}

		bx::MutexScope scope(s_mutex);
		std::vector<std::string>& list = extensions(_deviceLevel);

		for (const std::string& name : list)
		{
			if (name == _name)
			{
				return;
			}
		}

		list.push_back(_name);
	}

	uint32_t extraVulkanExtensions(bool _deviceLevel, const char** _out, uint32_t _capacity)
	{
		bx::MutexScope scope(s_mutex);
		const std::vector<std::string>& list = extensions(_deviceLevel);
		uint32_t count = 0;

		for (const std::string& name : list)
		{
			if (count >= _capacity)
			{
				break;
			}

			_out[count++] = name.c_str();
		}

		return count;
	}

} // namespace nue
} // namespace bgfx
