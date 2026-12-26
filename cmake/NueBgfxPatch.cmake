# The small patch of bgfx that the graphics module needs (docs/GFX.md "Native access and the bgfx patch"): native passes (recording into the command list of
# Direct3D 11 / 12 and Vulkan), the native object behind a texture, extra Vulkan extensions. bgfx has no public API for any of it.
#
# bgfx is a git submodule of bgfx.cmake that we do not fork, so the patch is applied to the checkout at configure time:
#   * new files are copied from third_party/patches/bgfx (include/bgfx/nue_native.h, src/nue_native_p.h, src/nue_native.cpp),
#   * existing files get single-line anchored insertions (every anchor must occur exactly once or configuring stops), each carrying a "NUE-PATCH:<id>" marker, so
#     running it again changes nothing and a bgfx update that moves an anchor fails loudly instead of silently dropping the feature.
# The submodule shows as modified in `git status`; that is expected. To remove the patch: git -C third_party/bgfx.cmake/bgfx checkout . && git clean -fd.
# After a change of this script nothing has to be done by hand: the next configure puts the original files back and applies the new edits (see _nue_bgfx_pristine).

function(_nue_bgfx_edit FILE ID MODE ANCHOR TEXT)
    file(READ "${FILE}" _content)
    string(REGEX MATCH "NUE-PATCH:${ID}([^A-Za-z0-9-]|$)" _done "${_content}")     # the whole id: "vk-x" is not applied because "vk-x-y" is
    if(NOT _done STREQUAL "")
        return()
    endif()
    string(FIND "${_content}" "${ANCHOR}" _pos)
    if(_pos EQUAL -1)
        message(FATAL_ERROR "bgfx patch '${ID}': anchor not found in ${FILE}: ${ANCHOR}\n(bgfx was updated? adapt cmake/NueBgfxPatch.cmake)")
    endif()
    string(REPLACE "${ANCHOR}" "" _without "${_content}")
    string(LENGTH "${_content}" _len_all)
    string(LENGTH "${_without}" _len_without)
    string(LENGTH "${ANCHOR}" _len_anchor)
    math(EXPR _count "(${_len_all} - ${_len_without}) / ${_len_anchor}")
    if(NOT _count EQUAL 1)
        message(FATAL_ERROR "bgfx patch '${ID}': the anchor occurs ${_count} times in ${FILE}: ${ANCHOR}")
    endif()
    string(SUBSTRING "${_content}" 0 ${_pos} _head)
    math(EXPR _tail_start "${_pos} + ${_len_anchor}")
    string(SUBSTRING "${_content}" ${_tail_start} -1 _tail)
    if(MODE STREQUAL "BEFORE")
        set(_new "${_head}${TEXT}${ANCHOR}${_tail}")
    elseif(MODE STREQUAL "AFTER")
        set(_new "${_head}${ANCHOR}${TEXT}${_tail}")
    elseif(MODE STREQUAL "REPLACE")
        set(_new "${_head}${TEXT}${_tail}")
    else()
        message(FATAL_ERROR "bgfx patch: unknown mode ${MODE}")
    endif()
    file(WRITE "${FILE}" "${_new}")
    message(STATUS "bgfx patch: ${ID} applied to ${FILE}")
endfunction()

# Every occurrence of ANCHOR (there must be exactly COUNT of them) is replaced by TEXT, which carries the marker.
function(_nue_bgfx_edit_all FILE ID COUNT ANCHOR TEXT)
    file(READ "${FILE}" _content)
    string(REGEX MATCH "NUE-PATCH:${ID}([^A-Za-z0-9-]|$)" _done "${_content}")     # the whole id: "vk-x" is not applied because "vk-x-y" is
    if(NOT _done STREQUAL "")
        return()
    endif()
    string(REPLACE "${ANCHOR}" "" _without "${_content}")
    string(LENGTH "${_content}" _len_all)
    string(LENGTH "${_without}" _len_without)
    string(LENGTH "${ANCHOR}" _len_anchor)
    math(EXPR _count "(${_len_all} - ${_len_without}) / ${_len_anchor}")
    if(NOT _count EQUAL ${COUNT})
        message(FATAL_ERROR "bgfx patch '${ID}': the anchor occurs ${_count} times in ${FILE}, ${COUNT} expected: ${ANCHOR}\n(bgfx was updated? adapt cmake/NueBgfxPatch.cmake)")
    endif()
    string(REPLACE "${ANCHOR}" "${TEXT}" _new "${_content}")
    file(WRITE "${FILE}" "${_new}")
    message(STATUS "bgfx patch: ${ID} applied to ${FILE} (${COUNT} places)")
endfunction()

# A changed patch script must not meet sources patched by an older one (the markers would make every changed edit look applied). So the files the script edits
# are kept pristine next to themselves (<file>.nue-orig, refreshed whenever the file is seen without markers: a fresh checkout, a bgfx update), the script's hash
# is kept in src/nue_patch.stamp, and when the hash differs the pristine files come back before the edits are applied again.
function(_nue_bgfx_pristine BGFX_DIR STALE)
    foreach(_name IN LISTS ARGN)
        set(_file "${BGFX_DIR}/src/${_name}")
        set(_orig "${_file}.nue-orig")
        file(READ "${_file}" _content)
        string(FIND "${_content}" "NUE-PATCH:" _patched)
        if(_patched EQUAL -1)
            file(COPY_FILE "${_file}" "${_orig}" ONLY_IF_DIFFERENT)
        elseif(STALE)
            if(EXISTS "${_orig}")
                file(COPY_FILE "${_orig}" "${_file}")
            else()
                # patched by a script from before the pristine copies: only git has the original
                execute_process(COMMAND git -C "${BGFX_DIR}" checkout -- "src/${_name}" RESULT_VARIABLE _rc OUTPUT_QUIET ERROR_QUIET)
                file(READ "${_file}" _content)
                string(FIND "${_content}" "NUE-PATCH:" _patched)
                if(NOT _rc EQUAL 0 OR NOT _patched EQUAL -1)
                    message(FATAL_ERROR "bgfx patch: ${_file} carries an older version of the patch and its original could not be restored.\n"
                                        "Restore the bgfx sources (git -C ${BGFX_DIR} checkout . && git -C ${BGFX_DIR} clean -fd) and configure again.")
                endif()
                file(COPY_FILE "${_file}" "${_orig}" ONLY_IF_DIFFERENT)
            endif()
            message(STATUS "bgfx patch: ${_name} restored (the patch changed)")
        endif()
    endforeach()
endfunction()

