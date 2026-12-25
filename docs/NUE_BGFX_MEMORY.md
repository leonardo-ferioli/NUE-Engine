# Proposal: resources in memory chosen by the caller (`bgfx::nue::d3d`, item 10)

Not implemented. This says what Vulkan can do, what is already possible without any of it, and in which order it is worth building.

## What Direct3D 11.X code does

It asks how large a resource is, takes memory itself (`CreatePlacement*`-like calls with an address), and often puts two resources in the same bytes: either because they are never
needed at the same time (render targets of different parts of the frame), or because the same bytes are read as something else (a depth buffer as a colour texture, a buffer as a texture).

## What does not carry over

* **Sizes and layouts.** An image on the PC's or phone's GPU has the size that its driver says, not the console's. A game that packs textures by the console's numbers writes offsets that
  do not fit here. The layer has to answer the size question with this device's numbers, or keep its own table from the console's address to a resource of ours.
* **Reading bytes as another texture.** Vulkan promises nothing about the bytes of an image with optimal tiling. Two images in the same memory can only take turns: what one wrote is
  undefined for the other. Where a game means "the same data in another format" the ways are a view (`TextureFlag::OtherFormats`), `copyTexture` between formats of one size (depth to
  colour included), or a copy through a buffer. All three work today.

## What works today without a new interface

**Buffers in memory of the caller's choice** are one large buffer and offsets. Create a `Buffer` of the arena's size with all the uses it needs; vertex and index buffers, constant buffers,
indirect arguments, copies and views (raw, structured, typed) all take an offset. Two "buffers" may overlap at will, the bytes are the bytes, and with `Memory::Upload` the CPU writes them
through one pointer. Hazards are found per buffer, not per range: a write anywhere in the arena makes the next reader wait. So: one arena for what the CPU writes, others for what the GPU
writes.

## Step 1: the caller's own memory as a buffer

```cpp
struct BufferDesc { ...; void* hostMemory = NULL; };   // Upload: page-aligned memory of the caller instead of new memory
Caps::hostMemoryAlign                                  // 0: the device cannot
```

`VK_EXT_external_memory_host`: the GPU reads the game's own memory, so vertices, indices and constants that the game wrote need no copy at all. The GPU of the development machine has
it (alignment 4096); many phones do not, there the layer copies as now. The alignment is the device's and at least a memory page, which is 16 KB on newer ARM64 systems: never a constant. The caller keeps the memory until the buffer is destroyed and the GPU is done with it. Best gain for the
least work, and nothing in the interface depends on it.

## Step 2: heaps, for targets that take turns

```cpp
struct MemoryNeeds { uint64_t size; uint32_t align; uint32_t kinds; };   // kinds: bits; two resources can share a heap when they have one in common
MemoryNeeds getMemoryNeeds(const TextureDesc& _desc);
MemoryNeeds getMemoryNeeds(const BufferDesc& _desc);

Heap*    createHeap(uint64_t _size, uint32_t _kinds, Memory::Enum _memory = Memory::Gpu);
void     destroy(Heap* _heap);                                            // resources in it keep it alive
Texture* createTexture(const TextureDesc& _desc, Heap* _heap, uint64_t _offset);
Buffer*  createBuffer(const BufferDesc& _desc, Heap* _heap, uint64_t _offset);

/// From here on `_after` owns the memory it shares with others: they finish first, and its content is undefined until it is cleared, discarded or copied to.
void     useMemory(CommandList* _list, Texture* _after);
void     useMemory(CommandList* _list, Buffer* _after);
```

* `kinds` is Vulkan's mask of memory types, cut down to those that fit `_memory`.
* `useMemory` is Direct3D 12's aliasing barrier, with the "before" side found by the renderer: a heap knows what lies in it. In a list it is a barrier from everything that the
  overlapping resources did, and a transition from "undefined". Their state in the lists' books becomes "undefined content" too, so using one of them without `useMemory` can be reported.
* It cannot be automatic: whether a write means "take over" or is a mistake only the caller knows. The layer can call it when a resource is used whose memory something else used last.
* A few images want memory of their own (`VkMemoryDedicatedRequirements`): required ones get `kinds = 0` (no heap), preferred ones are allowed and may cost a little speed on some GPUs.
* Buffers and images in one heap keep `bufferImageGranularity` apart: it goes into `align`.

Cost: about 300 lines in a file of its own (`nue_d3d_vk_heap.cpp`); `Allocation` already carries memory and offset, so textures and buffers do not change. Tests: two targets in one place that
take turns inside a list and across lists, a buffer and a texture in one heap, the sync validation of the Vulkan layer.

Worth it when memory is short, that is on phones and for the large targets of a frame. On a PC giving each resource its own memory is right, if not small.

## Not proposed

Tiled resources (sparse binding) with memory moved page by page: phones do not have it, and no shader that was looked at needs it. It can be added on top of heaps.

## Decision needed

Whether step 1 comes now (the layer has to say if its games' buffers live in page-aligned memory it controls), and whether step 2 waits until a game runs out of memory.
