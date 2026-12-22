# .nuepack

The engine's own resource package: what `nue_pack convert` writes and the engine reads. Memory mappable, several texture variants per platform
class, a chunk index, content hashes and a version. Implemented in `src/assets/nuepack.cpp` (public API in `include/nue/assets.h`, `nue_pack_*`).

Goals: open a pack with a few reads (header + tables) and get any entry without parsing the rest; texture data is stored raw and aligned so it can be
uploaded straight from a mapped file; one pack holds the variants for every platform so a build ships one file; a pack made from a game container
keeps its chunk tree and can be turned back into the game's own `.BUN`/`.LZC`.

All integers little endian. Deterministic: the same input and options give the same bytes (no timestamps, no paths).

## Layout

```
header            128 bytes
entry table       entry_count x 136 bytes            (8 byte aligned)
tree table        tree_count  x 48 bytes             (8 byte aligned; empty for loose-file packs)
string table      NUL terminated names, offset 0 = ""
data blocks       each on a multiple of data_alignment (64); identical blocks are stored once and shared
```

### Header (128 bytes)

| offset | field |
|---|---|
| 0 | u32 magic `0x5045554E` ("NUEP") |
| 4 | u16 version major (1), u16 version minor (1; packs of 1.0 are read as well). A reader refuses another major; a higher minor only adds fields |
| 8 | u32 header size (128) |
| 12 | u32 flags: bit 0 = the pack holds a container tree |
| 16 | u64 file size |
| 24 | u64 entry table offset; 32: u32 entry count; 36: u32 entry size (136) |
| 40 | u64 string table offset; 48: u64 string table size |
| 56 | u64 tree table offset; 64: u32 tree count; 68: u32 tree entry size (56; 48 in version 1.0) |
| 72 | u32 variant mask (bit `1 << nue_pack_variant`) |
| 76 | u32 data alignment (power of two, 64) |
| 80 | u32 string table offset of the source name (free text, e.g. `GlobalB.lzc`) |
| 88 | char game format[24] ("nfs-bun"), 112: char codec[8] ("jdlz" or "") |
| 120 | u32 CRC-32 of this header with this field zero |
| 124 | u32 CRC-32 of everything from the entry table to the end of the string table |

### Entry (136 bytes)

