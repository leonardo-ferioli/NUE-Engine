/*
 * NUE patch for bgfx: internal side of bgfx/nue_native.h. Included by the renderers after bgfx_p.h.
 */
#ifndef BGFX_NUE_NATIVE_P_H_HEADER_GUARD
#define BGFX_NUE_NATIVE_P_H_HEADER_GUARD

#include "bgfx_p.h"
#include <bgfx/nue_native.h>

#include <vector>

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

	/// Pass times (setPassTimes): the renderer asks, and hands over the frame it read back (`_times` in frame order, gpuNs and startNs filled).
	const uint32_t kMaxPassTimes = 96;
	bool passTimesEnabled();
	void passTimesPublish(const PassTime* _times, uint32_t _num, uint64_t _spanNs);
	void swapChainCreated(uint32_t _width, uint32_t _height, uint32_t _images, uint32_t _presentMode, uint32_t _rotation, uint32_t _usage);
	bool swapChainAttachmentOnly();
	void statsImageCreated(bool _renderTarget, uint32_t _width, uint32_t _height);
	float clampAnisotropy(float _deviceLimit);
	const char* vulkanApplicationName();
	const char* vulkanEngineName();

	/// Swap chain pre-rotation (setVulkanPrerotate). A rotation is an index: 0 none, 1 = 90, 2 = 180, 3 = 270 degrees clockwise (VK_SURFACE_TRANSFORM_ROTATE_*_BIT_KHR).
	bool     prerotateEnabled();
	uint32_t prerotateSimulated();
	void     prerotateReport(uint32_t _rot); //!< the renderer created a swap chain with this rotation

	/// Is gl_VertexIndex (SV_VertexID) or the base vertex read? Then the first vertex of a draw cannot move from the buffer binding to the draw call. True when in doubt.
	bool spirvReadsVertexIndex(const uint32_t* _code, uint32_t _numWords);

	/// Render thread, once per frame: the counters of the frame.
	void statsDraws(const DrawStats& _stats);

	/// A copy of a SPIR-V vertex shader whose entry point turns gl_Position before it returns, in bgfx's clip space (y up; the renderer flips the viewport):
	/// 90: (x, y) -> (y, -x), 180: (-x, -y), 270: (-y, x). False when the module has no vertex entry point or no Position output (the caller keeps the original).
	bool spirvRotatePosition(const uint32_t* _code, uint32_t _numWords, uint32_t _rot, std::vector<uint32_t>& _out);

	/// A rectangle of the logical picture (origin top left) in the swap chain image of `_physWidth` x `_physHeight` that is pre-rotated by `_rot`.
	template<typename Ty>
	inline void rotateRect(uint32_t _rot, Ty _physWidth, Ty _physHeight, Ty& _x, Ty& _y, Ty& _width, Ty& _height)
	{
		const Ty x = _x;
		const Ty y = _y;
		const Ty width  = _width;
		const Ty height = _height;

		switch (_rot)
		{
		case 1:
			_x = _physWidth - (y + height);
			_y = x;
			_width  = height;
			_height = width;
			break;

		case 2:
			_x = _physWidth  - (x + width);
			_y = _physHeight - (y + height);
			break;

		case 3:
			_x = y;
			_y = _physHeight - (x + width);
			_width  = height;
			_height = width;
			break;

		default:
			break;
		}
	}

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
