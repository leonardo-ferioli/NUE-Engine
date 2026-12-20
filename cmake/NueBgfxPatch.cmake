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
    string(FIND "${_content}" "NUE-PATCH:${ID}" _done)
    if(NOT _done EQUAL -1)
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
    _nue_bgfx_pristine("${BGFX_DIR}" ${_stale} bgfx_p.h bgfx.cpp renderer_d3d12.cpp renderer_d3d11.cpp renderer_vk.cpp renderer_mtl.cpp)
    # ---- new files
    file(COPY "${PATCH_DIR}/include/bgfx/nue_native.h" DESTINATION "${BGFX_DIR}/include/bgfx")
    file(COPY "${PATCH_DIR}/src/nue_native_p.h" "${PATCH_DIR}/src/nue_native.cpp" DESTINATION "${_src}")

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
									&& renderArea.m_width  == fb.m_width
									&& renderArea.m_height == fb.m_height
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
				break;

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
				break;

			case VK_ERROR_OUT_OF_DATE_KHR:
#else
			case VK_ERROR_OUT_OF_DATE_KHR:
			case VK_SUBOPTIMAL_KHR:
#endif // BX_PLATFORM_ANDROID
				m_needToRecreateSwapchain = true;
				break;]=])
    file(WRITE "${_src}/nue_patch.stamp" "${_want}\n")
endfunction()
