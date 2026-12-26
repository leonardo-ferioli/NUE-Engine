# Requests of legacy_d3d11x to other areas

## To `third_party/nue_bgfx` (2026-12-25)

**A `Shared` texture read by a bgfx draw is in the wrong layout in two cases.** Neither stops this layer any more: `BgfxScreen` avoids both.

bgfx moves every external texture to `SHADER_READ_ONLY_OPTIMAL` when it starts a command buffer and to `GENERAL` when it sends it (`m_external`). Outside of that:

1. *First frame.* The handle of `getBgfxTexture` is created after the command buffer was started, so the first draw that samples it makes the transition in the middle of a render pass
   (`VUID-vkCmdPipelineBarrier-None-07889`). A handle made and drawn with once per frame does that in every frame.
2. *Destroying the handle.* `TextureVK::destroy` takes the texture out of `m_external` before the command buffer is sent, so nobody brings the image back to `GENERAL`, which is where
   `nue_d3d` expects it (`VUID-VkImageMemoryBarrier-oldLayout-01197` at its next use).

Suggestion: for images `vulkanIsShared` knows, let `m_sampledLayout` be `VK_IMAGE_LAYOUT_GENERAL` too (one line beside `NUE-PATCH:vk-d3d-shared` in `createImages`, after `m_sampledLayout` is
set). Then bgfx never moves them. A test: `shared_with_bgfx` with a draw that samples the texture instead of a blit, a new handle in every round, with the validation layer.
AMD's driver on Windows shows the right picture in spite of the errors; a tile based GPU may not.
