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

namespace bgfx
{
namespace nue
{
	namespace
	{
		bx::Mutex s_statsMutex;
		PassStats s_statsCurrent = {};
		PassStats s_statsLast    = {};
		uint16_t  s_lastFramebuffer = UINT16_MAX - 1;
	}

	void statsPassBegin(uint16_t _framebuffer, uint32_t _width, uint32_t _height, bool _hasColor, bool _hasDepth, bool _hasStencil, uint16_t _flags)
	{
		bx::MutexScope scope(s_statsMutex);
		PassStats& s = s_statsCurrent;
		++s.passes;
		s.sameTarget += _framebuffer == s_lastFramebuffer ? 1 : 0;
		s_lastFramebuffer = _framebuffer;

		if (_hasColor)
		{
			if (0 != (_flags & BGFX_CLEAR_COLOR) )
			{
				++s.colorCleared;
			}
			else if (0 == (_flags & kLoadDontCareColor) )
			{
				++s.colorLoaded;
			}
		}

		const bool loadDepthStencil = 0 == (_flags & kLoadDontCareDepthStencil);

		if (_hasDepth)
		{
			if (0 != (_flags & BGFX_CLEAR_DEPTH) )
			{
				++s.depthCleared;

				// the depth is cleared and the stencil of the same buffer is not: the buffer is read all the same
				s.stencilLoaded += (_hasStencil && loadDepthStencil && 0 == (_flags & BGFX_CLEAR_STENCIL) ) ? 1 : 0;
			}
			else if (loadDepthStencil)
			{
				++s.depthLoaded;
			}

			s.depthStored += 0 != (_flags & BGFX_CLEAR_DISCARD_DEPTH) ? 0 : 1;
		}

		s.pixels += (_width * _height) / 1000;
	}

	void statsFrameEnd()
	{
		bx::MutexScope scope(s_statsMutex);
		s_statsLast    = s_statsCurrent;
		s_statsCurrent = {};
		s_lastFramebuffer = UINT16_MAX - 1;
	}

	bool getPassStats(PassStats* _stats)
	{
		if (NULL == _stats)
		{
			return false;
		}

		bx::MutexScope scope(s_statsMutex);
		*_stats = s_statsLast;
		return true;
	}

} // namespace nue
} // namespace bgfx