| offset | field |
|---|---|
| 0 | u32 kind (0 blob, 1 texture, 2 texture pack, 3 other) |
| 4 | u32 variant: 0 source, 1 bc, 2 astc, 3 etc2, 4 pvrtc, 5 rgba8 |
| 8 | u32 flags: bit 0 palettised source (indices + 1024 byte palette), bit 1 payload of a tree node |
| 12 | u32 name offset in the string table |
| 16 | u64 name hash (FNV-1a 64 of the lower-cased name; the reader keeps a sorted index by it) |
| 24 | u64 data offset (absolute); 32: u64 stored size; 40: u64 raw size |
| 48 | u32 codec (0 none, 1 JDLZ); 52: u32 CRC-32 of the raw bytes |
| 56 | u32 `nue_tex_format` of the pixels; 60: width; 64: height; 68: depth; 72: mip levels; 76: layers; 80: faces |
| 84 | u32 native format (the game's own code, e.g. the NFS compression byte; 0 when not from a game file) |
| 88 | u32 tree node the entry belongs to (0xFFFFFFFF none); 92: u32 index of the texture inside its owner |
| 96 | u8 SHA-256 of the raw bytes [32] |
| 128 | u64 resource key (the game's name hash) |

Texture entries hold the mip levels back to back, largest first, layers/faces/levels in the order of `nue_tex_image`; they are never compressed, so
`data offset` points at pixels that can be handed to the GPU. Blobs larger than 256 bytes are JDLZ compressed when that makes them at least 16 bytes
smaller. A texture exists once per variant with the same name; a reader asks for a variant and falls back to the others (`nue_pack_entry_find`).

### Tree entry (56 bytes, 48 in version 1.0) - packs made from a game container

| offset | field |
|---|---|
| 0 | u64 id (format specific: the NFS chunk id) |
| 8 | u32 parent node (0xFFFFFFFF root); 12: u32 kind (blob, group, padding, tail); 16: u32 flags (bit 8: payload is generated from the textures); 20: u32 header size |
| 24 | u32 padding alignment; 28: u32 entry holding the payload (0xFFFFFFFF none); 32: u64 payload size; 40: u32 name offset or 0xFFFFFFFF |
| 48 | u64 offset of the payload in the original file (version 1.1; in 1.0 packs the reader derives it by laying the nodes out one after the other, children starting at their parent's payload, which is exact for chunk streams) |

Nodes are in pre-order, as in the container. Padding made of zeros has no entry (its size is enough); the pixel data chunk of a texture pack has none
either: it is generated from the textures.

## Variants

`nue_pack_variant`: **source** keeps the pixels as the game file had them (DXT blocks, BGRA8, palettised indices + palette) so the pack can be exported
back losslessly; **bc** desktop, **astc** Android/Apple (ASTC LDR), **etc2**, **pvrtc** (old Apple GPUs), **rgba8** universal fallback. The target
format of each variant comes from the texture module's planner for the matching device class (`nue_tex_make_plan`, `docs/TEXTURE.md`), so the choices
follow the same rules as the runtime. When a variant equals the source bytes (BC for DXT sources) the data is stored once. `--max-dim` drops top mip
levels in the non-source variants. A texture that cannot be transcoded for a variant is stored as RGBA8 there and the conversion returns
`NUE_OK_PARTIAL`.

## Choosing a variant for a device

`nue_pack_variant_for_caps(caps)` returns the first of bc, astc, etc2, pvrtc whose representative formats (BC1 and BC3, ASTC 4x4, ETC2 RGB8 and RGBA8, PVRTC1
4bpp) the capabilities mark as sampled and filtered, else rgba8; `nue_pack_mount_create_for_caps` mounts a pack with that choice. The caps are the ones the
texture module already keeps (`nue_tex_caps_for_class` presets, `nue_tex_caps_from_gpu_caps`, `nue_tex_context_get_caps`). `tests/assets/test_vfs_pack.cpp`
builds a package with every variant of a smooth 128x128 texture, writes it through the VFS (`user:` root), mounts it for five GPU families, reads it with
asynchronous reads and decodes the variant with the texture module: desktop (BC7, 47 dB), Android ASTC (ASTC 4x4, 47 dB), Android ETC2 (48 dB), Apple PVRTC
(PVRTC1 4bpp, 27 dB), software (RGBA8). The transcoding policy of the converter is the texture module's planner with `NUE_TEX_POLICY_COMPRESS_RAW`, so an
uncompressed source (BGRA8, RGBA8 images) is compressed for every platform variant.

## Reading

- `nue_pack_open_file` reads header and tables; entry data is read on demand with positioned reads. `NUE_PACK_OPEN_MAP` maps the file instead and
  uncompressed entries are returned as pointers into the mapping. `nue_pack_open_memory` works on any buffer.
- Opening checks the magic, the version, both CRCs, that every table and entry lies inside the file, alignment, sizes and tree links. Damaged files
  give `NUE_ERR_CORRUPT` (`NUE_ERR_VERSION_MISMATCH` for another major); `NUE_PACK_OPEN_VERIFY` / `nue_pack_verify` also check every entry's SHA-256 and CRC.
  Of 400 random single bit flips in a test pack, all but the unused alignment bytes were caught.
- `nue_pack_export_container` rebuilds the game container (needs the tree and a registered format) from the source variant; writing it gives the
  original `.BUN` byte for byte (tested on all 70 game files and on the car packs). The nodes keep the offsets they had in the original file, which structures such
  as the car texture pack descriptors (absolute offsets of their blobs) need. Payloads are read from the pack on demand (a compressed entry is decoded once and the
  last one is kept), so nothing is copied up front; the pack is reference counted and stays alive as long as an exported container uses it. Textures of layouts the
  writer does not rebuild (read only, like the car packs) are not re-applied: their bytes are in the tree. Writing with the pack's codec recompresses with the engine's encoder, so an `.LZC`
  produced this way is equivalent, not identical, to the game's original.

## Ranges, lookup by content, catalog

- `nue_asset_container_write_range(container, flags, offset, buffer, size, &written, &total)` produces bytes `[offset, offset + size)` of what the writer would
  write, without keeping the rest. The NFS writer asks the sink (`nue_asset_sink_discards`) whether it needs the next bytes and skips every chunk, filler and texture
  block outside the range, so reading 4 KiB out of a 120 MB `STREAML4R*.BUN` rebuilt from a pack reads only what lies in that range plus the chunk headers around it
  (cost proportional to the number of chunks, not to the file size). Keep the exported container open and call it for every read.
- `nue_pack_entry_find_by_content(pack, sha256 | NULL, crc32, raw_size, variant)` finds the entry with those raw bytes and returns the entry of the same resource in
  the preferred variant (`nue_pack_entry_sibling` does the second step alone): the DXT chain a game unlocked gives the ASTC / ETC2 / BC data of the same texture.
- `nue_pack_catalog_*` keeps the content index of many packs without opening them again: `add` reads only header and tables of a pack and records the texture entries
  (SHA-256, CRC-32, size, name hash, variant); `find` answers like `find_by_content` and tells which pack; `save` / `load` write the catalog as a `.nuecat` file
  (magic `NUEC`, version 1.0, pack paths, 64 byte records, CRC-32 of the file) that is checked on load.

## Level index (`.nuepackindex`)

A game that only sees the bytes it uploads (a Direct3D 9 layer sees `CreateTexture` and the bytes of each locked mip level, never a file name) can still use the
GPU data a package holds. The level index maps the content of ONE mip level to the same level in the package's ASTC 4x4 variant:

* key: CRC-32 (zlib) of the level's DXT bytes exactly as the game uploads them (the blocks of that level, tightly packed, no padding), width and height of the
  level, Direct3D format code (`'DXT1'`, `'DXT3'`, `'DXT5'` = `NUE_D3DFMT_*`). It is per level, not per chain, so a texture created with fewer levels (the game
  skips the top ones) still hits.
* value: the level's ASTC 4x4 blocks inside the package file (absolute offset, size) and the level's own DXT bytes inside the same package (the SOURCE variant:
  the byte compare that tells two levels with the same CRC apart), plus the first 8 bytes of the level's SHA-256.

Build it once, offline, over the packages of a folder: `nue_pack levelindex PACK_ROOT -o FILE.nuepackindex` (`nue_level_index_build`). The packages must have been
made with `NUE_PACK_CONVERT_ASTC_4X4` (`nue_pack convert ... --target astc --astc-4x4`), which makes the ASTC variant ASTC 4x4 UNORM (linear) for every texture, every
mip level of the source converted on its own, and keeps DXT1 punch-through alpha exact: the ASTC level is decoded and every texel whose source alpha is 0 or 255
must have exactly that alpha; if not, the texture is encoded again with `NUE_TEX_ENC_PUNCHTHROUGH | NUE_TEX_ENC_ALPHA_WEIGHT` at the best quality, and if it
still fails the variant of that texture is RGBA8 (not indexed: the host decodes the DXT itself, exactly) and the conversion reports `NUE_OK_PARTIAL`. Textures of
a package that have no ASTC 4x4 variant of their own size and levels are counted by the writer (`textures_without_astc4x4`) and left out. The file is deterministic
(packages in the byte order of their relative paths, textures in entry order, levels top down; the same level content in several textures is stored once).

At run time the file is mapped (a file in an OBB, read by offset or mapped) and opened with `nue_level_index_open_memory` / `_open_file` (`NUE_LEVEL_INDEX_MAP`):
only the header and a bounds check of the tables are read (`NUE_LEVEL_INDEX_VERIFY` also checks the CRC-32 of the whole file). Packages are NOT opened: the host
gives the bytes of a package (a mapped file) with `nue_level_index_set_resolver` (called at most once per package, from the first lookup that needs it, then cached)
or `nue_level_index_bind_pack`; `nue_level_index_map_packs_from(index, dir)` is a resolver that maps `<dir>/<relative path>`. The bytes are checked against the index
(size and the header / table checksums of the package) and a package that is not the indexed one is refused. A hit points INTO those bytes (`hit.data` is the
level's ASTC blocks): the pointers are valid as long as the host keeps the package mapped, and the index must not be closed first. `nue_level_index_find` is a hash probe:
no allocation, no lock once the package was resolved, any thread, a few hundred nanoseconds at most (printed by the test and by `nue_pack levelcheck`).
Passing `confirm_bytes` also compares the SHA-256 prefix and the DXT bytes with the package's copy; `nue_level_index_confirm(hit, bytes, size)` does the same after the fact.

File layout (little endian, 8-byte aligned tables):

| offset | size | field |
|---|---|---|
| 0 | 4 | magic `NUXI` (0x4958554E) |
| 4 | 2+2 | version major (1), minor (0) |
| 8 | 4 | header size (96) |
| 16 | 8 | file size |
| 24 | 4+4 | pack count, record count |
| 32 | 8 | pack table offset (32-byte entries) |
| 40 | 8 | string table offset; 48: 4 string table size; 52: 4 hash slot count (power of two, at least twice the records) |
| 56 | 8 | record table offset (48-byte records); 64: 8 hash table offset (u32 record index per slot, 0xFFFFFFFF empty, linear probing) |
| 72 | 4 | `nue_tex_format` of the ASTC variant (ASTC 4x4 UNORM) |
| 88 | 4 | CRC-32 of the whole file with this field as zero |

Pack entry (32 bytes): u32 name offset into the string table (relative path, `/` separators, NUL terminated), u32 name length, u64 package file size, u32 package
header CRC (the one stored at offset 120 of the package), u32 package table CRC (offset 124). Record (48 bytes): u32 CRC-32, u16 width, u16 height, u32 D3D format, u32
pack index, u64 offset of the ASTC level in the package, u64 offset of the DXT level in the package, u32 ASTC size, u32 DXT size, u64 SHA-256 prefix. Slot of a key:
`mix(crc, width, height, format) & (slots - 1)`, with the `mix` function of `src/assets/levelindex.cpp`.

## Mount (storage source)

`nue_pack_mount_create(ctx, path, preferred_variant)` makes a read-only named source: `nue_pack_file_open(mount, "PACK/TEXTURE")`, `nue_pack_file_read_at`,
and `nue_pack_file_read_async`, which for entries stored raw in a pack on disk is a real `nue_io_read_async` on the pack file (poll/wait/release with the
`nue_io_*` functions); entries that had to be decoded (JDLZ) or live in memory are read before the call returns (`*out_request == 0`, callback already
called). `nue_pack_mount_create_container` does the same for an opened `.BUN`/`.LZC` (`node/<index>` payloads, `<texture>.dds`).
Plugging the mount into the VFS paths themselves (`nue_file_open("pack:...")`) needs a hook in the core VFS: see `docs/REQUESTS_assets.md`.

## Versioning

Major 1. Compatible additions (new entry kinds, variants, flags) raise the minor; a reader ignores kinds and variants it does not know. A change of any
existing field's meaning or size raises the major.
