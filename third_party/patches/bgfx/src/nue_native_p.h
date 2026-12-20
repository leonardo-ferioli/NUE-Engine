/*
 * NUE patch for bgfx: internal side of bgfx/nue_native.h. Included by the renderers after bgfx_p.h.
 */
#ifndef BGFX_NUE_NATIVE_P_H_HEADER_GUARD
#define BGFX_NUE_NATIVE_P_H_HEADER_GUARD

#include "bgfx_p.h"
#include <bgfx/nue_native.h>

namespace bgfx
{
namespace nue
{
	/// Moves the passes scheduled since the last frame into `_frame` (Context::frame, API thread).
	void takePending(PassSlot* _slots, uint32_t* _count, const ViewId* _viewOrder);

	/// Extra Vulkan extension names added with addVulkanExtension; returns how many were written (at most _capacity).
	uint32_t extraVulkanExtensions(bool _deviceLevel, const char** _out, uint32_t _capacity);

	/// Vulkan renderer: render pass flags of the patch, in the bits BGFX_CLEAR_* leaves free. An attachment that is not cleared is not loaded either (its content is
	/// undefined at the start of the pass). The renderer sets them itself, for the first pass of a frame on a swap chain; flags that come from a view are masked off.
	constexpr uint16_t kLoadDontCareColor        = UINT16_C(0x2000);
	constexpr uint16_t kLoadDontCareDepthStencil = UINT16_C(0x4000);
	static_assert(0 == ( (kLoadDontCareColor | kLoadDontCareDepthStencil)
		& (BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH | BGFX_CLEAR_STENCIL | BGFX_CLEAR_DISCARD_MASK | BGFX_CLEAR_COLOR_USE_PALETTE) ), "bgfx took the bits of the patch's render pass flags");

	/// Vulkan renderer: a render pass was begun / the frame was submitted (render thread). `_flags`: what the render pass was made with (BGFX_CLEAR_* and the two above).
	void statsPassBegin(uint16_t _framebuffer, uint32_t _width, uint32_t _height, bool _hasColor, bool _hasDepth, bool _hasStencil, uint16_t _flags);
	void statsFrameEnd();

	/// True when a pass is due before the view at position `_nextOrder` (UINT32_MAX: end of the frame): lets a renderer close what it has open only when needed.
	template<typename FrameT>
	inline bool hasDuePass(const FrameT* _frame, uint32_t _nextOrder)
	{
		for (uint32_t ii = 0; ii < _frame->m_nueNumPasses; ++ii)
		{
			const PassSlot& slot = _frame->m_nuePasses[ii];

			if (NULL != slot.fn
			&&  slot.order < _nextOrder)
			{
				return true;
			}
		}

		return false;
	}

	/// Runs, in view order, the passes of `_frame` that are due before the view at position `_nextOrder` (UINT32_MAX: end of the frame).
	/// `_base` carries what the renderer knows; frameIndex is set here. Returns true when at least one pass ran.
	template<typename FrameT>
	inline bool runDuePasses(FrameT* _frame, uint32_t _nextOrder, const NativePassInfo& _base, uint32_t _frameIndex)
	{
		bool ran = false;

		for (;;)
		{
			uint32_t best      = UINT32_MAX;
			uint32_t bestOrder = UINT32_MAX;

			for (uint32_t ii = 0; ii < _frame->m_nueNumPasses; ++ii)
			{
				const PassSlot& slot = _frame->m_nuePasses[ii];

				if (NULL == slot.fn)
				{
					continue;
				}

				const uint32_t order = slot.order;

				if (order < _nextOrder
				&&  order < bestOrder)
				{
					best      = ii;
					bestOrder = order;
				}
			}

			if (UINT32_MAX == best)
			{
				break;
			}

			const PassSlot slot = _frame->m_nuePasses[best];
			_frame->m_nuePasses[best].fn = NULL;

			NativePassInfo info = _base;
			info.frameIndex = _frameIndex;
			slot.fn(slot.user, &info);
			ran = true;
		}

		return ran;
	}

} // namespace nue
} // namespace bgfx

#endif // BGFX_NUE_NATIVE_P_H_HEADER_GUARD