function(nue_bgfx_apply_patch BGFX_DIR PATCH_DIR)
    set(_src "${BGFX_DIR}/src")
    file(SHA256 "${CMAKE_CURRENT_FUNCTION_LIST_FILE}" _want)
    set(_have "")
    if(EXISTS "${_src}/nue_patch.stamp")
        file(READ "${_src}/nue_patch.stamp" _have)
        string(STRIP "${_have}" _have)
    endif()
    set(_stale FALSE)
    if(NOT _have STREQUAL _want)
        set(_stale TRUE)
    endif()
    _nue_bgfx_pristine("${BGFX_DIR}" ${_stale} bgfx_p.h bgfx.cpp renderer_d3d12.cpp renderer_d3d11.cpp renderer_vk.h renderer_vk.cpp renderer_mtl.cpp)
    # ---- new files
    file(COPY "${PATCH_DIR}/include/bgfx/nue_native.h" DESTINATION "${BGFX_DIR}/include/bgfx")
    file(COPY "${PATCH_DIR}/src/nue_native_p.h" "${PATCH_DIR}/src/nue_native.cpp" "${PATCH_DIR}/src/nue_vk_draw.h" DESTINATION "${_src}")

    # ---- core: the frame carries the passes scheduled before bgfx::frame
    _nue_bgfx_edit("${_src}/bgfx_p.h" p-include AFTER "#include <bgfx/bgfx.h>" [=[

#include <bgfx/nue_native.h> // NUE-PATCH:p-include]=])
    _nue_bgfx_edit("${_src}/bgfx_p.h" frame-fields AFTER "ViewId m_viewOrder[BGFX_CONFIG_MAX_VIEWS+1]; //!< Inverse of m_viewRemap." [=[

		nue::PassSlot m_nuePasses[nue::kMaxNativePasses]; // NUE-PATCH:frame-fields
		uint32_t      m_nueNumPasses;]=])
    _nue_bgfx_edit("${_src}/bgfx_p.h" frame-start AFTER "			m_numBlitRepack  = 0;" [=[

			m_nueNumPasses   = 0; // NUE-PATCH:frame-start]=])
    _nue_bgfx_edit("${_src}/bgfx.cpp" include AFTER "#include \"bgfx_p.h\"" [=[

#include "nue_native_p.h" // NUE-PATCH:include]=])
    _nue_bgfx_edit("${_src}/bgfx.cpp" take BEFORE "		m_submit->m_capture = 0 != (_flags & BGFX_FRAME_DEBUG_CAPTURE);" [=[
		nue::takePending(m_submit->m_nuePasses, &m_submit->m_nueNumPasses, m_viewOrder); // NUE-PATCH:take
]=])

    # ---- core: the render thread reads nothing of the API thread's frame buffer and texture tables. Frame::sort clipped the views with them, but it runs after bgfx::frame has returned:
    # a frame buffer destroyed in that frame has given its handle back by then and the entry may be the next one's, half written (docs/GFX.md "The bgfx patch").
    _nue_bgfx_edit("${_src}/bgfx.cpp" view-clip-function REPLACE [=[	void Frame::sort()
	{
		BGFX_PROFILER_SCOPE("bgfx/Sort", kColorSubmit);

		for (uint32_t ii = 0, num = m_numUsedViews; ii < num; ++ii)
		{
			View& view = m_view[ii];
			Rect rect(0, 0, uint16_t(m_mainSwapChain.width), uint16_t(m_mainSwapChain.height) );

			if (isValid(view.m_fbh) )
			{
				const FrameBufferRef& fbr = s_ctx->m_frameBufferRef[view.m_fbh.idx];
				const BackbufferRatio::Enum bbRatio = fbr.m_window
					? BackbufferRatio::Count
					: BackbufferRatio::Enum(s_ctx->m_textureRef[fbr.un.m_th[0].idx].m_bbRatio)
					;

				if (BackbufferRatio::Count != bbRatio)
				{
					getTextureSizeFromRatio(bbRatio, rect.m_width, rect.m_height);
				}
				else
				{
					rect.m_width  = fbr.m_width;
					rect.m_height = fbr.m_height;
				}
			}

			view.m_clippedRect = view.m_rect;
			view.m_clippedRect.intersect(rect);

			if (!view.m_scissor.isZero() )
			{
				view.m_scissor.intersect(rect);
			}
		}

]=] [=[	/// NUE-PATCH:view-clip-function: clips a view to its target, on the API thread (Context::swap). Was the beginning of Frame::sort, on the render thread.
	static void nueClipView(View& _view, const SwapChain& _mainSwapChain)
	{
		Rect rect(0, 0, uint16_t(_mainSwapChain.width), uint16_t(_mainSwapChain.height) );

		if (isValid(_view.m_fbh) )
		{
			const FrameBufferRef& fbr = s_ctx->m_frameBufferRef[_view.m_fbh.idx];
			const BackbufferRatio::Enum bbRatio = fbr.m_window
				? BackbufferRatio::Count
				: BackbufferRatio::Enum(s_ctx->m_textureRef[fbr.un.m_th[0].idx].m_bbRatio)
				;

			if (BackbufferRatio::Count != bbRatio)
			{
				getTextureSizeFromRatio(bbRatio, rect.m_width, rect.m_height);
			}
			else
			{
				rect.m_width  = fbr.m_width;
				rect.m_height = fbr.m_height;
			}
		}

		_view.m_clippedRect = _view.m_rect;
		_view.m_clippedRect.intersect(rect);

		if (!_view.m_scissor.isZero() )
		{
			_view.m_scissor.intersect(rect);
		}
	}

	void Frame::sort()
	{
		BGFX_PROFILER_SCOPE("bgfx/Sort", kColorSubmit);

]=])
    _nue_bgfx_edit("${_src}/bgfx.cpp" view-clip AFTER [=[					&& !m_frameBufferHandle.isValid(view.m_fbh.idx) )
					{
						view.m_fbh = BGFX_INVALID_HANDLE;
					}
]=] [=[
					nueClipView(view, m_submit->m_mainSwapChain); // NUE-PATCH:view-clip
]=])
    _nue_bgfx_edit("${_src}/bgfx_p.h" debug-text-flags-field AFTER "		uint32_t      m_nueNumPasses;" [=[

		uint32_t      m_nueDebugTextFlags; // NUE-PATCH:debug-text-flags-field: of the surface the debug text is drawn on]=])
    _nue_bgfx_edit("${_src}/bgfx.cpp" debug-text-flags-take AFTER "		m_submit->m_debugTextScale   = m_debugTextScale;" [=[

		m_submit->m_nueDebugTextFlags = isValid(m_debugFrameBuffer) && m_frameBufferHandle.isValid(m_debugFrameBuffer.idx) // NUE-PATCH:debug-text-flags-take
			? m_frameBufferRef[m_debugFrameBuffer.idx].m_swapChain.flags
			: m_submit->m_reset
			;]=])
    _nue_bgfx_edit("${_src}/bgfx.cpp" debug-text-flags REPLACE [=[		const uint32_t surfaceFlags = isValid(_handle)
			? s_ctx->m_frameBufferRef[_handle.idx].m_swapChain.flags
			: s_ctx->m_init.reset
			;
]=] [=[		const uint32_t surfaceFlags = s_ctx->m_render->m_nueDebugTextFlags; // NUE-PATCH:debug-text-flags: on the render thread, where the table may hold the next frame buffer
]=])

    # ---- Direct3D 12
    set(_f "${_src}/renderer_d3d12.cpp")
    _nue_bgfx_edit("${_f}" d3d12-include AFTER "#	include \"video_d3d12.h\"" [=[

#	include "nue_native_p.h" // NUE-PATCH:d3d12-include]=])
    _nue_bgfx_edit("${_f}" d3d12-texture AFTER "	static RendererContextD3D12* s_renderD3D12;" [=[


	// NUE-PATCH:d3d12-texture
	bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info)
	{
		if (NULL == s_renderD3D12)
		{
			return false;
		}

		const TextureD3D12& texture = s_renderD3D12->m_textures[_handle.idx];

		if (NULL == texture.m_ptr)
		{
			return false;
		}

		_info->resource = uint64_t(uintptr_t(texture.m_ptr) );
		_info->format   = uint32_t(s_textureFormat[texture.m_textureFormat].m_fmt);
		_info->state    = uint32_t(texture.m_state);
		_info->width    = texture.m_width;
		_info->height   = texture.m_height;
		return true;
	}]=])
    _nue_bgfx_edit("${_f}" d3d12-view BEFORE "					view = key.m_view;" [=[
					{ // NUE-PATCH:d3d12-view
						nue::NativePassInfo nueInfo = {};
						nueInfo.type        = RendererType::Direct3D12;
						nueInfo.device      = m_device;
						nueInfo.commandList = m_commandList;
						nueInfo.queue       = m_cmd.m_commandQueue;

						if (nue::runDuePasses(_render, _render->m_viewOrder[key.m_view], nueInfo, uint32_t(_render->m_frameNum) ) )
						{
							commandListChanged = true; // root signature, heaps and pipeline state are set again before the next draw
						}
					}

]=])
    _nue_bgfx_edit("${_f}" d3d12-end BEFORE "			submitBlit(bs, BGFX_CONFIG_MAX_VIEWS);" [=[
			{ // NUE-PATCH:d3d12-end
				nue::NativePassInfo nueInfo = {};
				nueInfo.type        = RendererType::Direct3D12;
				nueInfo.device      = m_device;
				nueInfo.commandList = m_commandList;
				nueInfo.queue       = m_cmd.m_commandQueue;
				nue::runDuePasses(_render, UINT32_MAX, nueInfo, uint32_t(_render->m_frameNum) );
			}

]=])

    # ---- Direct3D 11
    set(_f "${_src}/renderer_d3d11.cpp")
    _nue_bgfx_edit("${_f}" d3d11-include AFTER "#	include \"video_d3d11.h\"" [=[

#	include "nue_native_p.h" // NUE-PATCH:d3d11-include]=])
    _nue_bgfx_edit("${_f}" d3d11-texture AFTER "	static RendererContextD3D11* s_renderD3D11;" [=[


	// NUE-PATCH:d3d11-texture
	bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info)
	{
		if (NULL == s_renderD3D11)
		{
			return false;
		}

		const TextureD3D11& texture = s_renderD3D11->m_textures[_handle.idx];

		if (NULL == texture.m_ptr)
		{
			return false;
		}

		_info->resource = uint64_t(uintptr_t(texture.m_ptr) );
		_info->format   = uint32_t(s_textureFormat[texture.m_textureFormat].m_fmt);
		_info->state    = 0;
		_info->width    = texture.m_width;
		_info->height   = texture.m_height;
		return true;
	}]=])
    _nue_bgfx_edit("${_f}" d3d11-view BEFORE "					view = key.m_view;" [=[
					{ // NUE-PATCH:d3d11-view
						nue::NativePassInfo nueInfo = {};
						nueInfo.type        = RendererType::Direct3D11;
						nueInfo.device      = m_device;
						nueInfo.commandList = m_deviceCtx;

						if (nue::runDuePasses(_render, _render->m_viewOrder[key.m_view], nueInfo, uint32_t(_render->m_frameNum) ) )
						{
							// the pass may have changed any binding: render target, viewport, topology, shaders and compute state are set again
							fbh.idx = BGFX_CONFIG_MAX_FRAME_BUFFERS;
							prim    = s_primInfo[Topology::Count];
							invalidateCompute();
						}
					}

]=])
    _nue_bgfx_edit("${_f}" d3d11-end BEFORE "			submitBlit(bs, BGFX_CONFIG_MAX_VIEWS);" [=[
			{ // NUE-PATCH:d3d11-end
				nue::NativePassInfo nueInfo = {};
				nueInfo.type        = RendererType::Direct3D11;
				nueInfo.device      = m_device;
				nueInfo.commandList = m_deviceCtx;
				nue::runDuePasses(_render, UINT32_MAX, nueInfo, uint32_t(_render->m_frameNum) );
			}

]=])

    # ---- Vulkan
    set(_f "${_src}/renderer_vk.cpp")
    _nue_bgfx_edit("${_f}" vk-include AFTER "#	include \"video_vk.h\"" [=[

#	include "nue_native_p.h" // NUE-PATCH:vk-include]=])
    _nue_bgfx_edit("${_f}" vk-texture AFTER "	static RendererContextVK* s_renderVK;" [=[


	// NUE-PATCH:vk-texture
	bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info)
	{
		if (NULL == s_renderVK)
		{
			return false;
		}

		const TextureVK& texture = s_renderVK->m_textures[_handle.idx];

		if (VK_NULL_HANDLE == texture.m_textureImage)
		{
			return false;
		}

		_info->resource = 0;
		bx::memCopy(&_info->resource, &texture.m_textureImage, sizeof(VkImage) ); // a pointer on 64-bit targets, a uint64_t on 32-bit ones
		_info->format   = uint32_t(texture.m_format);
		_info->state    = uint32_t(texture.m_currentImageLayout);
		_info->width    = texture.m_width;
		_info->height   = texture.m_height;
		return true;
	}]=])
    _nue_bgfx_edit("${_f}" vk-view BEFORE "					view = key.m_view;" [=[
					{ // NUE-PATCH:vk-view
						const uint32_t nueNextOrder = _render->m_viewOrder[key.m_view];

						if (nue::hasDuePass(_render, nueNextOrder) )
						{
							if (beginRenderPass)
							{
								vkCmdEndRenderPass(m_commandBuffer); // the SDKs record compute work: no render pass may be open
								beginRenderPass = false;
							}

							nue::NativePassInfo nueInfo = {};
							nueInfo.type             = RendererType::Vulkan;
							nueInfo.device           = (void*)m_device;
							nueInfo.commandList      = (void*)m_commandBuffer;
							nueInfo.queue            = (void*)m_globalQueue;
							nueInfo.vkInstance       = (void*)m_instance;
							nueInfo.vkPhysicalDevice = (void*)m_physicalDevice;
							nueInfo.vkQueueFamily    = m_globalQueueFamily;
							nue::runDuePasses(_render, nueNextOrder, nueInfo, m_cmd.m_currentFrameInFlight);

							currentPipeline      = VK_NULL_HANDLE;
							currentDescriptorSet = VK_NULL_HANDLE;
							currentBindHash      = 0;
						}
					}

]=])
    _nue_bgfx_edit("${_f}" vk-end BEFORE "			submitBlit(bs, BGFX_CONFIG_MAX_VIEWS);" [=[
			if (nue::hasDuePass(_render, UINT32_MAX) )
			{ // NUE-PATCH:vk-end
				nue::NativePassInfo nueInfo = {};
				nueInfo.type             = RendererType::Vulkan;
				nueInfo.device           = (void*)m_device;
				nueInfo.commandList      = (void*)m_commandBuffer;
				nueInfo.queue            = (void*)m_globalQueue;
				nueInfo.vkInstance       = (void*)m_instance;
				nueInfo.vkPhysicalDevice = (void*)m_physicalDevice;
				nueInfo.vkQueueFamily    = m_globalQueueFamily;
				nue::runDuePasses(_render, UINT32_MAX, nueInfo, m_cmd.m_currentFrameInFlight);
			}

]=])
    # ---- Metal (macOS, iOS): metal-cpp objects; NOT compiled or run on the machine that wrote this, see docs/GFX.md
    set(_f "${_src}/renderer_mtl.cpp")
    _nue_bgfx_edit("${_f}" mtl-include AFTER "#include \"video_mtl.h\"" [=[

#include "nue_native_p.h" // NUE-PATCH:mtl-include]=])
    _nue_bgfx_edit("${_f}" mtl-texture BEFORE "	uint32_t ChunkedScratchBufferMtl::currentFrameInFlight() const" [=[
	// NUE-PATCH:mtl-texture: resource = MTL::Texture* (an id<MTLTexture>), format = MTLPixelFormat, state = MTLTextureUsage bits (ShaderRead, ShaderWrite, RenderTarget...)
	bool nueTextureInfo(TextureHandle _handle, nue::NativeTextureInfo* _info)
	{
		if (NULL == s_renderMtl)
		{
			return false;
		}

		const TextureMtl& texture = s_renderMtl->m_textures[_handle.idx];

		if (NULL == texture.m_ptr)
		{
			return false;
		}

		_info->resource = uint64_t(uintptr_t(texture.m_ptr) );
		_info->format   = uint32_t(texture.m_ptr->pixelFormat() );
		_info->state    = uint32_t(texture.m_ptr->usage() );
		_info->width    = texture.m_width;
		_info->height   = texture.m_height;
		return true;
	}

]=])
    _nue_bgfx_edit("${_f}" mtl-view AFTER "					submitBlit(bs, view);" [=[


					{ // NUE-PATCH:mtl-view
						const uint32_t nueNextOrder = _render->m_viewOrder[key.m_view];

						if (viewChanged
						&&  nue::hasDuePass(_render, nueNextOrder) )
						{
							endEncoding(); // MetalFX and friends encode into the command buffer themselves: no encoder may be open

							if (NULL == m_commandBuffer)
							{
								m_commandBuffer = m_cmd.alloc();
							}

							nue::NativePassInfo nueInfo = {};
							nueInfo.type        = RendererType::Metal;
							nueInfo.device      = m_device;
							nueInfo.commandList = m_commandBuffer;
							nueInfo.queue       = m_cmd.m_commandQueue;
							nue::runDuePasses(_render, nueNextOrder, nueInfo, uint32_t(_render->m_frameNum) );
						}
					}]=])
    _nue_bgfx_edit("${_f}" mtl-end BEFORE "			submitBlit(bs, BGFX_CONFIG_MAX_VIEWS);" [=[
			if (nue::hasDuePass(_render, UINT32_MAX) )
			{ // NUE-PATCH:mtl-end
				endEncoding();

				if (NULL == m_commandBuffer)
				{
					m_commandBuffer = m_cmd.alloc();
				}

				nue::NativePassInfo nueInfo = {};
				nueInfo.type        = RendererType::Metal;
				nueInfo.device      = m_device;
				nueInfo.commandList = m_commandBuffer;
				nueInfo.queue       = m_cmd.m_commandQueue;
				nue::runDuePasses(_render, UINT32_MAX, nueInfo, uint32_t(_render->m_frameNum) );
			}

]=])

    set(_f "${_src}/renderer_vk.cpp")
    _nue_bgfx_edit("${_f}" vk-stats-begin AFTER "							beginRenderPass = true;" [=[


							{ // NUE-PATCH:vk-stats-begin
								const VkImageAspectFlags nueAspect = NULL == fb.m_nwh
									? (isValid(fb.m_depth) ? m_textures[fb.m_depth.idx].m_aspectFlags : 0)
									: fb.m_swapChain.m_depthStencilAspect
									;
								nue::statsPassBegin(uint16_t(fbh.idx), rpbi.renderArea.extent.width, rpbi.renderArea.extent.height, 0 != numMrt
									, 0 != (nueAspect & VK_IMAGE_ASPECT_DEPTH_BIT), 0 != (nueAspect & VK_IMAGE_ASPECT_STENCIL_BIT), nuePassFlags);
							}]=])
    _nue_bgfx_edit("${_f}" vk-stats-end BEFORE "			submitBlit(bs, BGFX_CONFIG_MAX_VIEWS);" [=[
			nue::statsFrameEnd(); // NUE-PATCH:vk-stats-end

]=])
    # Vulkan pass merging for tile based GPUs (Mali, Adreno): a view whose rectangle differs but whose framebuffer is the same no longer ends the render pass (the pass is begun
    # over the whole framebuffer, the view rectangle stays viewport + scissor, partial clears become clear quads), and BGFX_CLEAR_DISCARD_DEPTH / _STENCIL set on a later view of the
    # same pass applies to the whole pass (the depth is not written back). Nothing is dropped from the picture: loads, clears and stores keep their meaning.
    _nue_bgfx_edit("${_f}" vk-rect-merge-break REPLACE "					|| !renderView->m_rect.isEqual(viewState.m_rect)" [=[					|| false // NUE-PATCH:vk-rect-merge-break: a view rectangle change continues the pass]=])
    _nue_bgfx_edit("${_f}" vk-pass-merge BEFORE "							rpbi.clearValueCount = mrt;" [=[
							bool     nuePartialClear = false;
							uint16_t nuePassFlags    = clr.m_flags;

							{ // NUE-PATCH:vk-pass-merge
								uint16_t nueFlags = clr.m_flags & ~(nue::kLoadDontCareColor | nue::kLoadDontCareDepthStencil);

								// The views after this one that stay in this pass (same framebuffer; no blit, compute or native pass in between; with the profiler on every view
								// is a pass of its own): depth that one of them says the pass does not need to keep is not written back. For a swap chain the search goes on
								// to the end of the frame: is there another pass on it?
								const bool nueSwapChain = NULL != fb.m_nwh;
								bool nueRun   = !profiler.m_enabled;
								bool nueLater = false;
								SortKey nueKey;

								for (int32_t jj = item; jj < numItems; ++jj)
								{
									const bool nueCompute = nueKey.decode(_render->m_sortKeys[jj], _render->m_viewRemap);
									const ViewId nueView = nueKey.m_view;

									if (nueView == view)
									{
										continue;
									}

									const View& nueViewData = _render->view(nueView);
									const bool nueSameFb = nueViewData.m_fbh.idx == renderView->m_fbh.idx;

									if (nueRun)
									{
										if (!nueCompute
										&&  nueSameFb
										&&  !bs.hasItem(nueView)
										&&  !nue::hasDuePass(_render, _render->m_viewOrder[nueView]) )
										{
											nueFlags |= nueViewData.m_clear.m_flags & (BGFX_CLEAR_DISCARD_DEPTH | BGFX_CLEAR_DISCARD_STENCIL);
											continue;
										}

										nueRun = false;
									}

									if (!nueSwapChain)
									{
										break;
									}

									if (!nueCompute
									&&  nueSameFb)
									{
										nueLater = true;
										break;
									}
								}

								// A swap chain (the window): its image comes back from the present in an undefined layout, so there is no picture to load in the first pass of
								// the frame, and nothing can read the depth the swap chain owns after the last pass of the frame. The first pass loads nothing it does not
								// clear, the last one does not write the depth back: on a tile based GPU each of those is a full read or write of the window's pixels.
								// Between two passes of one frame the depth is kept as before.
								uint16_t nueLoad = 0;

								if (nueSwapChain)
								{
									const bool nueOwnDepth = !isValid(fb.m_swapChain.m_desc.depth);
									const uint32_t nueIdx  = isValid(fbh) ? fbh.idx : BGFX_CONFIG_MAX_FRAME_BUFFERS;

									if (!nueSwapChainSeen[nueIdx])
									{
										nueSwapChainSeen[nueIdx] = true;
										nueLoad = nue::kLoadDontCareColor | (nueOwnDepth ? nue::kLoadDontCareDepthStencil : 0);
									}

									if (!nueLater
									&&  nueOwnDepth)
									{
										nueFlags |= BGFX_CLEAR_DISCARD_DEPTH | BGFX_CLEAR_DISCARD_STENCIL;
									}
								}

								const bool nueCovers = true
									&& 0 == renderArea.m_x
									&& 0 == renderArea.m_y
									&& renderArea.m_width  == nueFbWidth
									&& renderArea.m_height == nueFbHeight
									;

								rpbi.renderArea.offset.x      = 0;
								rpbi.renderArea.offset.y      = 0;
								rpbi.renderArea.extent.width  = fb.m_width;
								rpbi.renderArea.extent.height = fb.m_height;

								const uint16_t nueClearMask = BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH | BGFX_CLEAR_STENCIL;

								if (!nueCovers
								&&  0 != (clr.m_flags & nueClearMask) )
								{
									// a clear of a part of the target: load, then clear the rectangle with a quad (the pass covers the whole target)
									nuePassFlags    = (nueFlags & ~nueClearMask) | nueLoad;
									nuePartialClear = true;
								}
								else
								{
									nuePassFlags = (partialColorClear ? nueFlags & ~BGFX_CLEAR_COLOR : nueFlags) | nueLoad;
								}

								rpbi.renderPass = fb.getRenderPass(nuePassFlags);
							}

]=])
    _nue_bgfx_edit("${_f}" vk-swapchain-seen AFTER "		bool beginRenderPass = false;" [=[

		bool nueSwapChainSeen[BGFX_CONFIG_MAX_FRAME_BUFFERS + 1] = {}; // NUE-PATCH:vk-swapchain-seen: the swap chains (index: framebuffer, last = the main window) a pass of this frame was begun on]=])
    # render pass flags of the patch next to BGFX_CLEAR_* (nue_native_p.h): what is not cleared is not loaded either
    _nue_bgfx_edit("${_f}" vk-load-dontcare-color AFTER "					ad[numColorAr].loadOp = 0 != (_clearFlags & BGFX_CLEAR_COLOR) ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_LOAD;" [=[


					if (0 == (_clearFlags & BGFX_CLEAR_COLOR)
					&&  0 != (_clearFlags & nue::kLoadDontCareColor) ) // NUE-PATCH:vk-load-dontcare-color
					{
						ad[numColorAr].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
					}]=])
    _nue_bgfx_edit("${_f}" vk-load-dontcare-depth AFTER "					ad[ii].stencilStoreOp = 0 != (_clearFlags & BGFX_CLEAR_DISCARD_STENCIL) ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;" [=[


					if (0 != (_clearFlags & nue::kLoadDontCareDepthStencil) ) // NUE-PATCH:vk-load-dontcare-depth
					{
						ad[ii].loadOp        = VK_ATTACHMENT_LOAD_OP_LOAD == ad[ii].loadOp        ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : ad[ii].loadOp;
						ad[ii].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD == ad[ii].stencilLoadOp ? VK_ATTACHMENT_LOAD_OP_DONT_CARE : ad[ii].stencilLoadOp;
					}]=])
    _nue_bgfx_edit("${_f}" vk-pass-merge-clear AFTER "							beginRenderPass = true;" [=[

							if (nuePartialClear) // NUE-PATCH:vk-pass-merge-clear
							{
								clearQuad(renderArea, clr, _render->m_colorPalette);
							}]=])
    # extra extensions: room in the arrays, a support check, the append before the trace of the enabled lists
    _nue_bgfx_edit("${_f}" vk-ext-size-instance REPLACE "const char* enabledExtension[Extension::Count + 1];" [=[const char* enabledExtension[Extension::Count + 1 + 16]; // NUE-PATCH:vk-ext-size-instance]=])
    _nue_bgfx_edit("${_f}" vk-ext-size-device REPLACE "const char* enabledExtension[Extension::Count + 3];" [=[const char* enabledExtension[Extension::Count + 3 + 16]; // NUE-PATCH:vk-ext-size-device]=])
    _nue_bgfx_edit("${_f}" vk-ext-helper BEFORE "	void dumpExtensions(VkPhysicalDevice _physicalDevice, Extension _extensions[Extension::Count])" [=[
	// NUE-PATCH:vk-ext-helper: appends the extensions added with nue::addVulkanExtension that the instance / device supports (and that are not enabled yet)
	static void nueAddExtraExtensions(VkPhysicalDevice _physicalDevice, bool _deviceLevel, const char** _enabled, uint32_t& _numEnabled, uint32_t _max)
	{
		const char* extra[16];
		const uint32_t numExtra = nue::extraVulkanExtensions(_deviceLevel, extra, BX_COUNTOF(extra) );

		if (0 == numExtra)
		{
			return;
		}

		uint32_t numProperties = 0;
		enumerateExtensionProperties(_physicalDevice, NULL, &numProperties, NULL);
		VkExtensionProperties* properties = (VkExtensionProperties*)bx::alloc(g_allocator, (numProperties + 1) * sizeof(VkExtensionProperties) );
		numProperties = (VK_SUCCESS == enumerateExtensionProperties(_physicalDevice, NULL, &numProperties, properties) ) ? numProperties : 0;

		for (uint32_t ii = 0; ii < numExtra; ++ii)
		{
			bool supported = false;

			for (uint32_t jj = 0; jj < numProperties && !supported; ++jj)
			{
				supported = 0 == bx::strCmp(extra[ii], properties[jj].extensionName);
			}

			bool already = false;

			for (uint32_t jj = 0; jj < _numEnabled && !already; ++jj)
			{
				already = 0 == bx::strCmp(extra[ii], _enabled[jj]);
			}

			if (!supported)
			{
				BX_TRACE("NUE: Vulkan %s extension %s is not supported: skipped.", _deviceLevel ? "device" : "instance", extra[ii]);
			}
			else if (!already && _numEnabled < _max)
			{
				_enabled[_numEnabled++] = extra[ii];
			}
		}

		bx::free(g_allocator, properties);
	}

]=])
    _nue_bgfx_edit("${_f}" vk-ext-instance BEFORE "				BX_TRACE(\"Enabled instance extensions:\");" [=[
				nueAddExtraExtensions(VK_NULL_HANDLE, false, enabledExtension, numEnabledExtensions, Extension::Count + 1 + 16); // NUE-PATCH:vk-ext-instance

]=])
    _nue_bgfx_edit("${_f}" vk-ext-device BEFORE "				BX_TRACE(\"Enabled device extensions:\");" [=[
				nueAddExtraExtensions(m_physicalDevice, true, enabledExtension, numEnabledExtensions, Extension::Count + 3 + 16); // NUE-PATCH:vk-ext-device

]=])
    # ---- Vulkan swap chain pre-rotation (bgfx/nue_native.h: setVulkanPrerotate; off unless asked for). On a phone held in landscape the panel is a portrait one: a swap
    # chain made with the identity transform is rotated by the system's compositor on every frame. With pre-rotation the swap chain is created in the panel's orientation with
    # the surface's transform, and the renderer rotates what is drawn on it: view rectangles, scissors and clear rectangles are mapped, and vertex shaders have a variant
    # that turns gl_Position (the pipelines for the swap chain use it). Offscreen targets are untouched.
    _nue_bgfx_edit("${_f}" vk-prerotate-helpers BEFORE "	static const PresentMode s_presentMode[] =" [=[
	// NUE-PATCH:vk-prerotate-helpers
	static VkShaderModule s_nueRotModule[BGFX_CONFIG_MAX_SHADERS][3]; // per shader: the vertex shader that turns gl_Position by 90, 180, 270 degrees
	static bool s_nueTransformMatched = false; // the last swap chain took the surface's own transform: "suboptimal" then means that the rotation changed

	// 0: not rotated, 1 = 90, 2 = 180, 3 = 270 degrees clockwise
	inline uint32_t nueRotationOf(const SwapChainVK& _swapChain)
	{
		const uint32_t simulated = nue::prerotateSimulated();

		if (0 != simulated)
		{
			return simulated;
		}

		switch (_swapChain.m_sci.preTransform)
		{
		case VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR:  return 1;
		case VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR: return 2;
		case VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR: return 3;
		default:                                      break;
		}

		return 0;
	}

	inline uint32_t nueRotationOf(const FrameBufferVK& _frameBuffer)
	{
		return NULL != _frameBuffer.m_nwh
			? nueRotationOf(_frameBuffer.m_swapChain)
			: 0
			;
	}

	// a rectangle of the logical picture -> the rectangle of the swap chain image (m_width x m_height of a swap chain framebuffer is the image)
	inline void nueRotate(const FrameBufferVK& _frameBuffer, VkRect2D& _rc)
	{
		const uint32_t rot = nueRotationOf(_frameBuffer);

		if (0 == rot)
		{
			return;
		}

		const int32_t imageWidth  = int32_t(_frameBuffer.m_width);
		const int32_t imageHeight = int32_t(_frameBuffer.m_height);
		int32_t xx = _rc.offset.x;
		int32_t yy = _rc.offset.y;
		int32_t ww = int32_t(_rc.extent.width);
		int32_t hh = int32_t(_rc.extent.height);
		nue::rotateRect<int32_t>(rot, imageWidth, imageHeight, xx, yy, ww, hh);

		if (xx < 0)
		{
			ww += xx;
			xx  = 0;
		}

		if (yy < 0)
		{
			hh += yy;
			yy  = 0;
		}

		ww = bx::max<int32_t>(0, bx::min<int32_t>(ww, imageWidth  - xx) );
		hh = bx::max<int32_t>(0, bx::min<int32_t>(hh, imageHeight - yy) );

		_rc.offset.x      = xx;
		_rc.offset.y      = yy;
		_rc.extent.width  = uint32_t(ww);
		_rc.extent.height = uint32_t(hh);
	}

	// bgfx's viewport is flipped (y = bottom edge, height negative); it stays flipped in the image
	inline void nueRotate(const FrameBufferVK& _frameBuffer, VkViewport& _vp)
	{
		const uint32_t rot = nueRotationOf(_frameBuffer);

		if (0 == rot)
		{
			return;
		}

		float ww = _vp.width;
		float hh = -_vp.height;
		float xx = _vp.x;
		float yy = _vp.y - hh;
		nue::rotateRect<float>(rot, float(_frameBuffer.m_width), float(_frameBuffer.m_height), xx, yy, ww, hh);

		_vp.x      = xx;
		_vp.y      = yy + hh;
		_vp.width  = ww;
		_vp.height = -hh;
	}

]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-swapchain AFTER "		m_sci.imageExtent.height = height;" [=[


		{ // NUE-PATCH:vk-prerotate-swapchain
			const VkSurfaceTransformFlagsKHR nueRotated = 0
				| VK_SURFACE_TRANSFORM_ROTATE_90_BIT_KHR
				| VK_SURFACE_TRANSFORM_ROTATE_180_BIT_KHR
				| VK_SURFACE_TRANSFORM_ROTATE_270_BIT_KHR
				;
			const bool nueReal = nue::prerotateEnabled() && 0 == nue::prerotateSimulated();

			if (!BX_ENABLED(BX_PLATFORM_NX) )
			{
				m_sci.preTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;

				if (nueReal
				&&  0 != (surfaceCapabilities.currentTransform & nueRotated)
				&&  0 != (surfaceCapabilities.supportedTransforms & surfaceCapabilities.currentTransform) )
				{
					m_sci.preTransform = surfaceCapabilities.currentTransform;
				}
			}

			s_nueTransformMatched = nueReal && m_sci.preTransform == surfaceCapabilities.currentTransform;

			const uint32_t nueRot = nueRotationOf(*this);

			if (0 != (nueRot & 1) )
			{
				// the image has the panel's orientation: the size the app asked for (the logical one), turned
				m_sci.imageExtent.width  = bx::clamp<uint32_t>(m_desc.height, surfaceCapabilities.minImageExtent.width,  surfaceCapabilities.maxImageExtent.width);
				m_sci.imageExtent.height = bx::clamp<uint32_t>(m_desc.width,  surfaceCapabilities.minImageExtent.height, surfaceCapabilities.maxImageExtent.height);
			}

			nue::prerotateReport(nueRot);
			BX_TRACE("NUE: swap chain pre-rotation %d degrees (surface transform 0x%x, image %dx%d).", nueRot * 90, surfaceCapabilities.currentTransform, m_sci.imageExtent.width, m_sci.imageExtent.height);
		}]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-view BEFORE "						const Rect framebufferRect(" [=[
						// NUE-PATCH:vk-prerotate-view: the size the app draws in (a pre-rotated swap chain image is that size turned)
						const uint32_t nueFbWidth  = 0 != (nueRotationOf(fb) & 1) ? fb.m_height : fb.m_width;
						const uint32_t nueFbHeight = 0 != (nueRotationOf(fb) & 1) ? fb.m_width  : fb.m_height;

]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-view-width REPLACE "bx::narrowCast<uint16_t>(fb.m_width)" [=[bx::narrowCast<uint16_t>(nueFbWidth) // NUE-PATCH:vk-prerotate-view-width]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-view-height REPLACE "bx::narrowCast<uint16_t>(fb.m_height)" [=[bx::narrowCast<uint16_t>(nueFbHeight) // NUE-PATCH:vk-prerotate-view-height]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-viewport BEFORE "						vkCmdSetViewport(m_commandBuffer, 0, 1, &vp);" [=[
						nueRotate(fb, vp); // NUE-PATCH:vk-prerotate-viewport
]=])
    _nue_bgfx_edit_all("${_f}" vk-prerotate-scissor 3 "						vkCmdSetScissor(m_commandBuffer, 0, 1, &rc);" [=[						nueRotate(getFrameBuffer(m_fbh), rc), vkCmdSetScissor(m_commandBuffer, 0, 1, &rc); // NUE-PATCH:vk-prerotate-scissor]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-clear AFTER "			rect[0].rect.extent.height = clearRect.m_height;" [=[

			nueRotate(getFrameBuffer(m_fbh), rect[0].rect); // NUE-PATCH:vk-prerotate-clear]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-pipeline-hash AFTER "			murmur.add(frameBuffer.m_renderPassHashKey);" [=[

			murmur.add(nueRotationOf(frameBuffer) ); // NUE-PATCH:vk-prerotate-pipeline-hash]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-pipeline REPLACE "			shaderStages[0].module = program.m_vsh->m_module;" [=[			shaderStages[0].module = program.m_vsh->m_module;

			{ // NUE-PATCH:vk-prerotate-pipeline
				const uint32_t nueRot = nueRotationOf(frameBuffer);

				if (0 != nueRot
				&&  VK_NULL_HANDLE != s_nueRotModule[m_shaders.indexOf(*program.m_vsh)][nueRot - 1])
				{
					shaderStages[0].module = s_nueRotModule[m_shaders.indexOf(*program.m_vsh)][nueRot - 1];
				}
			}]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-shader BEFORE "		release(shaderCode);" [=[
		{ // NUE-PATCH:vk-prerotate-shader
			VkShaderModule* nueModules = s_nueRotModule[s_renderVK->m_shaders.indexOf(*this)];
			nueModules[0] = nueModules[1] = nueModules[2] = VK_NULL_HANDLE;

			if (VK_SHADER_STAGE_VERTEX_BIT == shaderStage
			&& (nue::prerotateEnabled() || 0 != nue::prerotateSimulated() ) )
			{
				for (uint32_t rot = 1; rot <= 3; ++rot)
				{
					std::vector<uint32_t> nueCode;

					if (nue::spirvRotatePosition( (const uint32_t*)shaderCode->data, shaderCode->size / 4, rot, nueCode) )
					{
						VkShaderModuleCreateInfo nueSmci = smci;
						nueSmci.codeSize = nueCode.size() * sizeof(uint32_t);
						nueSmci.pCode    = nueCode.data();
						VK_CHECK(vkCreateShaderModule(s_renderVK->m_device, &nueSmci, s_renderVK->m_allocatorCb, &nueModules[rot - 1]) );
					}
					else
					{
						BX_TRACE("NUE: vertex shader without a position the pre-rotation can turn: it draws unrotated on the swap chain.");
					}
				}
			}
		}

]=])
    _nue_bgfx_edit("${_f}" vk-prerotate-shader-destroy AFTER "			vkDestroy(m_module);" [=[


			for (uint32_t rot = 0; rot < 3; ++rot) // NUE-PATCH:vk-prerotate-shader-destroy
			{
				VkShaderModule& nueModule = s_nueRotModule[s_renderVK->m_shaders.indexOf(*this)][rot];

				if (VK_NULL_HANDLE != nueModule)
				{
					vkDestroy(nueModule);
				}
			}]=])
    # ---- GPU time per render pass (bgfx/nue_native.h: setPassTimes / getPassTimes; a diagnostic, off unless asked for) and the count of swap chain creations.
    # A timestamp before every render pass of the frame loop begins and one after it ends, in a query pool of the patch's own (bgfx's per-view timers need its profiler, which
    # ends the render pass at every view and so changes what is measured). The results are copied into a mapped buffer at the end of the frame and read a few frames later.
    _nue_bgfx_edit("${_f}" vk-pass-times-decl BEFORE "	static const PresentMode s_presentMode[] =" [=[
	// NUE-PATCH:vk-pass-times-decl (defined after s_renderVK)
	static void nuePassTimeBegin(VkCommandBuffer _commandBuffer, const nue::PassTime& _info, uint32_t _drawsSoFar);
	static void nuePassTimeEnd(VkCommandBuffer _commandBuffer);
	static void nuePassTimeFrameEnd(VkCommandBuffer _commandBuffer, uint32_t _draws);
	static void nuePassTimeShutdown();
	static uint32_t s_nueAnisoBinds = 0; // texture bindings set up with an anisotropic sampler, since the frame began

]=])
    _nue_bgfx_edit("${_f}" vk-pass-times AFTER "	static RendererContextVK* s_renderVK;" [=[


	// NUE-PATCH:vk-pass-times
	struct NuePassTimer
	{
		enum { Slots = 8 }; // frames whose results can be waiting

		VkQueryPool  pool;
		VkBuffer     readback;
		DeviceMemoryAllocationVK memory;
		uint64_t*    result;
		bool         created;
		bool         failed;
		bool         frameStarted;
		bool         open;
		uint32_t     frame;
		uint32_t     count;                           // passes of the frame being recorded
		uint32_t     numPasses[Slots];
		uint64_t     completed[Slots];                // command buffers submitted when the slot's results are final
		uint32_t     drawsAtBegin[Slots][nue::kMaxPassTimes + 1]; // one more: the frame's total closes the last pass
		uint32_t     anisoAtBegin[Slots][nue::kMaxPassTimes + 1];
		nue::PassTime info[Slots][nue::kMaxPassTimes];
	};

	static NuePassTimer s_nuePassTimer = {};

	static bool nuePassTimeCreate()
	{
		NuePassTimer& pt = s_nuePassTimer;

		if (pt.created
		||  pt.failed)
		{
			return pt.created;
		}

		pt.failed = true; // until everything below worked

		if (!s_renderVK->m_timerQuerySupport)
		{
			return false;
		}

		const uint32_t count = NuePassTimer::Slots * nue::kMaxPassTimes * 2;

		VkQueryPoolCreateInfo qpci;
		qpci.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
		qpci.pNext = NULL;
		qpci.flags = 0;
		qpci.queryType  = VK_QUERY_TYPE_TIMESTAMP;
		qpci.queryCount = count;
		qpci.pipelineStatistics = 0;

		if (VK_SUCCESS != vkCreateQueryPool(s_renderVK->m_device, &qpci, s_renderVK->m_allocatorCb, &pt.pool) )
		{
			return false;
		}

		if (VK_SUCCESS != s_renderVK->createReadbackBuffer(count * sizeof(uint64_t), &pt.readback, &pt.memory)
		||  VK_SUCCESS != vkMapMemory(s_renderVK->m_device, pt.memory.mem, pt.memory.offset, VK_WHOLE_SIZE, 0, (void**)&pt.result) )
		{
			return false;
		}

		pt.failed  = false;
		pt.created = true;
		return true;
	}

	// the frame that used this slot before: its results are in the mapped buffer once its command buffer went through the queue
	static void nuePassTimeHarvest(uint32_t _slot)
	{
		NuePassTimer& pt = s_nuePassTimer;
		const uint32_t num = pt.numPasses[_slot];
		pt.numPasses[_slot] = 0;

		if (0 == num
		||  pt.completed[_slot] > s_renderVK->m_cmd.m_submitted)
		{
			return;
		}

		const uint64_t* ticks  = pt.result + _slot * nue::kMaxPassTimes * 2;
		const double    period = double(s_renderVK->m_deviceProperties.limits.timestampPeriod); // nanoseconds per tick
		const uint64_t  first  = ticks[0];
		uint64_t        last   = first;

		for (uint32_t ii = 0; ii < num; ++ii)
		{
			const uint64_t begin = ticks[ii*2 + 0];
			const uint64_t end   = ticks[ii*2 + 1];
			nue::PassTime& time  = pt.info[_slot][ii];
			time.gpuNs   = end   > begin ? uint64_t(double(end - begin) * period)   : 0;
			time.startNs = begin > first ? uint64_t(double(begin - first) * period) : 0;
			time.draws   = uint16_t(bx::min<uint32_t>(UINT16_MAX, pt.drawsAtBegin[_slot][ii + 1] - pt.drawsAtBegin[_slot][ii]) );
			time.anisoBinds = uint16_t(bx::min<uint32_t>(UINT16_MAX, pt.anisoAtBegin[_slot][ii + 1] - pt.anisoAtBegin[_slot][ii]) );
			last = bx::max(last, end);
		}

		nue::passTimesPublish(pt.info[_slot], num, uint64_t(double(last - first) * period) );
	}

	static void nuePassTimeBegin(VkCommandBuffer _commandBuffer, const nue::PassTime& _info, uint32_t _drawsSoFar)
	{
		NuePassTimer& pt = s_nuePassTimer;

		if (!nue::passTimesEnabled()
		||  !nuePassTimeCreate() )
		{
			return;
		}

		const uint32_t slot = pt.frame % NuePassTimer::Slots;
		const uint32_t base = slot * nue::kMaxPassTimes * 2;

		if (!pt.frameStarted)
		{
			nuePassTimeHarvest(slot);
			vkCmdResetQueryPool(_commandBuffer, pt.pool, base, nue::kMaxPassTimes * 2);
			pt.frameStarted = true;
			pt.count = 0;
			s_nueAnisoBinds = 0;
		}

		if (pt.count < nue::kMaxPassTimes
		&&  !pt.open)
		{
			pt.info[slot][pt.count]         = _info;
			pt.drawsAtBegin[slot][pt.count] = _drawsSoFar;
			pt.anisoAtBegin[slot][pt.count] = s_nueAnisoBinds;
			vkCmdWriteTimestamp(_commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pt.pool, base + pt.count*2);
			pt.open = true;
		}
	}

	static void nuePassTimeEnd(VkCommandBuffer _commandBuffer)
	{
		NuePassTimer& pt = s_nuePassTimer;

		if (pt.open)
		{
			const uint32_t base = (pt.frame % NuePassTimer::Slots) * nue::kMaxPassTimes * 2;
			vkCmdWriteTimestamp(_commandBuffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pt.pool, base + pt.count*2 + 1);
			pt.open = false;
			++pt.count;
		}
	}

	static void nuePassTimeFrameEnd(VkCommandBuffer _commandBuffer, uint32_t _draws)
	{
		NuePassTimer& pt = s_nuePassTimer;

		if (!pt.frameStarted)
		{
			return;
		}

		const uint32_t slot = pt.frame % NuePassTimer::Slots;

		if (0 != pt.count)
		{
			const uint32_t base = slot * nue::kMaxPassTimes * 2;
			pt.drawsAtBegin[slot][pt.count] = _draws;
			pt.anisoAtBegin[slot][pt.count] = s_nueAnisoBinds;

			vkCmdCopyQueryPoolResults(
				  _commandBuffer
				, pt.pool
				, base
				, pt.count * 2
				, pt.readback
				, base * sizeof(uint64_t)
				, sizeof(uint64_t)
				, VK_QUERY_RESULT_WAIT_BIT | VK_QUERY_RESULT_64_BIT
				);
			setMemoryBarrier(_commandBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT);
		}

		pt.numPasses[slot] = pt.count;
		pt.completed[slot] = s_renderVK->m_cmd.m_submitted + s_renderVK->m_maxFrameLatency + 1;
		pt.frameStarted    = false;
		pt.count           = 0;
		++pt.frame;
	}

	static void nuePassTimeShutdown()
	{
		NuePassTimer& pt = s_nuePassTimer;

		if (VK_NULL_HANDLE != pt.pool)
		{
			vkDestroy(pt.pool);
		}

		if (VK_NULL_HANDLE != pt.readback)
		{
			vkDestroy(pt.readback);

			if (NULL != pt.result)
			{
				vkUnmapMemory(s_renderVK->m_device, pt.memory.mem);
			}

			s_renderVK->recycleMemory(pt.memory);
		}

		pt = {};
	}]=])
    _nue_bgfx_edit("${_f}" vk-pass-times-begin BEFORE "							vkCmdBeginRenderPass(m_commandBuffer, &rpbi, VK_SUBPASS_CONTENTS_INLINE);" [=[
							if (nue::passTimesEnabled() ) // NUE-PATCH:vk-pass-times-begin
							{
								nue::PassTime nueTime = {};
								nueTime.view        = view;
								nueTime.framebuffer = uint16_t(fbh.idx);
								nueTime.width       = uint16_t(nueFbWidth);
								nueTime.height      = uint16_t(nueFbHeight);
								nueTime.flags       = nuePassFlags;
								nueTime.numColor    = uint8_t(numMrt);
								nueTime.colorFormat = uint8_t(0 != numMrt ? mrtFormat[0] : bgfx::TextureFormat::Count);
								nueTime.depthFormat = uint8_t(NULL == fb.m_nwh && isValid(fb.m_depth)
									? m_textures[fb.m_depth.idx].m_requestedFormat
									: bgfx::TextureFormat::Count
									);
								nuePassTimeBegin(m_commandBuffer, nueTime, statsKeyType[0] - 1); // - 1: the draw that begins this pass is already counted
							}

]=])
    _nue_bgfx_edit_all("${_f}" vk-pass-times-end 7 "vkCmdEndRenderPass(m_commandBuffer);" [=[vkCmdEndRenderPass(m_commandBuffer), nuePassTimeEnd(m_commandBuffer); /* NUE-PATCH:vk-pass-times-end */]=])
    _nue_bgfx_edit("${_f}" vk-pass-times-frame AFTER "			nue::statsFrameEnd(); // NUE-PATCH:vk-stats-end" [=[

			nuePassTimeFrameEnd(m_commandBuffer, statsKeyType[0]); // NUE-PATCH:vk-pass-times-frame]=])
    _nue_bgfx_edit("${_f}" vk-pass-times-shutdown BEFORE "			m_occlusionQuery.shutdown();" [=[
			nuePassTimeShutdown(); // NUE-PATCH:vk-pass-times-shutdown
]=])
    _nue_bgfx_edit("${_f}" vk-aniso-binds BEFORE "							VkSampler sampler = getSampler(samplerFlags, texture.m_format, _palette, bind.m_lod.min, bind.m_lod.max);" [=[
							s_nueAnisoBinds += (m_maxAnisotropy > 1.0f && 0 != (samplerFlags & (BGFX_SAMPLER_MIN_ANISOTROPIC | BGFX_SAMPLER_MAG_ANISOTROPIC) ) ) ? 1 : 0; // NUE-PATCH:vk-aniso-binds
]=])
    _nue_bgfx_edit("${_f}" vk-aniso-cap REPLACE "				maxAnisotropy = m_deviceProperties.limits.maxSamplerAnisotropy;" [=[				maxAnisotropy = nue::clampAnisotropy(m_deviceProperties.limits.maxSamplerAnisotropy); // NUE-PATCH:vk-aniso-cap]=])
    _nue_bgfx_edit("${_f}" vk-image-created BEFORE "			result = vkCreateImage(device, &ici, allocatorCb, &m_textureImage);" [=[
			nue::statsImageCreated(0 != (m_flags & BGFX_TEXTURE_RT_MASK), m_width, m_height); // NUE-PATCH:vk-image-created
]=])
    _nue_bgfx_edit("${_f}" vk-swapchain-created AFTER "		BX_TRACE(\"Successfully created swapchain (%dx%d) with %d images.\", width, height, m_numSwapChainImages);" [=[

		nue::swapChainCreated(m_sci.imageExtent.width, m_sci.imageExtent.height, m_numSwapChainImages, uint32_t(m_sci.presentMode), nueRotationOf(*this) * 90, uint32_t(m_sci.imageUsage) ); // NUE-PATCH:vk-swapchain-created]=])
    _nue_bgfx_edit("${_f}" vk-swapchain-usage REPLACE "		const VkImageUsageFlags imageUsage = surfaceCapabilities.supportedUsageFlags & imageUsageMask;" [=[		const VkImageUsageFlags imageUsage = surfaceCapabilities.supportedUsageFlags // NUE-PATCH:vk-swapchain-usage
			& (nue::swapChainAttachmentOnly() ? VkImageUsageFlags(VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) : imageUsageMask)
			;]=])
    _nue_bgfx_edit("${_f}" vk-app-name REPLACE "				appInfo.pApplicationName   = \"bgfx\";" [=[				appInfo.pApplicationName   = nue::vulkanApplicationName(); // NUE-PATCH:vk-app-name ("bgfx" unless setVulkanApplicationInfo)]=])
    _nue_bgfx_edit("${_f}" vk-engine-name REPLACE "				appInfo.pEngineName        = \"bgfx\";" [=[				appInfo.pEngineName        = nue::vulkanEngineName(); // NUE-PATCH:vk-engine-name]=])
    # ---- Android: the swap chain and the window that Android takes away (docs/GFX.md "Android: the window goes away").
    # bgfx keeps the ANativeWindow as a bare pointer and creates the Vulkan surface again on it when a surface was lost or a present asked for it. When the app leaves the
    # foreground Android destroys the window; the only reference left is the one of the VkSurfaceKHR, which bgfx releases right before it creates the new surface: the
    # loader then takes a reference on an object that no longer exists (SIGSEGV in android::RefBase::incStrong under vkCreateAndroidSurfaceKHR, seen on a phone).
    # Two edits: the swap chain holds a reference of its own on its window for as long as it points to it (a surface on a window Android abandoned fails with an error
    # instead), and a suspended renderer (BGFX_RESET_SUSPEND, what nue_gfx_suspend sets) does not touch the swap chain at all: what is pending is done when it resumes.
    _nue_bgfx_edit("${_f}" vk-android-window-include AFTER "#	include \"video_vk.h\"" [=[


#	if BX_PLATFORM_ANDROID
#		include <android/native_window.h> // NUE-PATCH:vk-android-window-include
#	endif // BX_PLATFORM_ANDROID]=])
    _nue_bgfx_edit("${_f}" vk-android-window BEFORE "	static const PresentMode s_presentMode[] =" [=[
	// NUE-PATCH:vk-android-window: a swap chain's own reference on its ANativeWindow (nothing on other platforms)
	inline void nueHoldWindow(void* _old, void* _new)
	{
#if BX_PLATFORM_ANDROID
		if (_old == _new)
		{
			return;
		}

		if (NULL != _new)
		{
			ANativeWindow_acquire( (ANativeWindow*)_new);
		}

		if (NULL != _old)
		{
			ANativeWindow_release( (ANativeWindow*)_old);
		}
#else
		BX_UNUSED(_old, _new);
#endif // BX_PLATFORM_ANDROID
	}

]=])
    _nue_bgfx_edit_all("${_f}" vk-android-window-hold 2 "		m_nwh   = _nwh;" [=[		nueHoldWindow(m_nwh, _nwh); // NUE-PATCH:vk-android-window-hold
		m_nwh   = _nwh;]=])
    _nue_bgfx_edit("${_f}" vk-android-window-release REPLACE [=[			s_renderVK->kick(true);
		}

		m_nwh = NULL;]=] [=[			s_renderVK->kick(true);
		}

		nueHoldWindow(m_nwh, NULL); // NUE-PATCH:vk-android-window-release
		m_nwh = NULL;]=])
    _nue_bgfx_edit("${_f}" vk-suspended-swapchain BEFORE "			uint32_t maskFlags = ~(0" [=[
			if (suspended) // NUE-PATCH:vk-suspended-swapchain
			{
				// The window may be gone (Android destroys the surface of an app that leaves the foreground): a suspended renderer leaves the swap chain alone.
				// What changed meanwhile (size, flags, a surface or swap chain to create again) is still pending when it resumes.
				return true;
			}

]=])
    # Android: the swap chain is made with the identity transform, so on a phone held in landscape (a portrait panel) the driver answers VK_SUBOPTIMAL_KHR
    # to every acquire and present (the compositor rotates the picture). bgfx then recreated the swap chain on every frame: new buffers allocated through
    # the system's allocator, the GPU drained, the game thread waiting in bgfx::frame (a phone at 22 fps with the game thread 54% busy and the render thread
    # half of its time in vkCreateSwapchainKHR). The image is usable and the rotation is the compositor's, as it was: suboptimal is success there.
    # VK_ERROR_OUT_OF_DATE_KHR (a real size change) still recreates.
    _nue_bgfx_edit("${_f}" vk-suboptimal-acquire REPLACE [=[			case VK_ERROR_OUT_OF_DATE_KHR:
			case VK_SUBOPTIMAL_KHR:
				m_needToRecreateSwapchain = true;
				return false;]=] [=[#if BX_PLATFORM_ANDROID
			case VK_SUBOPTIMAL_KHR: // NUE-PATCH:vk-suboptimal-acquire
				if (!s_nueTransformMatched)
				{
					break;
				}

				// pre-rotation: the swap chain had the surface's transform, so the rotation changed (the phone was turned over)
				m_needToRecreateSwapchain = true;
				return false;

			case VK_ERROR_OUT_OF_DATE_KHR:
#else
			case VK_ERROR_OUT_OF_DATE_KHR:
			case VK_SUBOPTIMAL_KHR:
#endif // BX_PLATFORM_ANDROID
				m_needToRecreateSwapchain = true;
				return false;]=])
    _nue_bgfx_edit("${_f}" vk-suboptimal-present REPLACE [=[			case VK_ERROR_OUT_OF_DATE_KHR:
			case VK_SUBOPTIMAL_KHR:
				m_needToRecreateSwapchain = true;
				break;]=] [=[#if BX_PLATFORM_ANDROID
			case VK_SUBOPTIMAL_KHR: // NUE-PATCH:vk-suboptimal-present
				if (s_nueTransformMatched)
				{
					m_needToRecreateSwapchain = true; // pre-rotation: the swap chain had the surface's transform, so the rotation changed
				}
				break;

			case VK_ERROR_OUT_OF_DATE_KHR:
#else
			case VK_ERROR_OUT_OF_DATE_KHR:
			case VK_SUBOPTIMAL_KHR:
#endif // BX_PLATFORM_ANDROID
				m_needToRecreateSwapchain = true;
				break;]=])
    # ---- Vulkan: what a draw costs (docs/GFX.md "Vulkan draw cost"). The code and what it remembers from draw to draw are in src/nue_vk_draw.h; the edits below put it in
    # the place of bgfx's per-draw code: constants copied and descriptor sets, pipelines and vertex buffers looked up and bound only when they differ from the draw before.
    _nue_bgfx_edit("${_src}/bgfx_p.h" uniform-version AFTER [=[			bx::memCopy(m_uniforms[_loc], _data, _size);]=] [=[

			++m_nueUniformVersion[_loc]; // NUE-PATCH:uniform-version]=])
    _nue_bgfx_edit("${_src}/bgfx_p.h" uniform-version-create AFTER [=[			m_uniforms[_handle.idx] = data;]=] [=[

			++m_nueUniformVersion[_handle.idx]; // NUE-PATCH:uniform-version-create]=])
    _nue_bgfx_edit("${_src}/bgfx_p.h" uniform-version-field AFTER [=[		void* m_uniforms[BGFX_CONFIG_MAX_UNIFORMS];]=] [=[

		uint64_t m_nueUniformVersion[BGFX_CONFIG_MAX_UNIFORMS] = {}; // NUE-PATCH:uniform-version-field: counts the changes of each uniform, never starts again]=])
    _nue_bgfx_edit("${_f}" vk-draw-uniform-cache AFTER [=[			bx::memCopy(m_uniforms[uci.m_handle], &_ucs.m_frame->m_uniformCacheFrame.m_data[uci.m_offset], uci.m_size);]=] [=[

			++m_nueUniformVersion[uci.m_handle]; // NUE-PATCH:vk-draw-uniform-cache]=])
    _nue_bgfx_edit("${_f}" vk-draw-include BEFORE "	static const PresentMode s_presentMode[] =" [=[#	include "nue_vk_draw.h" // NUE-PATCH:vk-draw-include

]=])
    _nue_bgfx_edit("${_f}" vk-draw-shader BEFORE [=[		release(shaderCode);]=] [=[		NueShader& nueShader = s_nueShader[s_renderVK->m_shaders.indexOf(*this)]; // NUE-PATCH:vk-draw-shader
		nueShader.vertexIndex = VK_SHADER_STAGE_VERTEX_BIT != shaderStage || nue::spirvReadsVertexIndex( (const uint32_t*)shaderCode->data, shaderCode->size / 4);

]=])
    _nue_bgfx_edit("${_f}" vk-draw-shader-uniforms AFTER [=[		bx::read(&reader, m_size, &err);]=] [=[

		nueShaderUniforms(nueShader, *this); // NUE-PATCH:vk-draw-shader-uniforms]=])
    _nue_bgfx_edit("${_f}" vk-draw-program AFTER [=[		m_vsh = _vsh;]=] [=[


		{ // NUE-PATCH:vk-draw-program
			uint16_t* nueShaders = s_nueProgram[s_renderVK->m_program.indexOf(*this)];
			nueShaders[0] = s_renderVK->m_shaders.indexOf(*_vsh);
			nueShaders[1] = NULL != _fsh ? s_renderVK->m_shaders.indexOf(*_fsh) : 0;
		}
]=])
    _nue_bgfx_edit("${_f}" vk-draw-frame AFTER [=[		m_descriptorSetMap.clear();]=] [=[

		nueFrameBegin(); // NUE-PATCH:vk-draw-frame]=])
    _nue_bgfx_edit("${_f}" vk-draw-view AFTER [=[					currentProgram = BGFX_INVALID_HANDLE;
					hasPredefined = false;]=] [=[


					s_nueBound.invalidate(); // NUE-PATCH:vk-draw-view: blits, resolves and native passes bind what they like
					currentIndexFormat = VK_INDEX_TYPE_MAX_ENUM;]=])
    _nue_bgfx_edit("${_f}" vk-draw-compute AFTER [=[						wasCompute = true;
						currentBindHash = 0;]=] [=[

						s_nueBound.invalidate(); // NUE-PATCH:vk-draw-compute: the constants go through the same scratch memory]=])
    _nue_bgfx_edit("${_f}" vk-draw-streams REPLACE [=[					const bool bindAttribs = hasVertexStreamChanged(currentState, draw);]=] [=[					uint32_t nueFirstVertex = 0; // NUE-PATCH:vk-draw-streams]=])
    _nue_bgfx_edit("${_f}" vk-draw-vertex-buffers REPLACE [=[					if (bindAttribs)
					{
						uint32_t numVertexBuffers = numStreams;

						if (isValid(draw.m_instanceDataBuffer) )
						{
							streamOffsets[numVertexBuffers] = draw.m_instanceDataOffset;
							streamBuffers[numVertexBuffers] = m_vertexBuffers[draw.m_instanceDataBuffer.idx].m_buffer;
							numVertexBuffers++;
						}

						if (0 < numVertexBuffers)
						{
							vkCmdBindVertexBuffers(
								  m_commandBuffer
								, 0
								, numVertexBuffers
								, &streamBuffers[0]
								, streamOffsets
								);
						}
					}
]=] [=[					{ // NUE-PATCH:vk-draw-vertex-buffers
						uint32_t numVertexBuffers = numStreams;

						if (isValid(draw.m_instanceDataBuffer) )
						{
							streamOffsets[numVertexBuffers] = draw.m_instanceDataOffset;
							streamBuffers[numVertexBuffers] = m_vertexBuffers[draw.m_instanceDataBuffer.idx].m_buffer;
							numVertexBuffers++;
						}
						else if (1 == numStreams
						     &&  !isValid(draw.m_indirectBuffer)
						     &&  !s_nueShader[s_nueProgram[key.m_program.idx][0] ].vertexIndex)
						{
							// The first vertex goes into the draw call: meshes that share a (dynamic) vertex buffer are drawn without binding it again.
							nueFirstVertex   = draw.m_stream[bx::countTrailingZeros(draw.m_streamMask)].m_startVertex;
							streamOffsets[0] = 0;
						}

						nueBindVertexBuffers(m_commandBuffer, numVertexBuffers, streamBuffers, streamOffsets);
					}
]=])
    _nue_bgfx_edit("${_f}" vk-draw-pipeline REPLACE [=[						pipeline = getPipeline(state
							, draw.m_rgba
							, stencil
							, numStreams
							, layouts
							, key.m_program
							, numInstanceData
							, depthClamp
							, depthControl.m_constant
							, depthControl.m_slopeScale
							, depthControl.m_clamp
							, sampleMask
							);
]=] [=[						// NUE-PATCH:vk-draw-pipeline: states come back many times in a frame; getPipeline hashes the shaders' attributes and the vertex layout every time
						NuePipelineKey nueKey;
						bx::memSet(&nueKey, 0, sizeof(nueKey) );
						nueKey.layout          = uint64_t(uintptr_t(layouts[0]) );
						nueKey.state           = state & ~BGFX_STATE_ALPHA_REF_MASK;
						nueKey.stencil         = stencil & kStencilNoRefAndRwMask;
						nueKey.rgba            = 0 != (BGFX_STATE_BLEND_INDEPENDENT & state) ? draw.m_rgba : 0;
						nueKey.sampleMask      = sampleMask;
						nueKey.depthBias       = nueBiased;
						nueKey.program         = key.m_program.idx;
						nueKey.framebuffer     = m_fbh.idx;
						nueKey.numInstanceData = numInstanceData;
						nueKey.depthClamp      = depthClamp;

						const ::VkPipeline* nuePipeline = 1 == numStreams ? s_nuePipelines.find(nueKey) : NULL;

						if (NULL != nuePipeline)
						{
							pipeline = *nuePipeline;
						}
						else
						{
							pipeline = getPipeline(state
								, draw.m_rgba
								, stencil
								, numStreams
								, layouts
								, key.m_program
								, numInstanceData
								, depthClamp
								, depthControl.m_constant
								, depthControl.m_slopeScale
								, depthControl.m_clamp
								, sampleMask
								);

							if (1 == numStreams)
							{
								s_nuePipelines.add(nueKey, pipeline.vk);
							}
						}
]=])
    _nue_bgfx_edit("${_f}" vk-draw-pipeline-bind REPLACE [=[						vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
					}
]=] [=[						++s_nueCount.pipelineBinds; // NUE-PATCH:vk-draw-pipeline-bind
						s_nueDepthBias.known = false; // a pipeline without depth bias leaves the dynamic value undefined
						vkCmdBindPipeline(m_commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
					}

					if (nueBiased
					&&  s_nueDepthBias.change(depthControl.m_constant, depthControl.m_slopeScale, depthControl.m_clamp) )
					{
						++s_nueCount.depthBiasSets;
						vkCmdSetDepthBias(m_commandBuffer, float(depthControl.m_constant), depthControl.m_clamp, depthControl.m_slopeScale);
					}
]=])
    # The depth bias is given while drawing, not compiled into the pipeline: a game that computes it per object made a pipeline for every value (docs/GFX.md "Vulkan draw cost").
    _nue_bgfx_edit("${_src}/renderer_vk.h" vk-depth-bias-import BEFORE "			VK_IMPORT_DEVICE_FUNC(false, vkCmdSetBlendConstants);" [=[			VK_IMPORT_DEVICE_FUNC(false, vkCmdSetDepthBias); /* NUE-PATCH:vk-depth-bias-import */ \
]=])
    _nue_bgfx_edit("${_f}" vk-depth-bias-used BEFORE "					if (pipelineState.valid
					&&  pipelineState.state           == state" [=[					const bool nueBiased = nueHasDepthBias(depthControl.m_constant, depthControl.m_slopeScale, depthControl.m_clamp); // NUE-PATCH:vk-depth-bias-used

]=])
    _nue_bgfx_edit("${_f}" vk-depth-bias-hash REPLACE [=[			murmur.add(_depthBias);
			murmur.add(_slopeScale);
			murmur.add(_biasClamp);
]=] [=[			const bool nueBiased = nueHasDepthBias(_depthBias, _slopeScale, _biasClamp); // NUE-PATCH:vk-depth-bias-hash: whether, not how much (without bias the hash is bgfx's own)
			murmur.add(int32_t(nueBiased) );
			murmur.add(0.0f);
			murmur.add(0.0f);
]=])
    _nue_bgfx_edit("${_f}" vk-depth-bias-dynamic REPLACE [=[				VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR, // optional
]=] [=[				nueBiased ? VK_DYNAMIC_STATE_DEPTH_BIAS : VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR, // NUE-PATCH:vk-depth-bias-dynamic: both optional, the used ones first
				VK_DYNAMIC_STATE_FRAGMENT_SHADING_RATE_KHR,
]=])
    _nue_bgfx_edit("${_f}" vk-depth-bias-count REPLACE "				(m_variableRateShadingSupported ? 0 : 1)" "				(m_variableRateShadingSupported ? 0 : 1) - (nueBiased ? 0 : 1) // NUE-PATCH:vk-depth-bias-count")
    _nue_bgfx_edit("${_f}" vk-draw-constants REPLACE [=[					bool constantsChanged = false;
					if (draw.m_uniformBegin < draw.m_uniformEnd
					||  currentProgram.idx != key.m_program.idx
					||  BGFX_STATE_ALPHA_REF_MASK & changedFlags)
					{
						currentProgram = key.m_program;
						ProgramVK& program = m_program[currentProgram.idx];

						UniformBuffer* vcb = program.m_vsh->m_constantBuffer;
						if (NULL != vcb)
						{
							commit(*vcb);
						}

						if (NULL != program.m_fsh)
						{
							UniformBuffer* fcb = program.m_fsh->m_constantBuffer;
							if (NULL != fcb)
							{
								commit(*fcb);
							}
						}

						hasPredefined = 0 < program.m_numPredefined;
						constantsChanged = true;
					}

					const ProgramVK& program = m_program[currentProgram.idx];

					if (hasPredefined)
					{
						uint32_t ref = (draw.m_stateFlags & BGFX_STATE_ALPHA_REF_MASK) >> BGFX_STATE_ALPHA_REF_SHIFT;
						viewState.m_alphaRef = ref / 255.0f;
						viewState.setPredefined<4>(this, view, *renderView, program, _render, draw);
					}

					if (VK_NULL_HANDLE != program.m_descriptorSetLayout)
					{
						ChunkedScratchBufferOffset sbo;

						const uint32_t vsSize = program.m_vsh->m_size;
						const uint32_t fsSize = NULL != program.m_fsh ? program.m_fsh->m_size : 0;
						uint32_t numOffsets = 0;

						if (true
						&& (constantsChanged || hasPredefined)
						&& (0 < vsSize || 0 < fsSize)
						   )
						{
							uniformScratchBuffer.write(sbo, m_vsScratch, vsSize, m_fsScratch, fsSize);
							numOffsets = (0 < vsSize) + (0 < fsSize);
						}

						bx::HashMurmur2A hash;
						hash.begin();
						hash.add(program.m_descriptorSetLayout);
						hash.add(program.m_msaaMask);
						hash.add(bindIdx);
						hash.add(sbo.buffer);
						hash.add(vsSize);
						hash.add(fsSize);

						if (VK_IMAGE_LAYOUT_UNDEFINED != m_readOnlyDepthLayout)
						{
							hash.add(m_readOnlyDepthLayout);
						}

						const uint32_t bindHash = hash.end();

						if (currentBindHash != bindHash)
						{
							currentBindHash = bindHash;

							DescriptorSetMap::const_iterator it = m_descriptorSetMap.find(bindHash);
							if (it == m_descriptorSetMap.end() )
							{
								VkDescriptorSet descriptorSet = getDescriptorSet(
									  program
									, renderBind
									, sbo.buffer
									, _render->m_colorPalette
									);

								m_descriptorSetMap.insert(stl::make_pair(bindHash, descriptorSet) );
								currentDescriptorSet = descriptorSet;

								descriptorSetCount++;
							}
							else
							{
								currentDescriptorSet = it->second;
							}
						}

						vkCmdBindDescriptorSets(
							  m_commandBuffer
							, VK_PIPELINE_BIND_POINT_GRAPHICS
							, program.m_pipelineLayout
							, 0
							, 1
							, &currentDescriptorSet
							, numOffsets
							, sbo.offsets
							);
					}
]=] [=[					{ // NUE-PATCH:vk-draw-constants
						currentProgram = key.m_program;
						const ProgramVK& program = m_program[currentProgram.idx];

						if (VK_NULL_HANDLE != program.m_descriptorSetLayout)
						{
							const NueConstants constants = nueConstants(this, program, currentProgram.idx, [&]()
								{
									const uint32_t ref = (draw.m_stateFlags & BGFX_STATE_ALPHA_REF_MASK) >> BGFX_STATE_ALPHA_REF_SHIFT;
									viewState.m_alphaRef = ref / 255.0f;
									viewState.setPredefined<4>(this, view, *renderView, program, _render, draw);
								});

							NueSetKey nueKey;
							nueKey.layout      = uint64_t(program.m_descriptorSetLayout.vk);
							nueKey.buffer[0]   = uint64_t(constants.buffer[0]);
							nueKey.buffer[1]   = uint64_t(constants.buffer[1]);
							nueKey.size[0]     = constants.size[0];
							nueKey.size[1]     = constants.size[1];
							nueKey.bind        = bindIdx;
							nueKey.msaaMask    = program.m_msaaMask;
							nueKey.depthLayout = uint32_t(m_readOnlyDepthLayout);
							nueKey.pad         = 0;

							if (VK_NULL_HANDLE == s_nueBound.keySet
							||  0 != bx::memCmp(&nueKey, &s_nueBound.key, sizeof(nueKey) ) )
							{
								const ::VkDescriptorSet* nueSet = s_nueSets.find(nueKey);

								if (NULL != nueSet)
								{
									s_nueBound.keySet = *nueSet;
								}
								else
								{
									s_nueBound.keySet = getDescriptorSet(program, renderBind, constants.buffer[0], _render->m_colorPalette, constants.buffer[1]).vk;
									s_nueSets.add(nueKey, s_nueBound.keySet);
									++s_nueCount.setsCreated;
									descriptorSetCount++;
								}

								s_nueBound.key = nueKey;
							}

							nueBindSet(m_commandBuffer, program.m_pipelineLayout, s_nueBound.keySet, constants);
						}
					}
]=])
    _nue_bgfx_edit("${_f}" vk-draw-first-vertex REPLACE [=[								, numVertices
								, draw.m_numInstances
								, 0
								, 0
								);]=] [=[								, numVertices
								, draw.m_numInstances
								, nueFirstVertex // NUE-PATCH:vk-draw-first-vertex
								, 0
								);]=])
    _nue_bgfx_edit("${_f}" vk-draw-base-vertex REPLACE [=[								, draw.m_startIndex
								, 0
								, 0
								);]=] [=[								, draw.m_startIndex
								, int32_t(nueFirstVertex) // NUE-PATCH:vk-draw-base-vertex
								, 0
								);]=])
    _nue_bgfx_edit("${_f}" vk-draw-set-fragment-parameter REPLACE "VkBuffer _uniformBuffer, const float _palette[][4])" [=[VkBuffer _uniformBuffer, const float _palette[][4], ::VkBuffer _fragmentBuffer = VK_NULL_HANDLE) // NUE-PATCH:vk-draw-set-fragment-parameter: the constants of the two stages need not be in one buffer]=])
    _nue_bgfx_edit("${_f}" vk-draw-set-fragment REPLACE [=[			if (0 < fsSize)
			{
				bufferInfo[bufferCount].buffer = _uniformBuffer;]=] [=[			if (0 < fsSize)
			{
				bufferInfo[bufferCount].buffer = VK_NULL_HANDLE != _fragmentBuffer ? _fragmentBuffer : _uniformBuffer.vk; // NUE-PATCH:vk-draw-set-fragment]=])
    _nue_bgfx_edit("${_f}" vk-draw-views REPLACE [=[		StateCacheLru<VkImageView, 1024> m_imageViewCache;]=] [=[		StateCacheLru<VkImageView, 8192> m_imageViewCache; // NUE-PATCH:vk-draw-views: with 1024 a scene with more textures than that destroys and creates views in every frame]=])
    _nue_bgfx_edit("${_f}" vk-draw-view-fast BEFORE [=[			_stencil = _stencil && !!(texture.m_aspectFlags & VK_IMAGE_ASPECT_STENCIL_BIT);
]=] [=[			// NUE-PATCH:vk-draw-view-fast: most lookups ask for what the last one of this texture asked for
			NueView&       nueView    = s_nueView[_handle.idx];
			const uint64_t nueViewKey = NueView::makeKey(_mip, _numMips, _type, _stencil, _firstLayer, _numLayers, 0 != (_samplerFlags & BGFX_SAMPLER_SRGB), _msaa);

			if (nueView.key == nueViewKey)
			{
				return nueView.view;
			}

]=])
    _nue_bgfx_edit("${_f}" vk-draw-view-fast-found REPLACE [=[				return *viewCached;
]=] [=[				nueView = { nueViewKey, viewCached->vk }; // NUE-PATCH:vk-draw-view-fast-found
				return *viewCached;
]=])
    _nue_bgfx_edit("${_f}" vk-draw-view-fast-gone AFTER [=[			m_imageViewCache.invalidateWithParent(_handle.idx);]=] [=[

			s_nueView[_handle.idx].key = 0; // NUE-PATCH:vk-draw-view-fast-gone]=])
    _nue_bgfx_edit("${_f}" vk-draw-sampler-fast REPLACE [=[			if (!needColor)
			{
				bx::HashMurmur2A hash;]=] [=[			// NUE-PATCH:vk-draw-sampler-fast
			const uint64_t nueSamplerKey = UINT64_C(1) << 63 | uint64_t(_flags) << 16 | lod;
			NueSampler&    nueSampler    = s_nueSampler[(nueSamplerKey * UINT64_C(0x9e3779b97f4a7c15) ) >> 56];

			if (!needColor)
			{
				if (nueSampler.key == nueSamplerKey)
				{
					return nueSampler.sampler;
				}

				bx::HashMurmur2A hash;]=])
    _nue_bgfx_edit("${_f}" vk-draw-sampler-fast-found REPLACE [=[			if (VK_NULL_HANDLE != sampler)
			{
				return sampler;
			}

			const uint32_t cmpFunc]=] [=[			if (VK_NULL_HANDLE != sampler)
			{
				if (!needColor) // NUE-PATCH:vk-draw-sampler-fast-found
				{
					nueSampler = { nueSamplerKey, sampler.vk };
				}

				return sampler;
			}

			const uint32_t cmpFunc]=])
    _nue_bgfx_edit_all("${_f}" vk-draw-sampler-fast-gone 2 "m_samplerBorderColorCache.invalidate();" [=[m_samplerBorderColorCache.invalidate(), nueForgetObjects(); // NUE-PATCH:vk-draw-sampler-fast-gone]=])
    _nue_bgfx_edit("${_f}" vk-draw-views-count BEFORE [=[			m_imageViewCache.add(hashKey, view, _handle.idx);]=] [=[			if (8192 == m_imageViewCache.getCount() ) // NUE-PATCH:vk-draw-views-count: the oldest view makes room, and s_nueView may know it
			{
				bx::memSet(s_nueView, 0, sizeof(s_nueView) );
			}

			++s_nueCount.imageViewsCreated;
]=])
    _nue_bgfx_edit("${_f}" vk-pipeline-save REPLACE [=[			if (0 < dataSize)
			{
				if (length < dataSize)
				{
					cachedData = bx::realloc(g_allocator, cachedData, dataSize);
				}

				VK_CHECK(vkGetPipelineCacheData(m_device, cache, &dataSize, cachedData) );
				g_callback->cacheWrite(hash, cachedData, (uint32_t)dataSize);
			}
]=] [=[			++s_nueCount.pipelinesCreated;

			if (0 < dataSize)
			{ // NUE-PATCH:vk-pipeline-save: what came from the application's cache unchanged is not written back to it (a file per pipeline, on this thread)
				void* nueData = bx::alloc(g_allocator, dataSize);
				VK_CHECK(vkGetPipelineCacheData(m_device, cache, &dataSize, nueData) );

				if (pcci.initialDataSize != dataSize
				||  0 != bx::memCmp(nueData, pcci.pInitialData, dataSize) )
				{
					g_callback->cacheWrite(hash, nueData, (uint32_t)dataSize);
					++s_nueCount.pipelinesSaved;
				}

				bx::free(g_allocator, nueData);
			}
]=])
    _nue_bgfx_edit("${_f}" vk-buffer-update REPLACE [=[		vkCmdCopyBuffer(_commandBuffer, stagingBuffer.m_buffer, m_buffer, 1, &region);

		setMemoryBarrier(
			  _commandBuffer
			, VK_PIPELINE_STAGE_TRANSFER_BIT
			, VK_PIPELINE_STAGE_TRANSFER_BIT
			);
]=] [=[		if (s_nueCopies.add(m_buffer.vk, _offset, _size) ) // NUE-PATCH:vk-buffer-update: a barrier only between copies that write the same bytes; submit() has one after them all
		{
			++s_nueCount.bufferBarriers;
			setMemoryBarrier(
				  _commandBuffer
				, VK_PIPELINE_STAGE_TRANSFER_BIT
				, VK_PIPELINE_STAGE_TRANSFER_BIT
				);
		}

		++s_nueCount.bufferCopies;
		vkCmdCopyBuffer(_commandBuffer, stagingBuffer.m_buffer, m_buffer, 1, &region);
]=])
    _nue_bgfx_edit("${_f}" vk-buffer-update-end REPLACE [=[			, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT
			);

		VkRenderPassBeginInfo rpbi;]=] [=[			, VK_PIPELINE_STAGE_ALL_GRAPHICS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT // NUE-PATCH:vk-buffer-update-end
			);

		VkRenderPassBeginInfo rpbi;]=])
    _nue_bgfx_edit("${_f}" vk-draw-stats BEFORE [=[			submitBlit(bs, BGFX_CONFIG_MAX_VIEWS);]=] [=[			nue::statsDraws(s_nueCount); // NUE-PATCH:vk-draw-stats
			s_nueCount = {};

]=])
    file(WRITE "${_src}/nue_patch.stamp" "${_want}\n")
endfunction()
