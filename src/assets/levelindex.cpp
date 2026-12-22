// Level index: content of one mip level (CRC-32, size, Direct3D format) -> the same level as ASTC 4x4 blocks inside a package. Writer (offline, over a folder of
// packages) and reader (mapped file, hash probe, no allocation). Layout in docs/NUEPACK.md, section "Level index".
#include "internal.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <tuple>

using namespace nuea;

namespace {

constexpr uint32_t kMagic = 0x4958554Eu;                  // "NUXI"
constexpr uint32_t kHeaderSize = 96, kPackSize = 32, kRecordSize = 48;
constexpr uint32_t kEmptySlot = 0xFFFFFFFFu;
const uint8_t* const kFailed = reinterpret_cast<const uint8_t*>(uintptr_t(1));

inline uint32_t key_hash(uint32_t crc, uint32_t w, uint32_t h, uint32_t fmt) {
    uint32_t x = crc ^ (w * 0x9E3779B1u) ^ (h * 0x85EBCA77u) ^ (fmt * 0xC2B2AE3Du);
    x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; x *= 0x297A2D39u; x ^= x >> 15;
    return x;
}

uint32_t d3d_code(nue_tex_format f) {
    switch (f) {
        case NUE_TEX_BC1_UNORM: return NUE_D3DFMT_DXT1;
        case NUE_TEX_BC2_UNORM: return NUE_D3DFMT_DXT3;
        case NUE_TEX_BC3_UNORM: return NUE_D3DFMT_DXT5;
        default: return 0;
    }
}

struct Rec {
    uint32_t crc, fmt, pack, astc_size, dxt_size;
    uint16_t w, h;
    uint64_t astc_off, dxt_off, sha64;
};

struct PackInfo { std::string path; uint64_t size; uint32_t header_crc, tables_crc; };

void encode_rec(const Rec& r, uint8_t* p) {
    std::memset(p, 0, kRecordSize);
    wr32(p + 0, r.crc); wr16(p + 4, r.w); wr16(p + 6, r.h); wr32(p + 8, r.fmt); wr32(p + 12, r.pack);
    wr64(p + 16, r.astc_off); wr64(p + 24, r.dxt_off); wr32(p + 32, r.astc_size); wr32(p + 36, r.dxt_size); wr64(p + 40, r.sha64);
}

// ---------------------------------------------------------------------------------------------------- listing the packages
struct Lister { std::vector<std::string>* out; std::string dir; std::string rel; std::vector<std::string> subdirs; };

nue_bool NUE_CALL list_cb(void* user, const nue_dir_entry* e) {
    Lister* l = static_cast<Lister*>(user);
    const std::string name = e->name;
    if (e->kind == NUE_ENTRY_DIRECTORY) l->subdirs.push_back(name);
    else if (e->kind == NUE_ENTRY_FILE && name.size() > 8 && iequals(name.c_str() + name.size() - 8, ".nuepack")) l->out->push_back(l->rel.empty() ? name : l->rel + "/" + name);
    return NUE_TRUE;
}

void list_packs(const std::string& root, const std::string& rel, std::vector<std::string>* out) {
    Lister l{out, root + (rel.empty() ? "" : "/" + rel), rel, {}};
    nue_vfs_list(l.dir.c_str(), list_cb, &l);
    for (const std::string& d : l.subdirs) list_packs(root, rel.empty() ? d : rel + "/" + d, out);
}

}  // namespace

// ======================================================================================================== writer
NUE_ASSETS_API nue_result NUE_CALL nue_level_index_build(nue_assets_context ctx, const nue_level_index_build_desc* desc, nue_level_index_build_stats* out_stats) {
    Ctx* x = ctx_of(ctx);
    if (!x || !desc || !desc->pack_root || !desc->output_path) return NUE_ERR_INVALID_ARGUMENT;
    nue_level_index_build_stats st;
    NUE_STRUCT_INIT(&st);
    std::vector<std::string> rels;
    list_packs(desc->pack_root, "", &rels);
    std::sort(rels.begin(), rels.end());
    if (rels.empty()) { nue_set_last_error("level index: no .nuepack files under '%s'", desc->pack_root); return NUE_ERR_NOT_FOUND; }

    std::vector<PackInfo> packs;
    std::vector<Rec> recs;
    std::map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t, uint64_t>, size_t> seen;     // (crc, w, h, fmt, sha64) -> record
    std::map<std::tuple<uint32_t, uint32_t, uint32_t, uint32_t>, uint32_t> keys;             // (crc, w, h, fmt) -> number of distinct contents
    for (const std::string& rel : rels) {
        const std::string full = std::string(desc->pack_root) + "/" + rel;
        nue_pack pack = nullptr;
        nue_result r = nue_pack_open_file(ctx, full.c_str(), NUE_PACK_OPEN_MAP, &pack);
        if (r < 0) { nue_set_last_error("level index: cannot open '%s'", full.c_str()); return r; }
        PackInfo pi;
        pi.path = rel;
        {
            nue_file f = 0;
            uint8_t h[128] = {0};
            size_t got = 0;
            if (nue_file_open(full.c_str(), NUE_OPEN_READ, &f) < 0) { nue_pack_close(pack); return NUE_ERR_IO; }
            nue_file_size(f, &pi.size);
            nue_file_read_at(f, 0, h, sizeof(h), &got);
            nue_file_close(f);
            pi.header_crc = rd32(h + 120);
            pi.tables_crc = rd32(h + 124);
        }
        const uint32_t pack_index = uint32_t(packs.size());
        ++st.packs;
        bool used = false;
        const uint32_t n = nue_pack_entry_count(pack);
        for (uint32_t i = 0; i < n; ++i) {
            nue_pack_entry_info e;
            NUE_STRUCT_INIT(&e);
            nue_pack_entry_get(pack, i, &e);
            if (e.kind != NUE_ASSET_RES_TEXTURE || e.variant != NUE_PACK_VARIANT_SOURCE || (e.flags & NUE_PACK_ENTRY_PALETTED)) continue;
            const uint32_t code = d3d_code(nue_tex_format(e.tex_format));
            if (!code || e.layers > 1 || e.faces > 1 || e.depth > 1 || e.width > 65535 || e.height > 65535) continue;
            ++st.textures;
            const uint32_t ai = nue_pack_entry_sibling(pack, i, NUE_PACK_VARIANT_ASTC);
            nue_pack_entry_info a;
            NUE_STRUCT_INIT(&a);
            if (ai == NUE_ASSET_NO_NODE || nue_pack_entry_get(pack, ai, &a) < 0 || a.tex_format != uint32_t(NUE_TEX_ASTC_4x4_UNORM) || a.codec != 0 || a.width != e.width ||
                a.height != e.height || a.mip_levels != e.mip_levels) { ++st.textures_without_astc4x4; continue; }
            // level geometry of both chains
            uint64_t src_total = 0, astc_total = 0;
            for (uint32_t l = 0; l < e.mip_levels; ++l) {
                const uint32_t lw = nue_tex_mip_extent(e.width, l), lh = nue_tex_mip_extent(e.height, l);
                src_total += nue_tex_level_size(nue_tex_format(e.tex_format), lw, lh, 1);
                astc_total += nue_tex_level_size(NUE_TEX_ASTC_4x4_UNORM, lw, lh, 1);
            }
            if (src_total != e.raw_size || astc_total != a.raw_size || e.codec != 0) { ++st.textures_without_astc4x4; continue; }
            const void* data = nullptr;
            size_t size = 0;
            nue_bool owned = NUE_FALSE;
            if (nue_pack_entry_data(pack, i, &data, &size, &owned) < 0) { ++st.textures_without_astc4x4; continue; }
            uint64_t so = 0, ao = 0;
            for (uint32_t l = 0; l < e.mip_levels; ++l) {
                const uint32_t lw = nue_tex_mip_extent(e.width, l), lh = nue_tex_mip_extent(e.height, l);
                const uint64_t ss = nue_tex_level_size(nue_tex_format(e.tex_format), lw, lh, 1), as = nue_tex_level_size(NUE_TEX_ASTC_4x4_UNORM, lw, lh, 1);
                const uint8_t* bytes = static_cast<const uint8_t*>(data) + so;
                uint8_t sha[32];
                nue_sha256(bytes, size_t(ss), sha);
                Rec rec;
                rec.crc = nue_crc32(0, bytes, size_t(ss)); rec.fmt = code; rec.pack = pack_index; rec.w = uint16_t(lw); rec.h = uint16_t(lh);
                rec.astc_off = a.offset + ao; rec.astc_size = uint32_t(as); rec.dxt_off = e.offset + so; rec.dxt_size = uint32_t(ss); rec.sha64 = rd64(sha);
                ++st.levels;
                auto sk = std::make_tuple(rec.crc, uint32_t(rec.w), uint32_t(rec.h), rec.fmt, rec.sha64);
                if (seen.find(sk) == seen.end()) {
                    seen[sk] = recs.size();
                    recs.push_back(rec);
                    if (++keys[std::make_tuple(rec.crc, uint32_t(rec.w), uint32_t(rec.h), rec.fmt)] > 1) ++st.key_collisions;
                    used = true;
                }
                so += ss;
                ao += as;
            }
            if (owned) nue_free(const_cast<void*>(data));
            ++st.textures_indexed;
        }
        nue_pack_close(pack);
        // a package none of whose levels is new still keeps its slot (stable pack numbers); it just has no records
        (void)used;
        packs.push_back(pi);
    }
    st.levels_stored = recs.size();

    // file
    std::string strings(1, '\0');
    std::vector<uint32_t> name_off(packs.size());
    for (size_t i = 0; i < packs.size(); ++i) { name_off[i] = uint32_t(strings.size()); strings += packs[i].path; strings.push_back('\0'); }
    uint32_t slots = 16;
    while (slots < recs.size() * 2) slots <<= 1;
    const uint64_t packs_off = kHeaderSize;
    const uint64_t strings_off = packs_off + packs.size() * kPackSize;
    const uint64_t records_off = nuea::align_up(strings_off + strings.size(), 8);
    const uint64_t hash_off = records_off + recs.size() * kRecordSize;
    const uint64_t file_size = nuea::align_up(hash_off + uint64_t(slots) * 4, 8);
    std::vector<uint8_t> f(size_t(file_size), 0);
    wr32(f.data(), kMagic);
    wr16(f.data() + 4, 1); wr16(f.data() + 6, 0);
    wr32(f.data() + 8, kHeaderSize);
    wr64(f.data() + 16, file_size);
    wr32(f.data() + 24, uint32_t(packs.size())); wr32(f.data() + 28, uint32_t(recs.size()));
    wr64(f.data() + 32, packs_off); wr64(f.data() + 40, strings_off); wr32(f.data() + 48, uint32_t(strings.size())); wr32(f.data() + 52, slots);
    wr64(f.data() + 56, records_off); wr64(f.data() + 64, hash_off);
    wr32(f.data() + 72, uint32_t(NUE_TEX_ASTC_4x4_UNORM));
    for (size_t i = 0; i < packs.size(); ++i) {
        uint8_t* p = f.data() + packs_off + i * kPackSize;
        wr32(p, name_off[i]); wr32(p + 4, uint32_t(packs[i].path.size())); wr64(p + 8, packs[i].size); wr32(p + 16, packs[i].header_crc); wr32(p + 20, packs[i].tables_crc);
    }
    std::memcpy(f.data() + strings_off, strings.data(), strings.size());
    uint8_t* hash = f.data() + hash_off;
    std::memset(hash, 0xFF, size_t(slots) * 4);
    for (size_t i = 0; i < recs.size(); ++i) {
        encode_rec(recs[i], f.data() + records_off + i * kRecordSize);
        uint32_t slot = key_hash(recs[i].crc, recs[i].w, recs[i].h, recs[i].fmt) & (slots - 1);
        while (rd32(hash + size_t(slot) * 4) != kEmptySlot) slot = (slot + 1) & (slots - 1);
        wr32(hash + size_t(slot) * 4, uint32_t(i));
    }
    wr32(f.data() + 88, nue_crc32(0, f.data(), f.size()));        // the field itself is zero while the checksum is computed
    nue_result r = nue_file_save(desc->output_path, f.data(), f.size());
    if (r < 0) { nue_set_last_error("level index: cannot write '%s'", desc->output_path); return r; }
    st.bytes_written = f.size();
    if (out_stats) std::memcpy(out_stats, &st, std::min<size_t>(out_stats->struct_size ? out_stats->struct_size : sizeof(st), sizeof(st)));
    return st.textures_without_astc4x4 ? NUE_OK_PARTIAL : NUE_OK;
}

// ======================================================================================================== reader
struct nue_level_index_s {
    Ctx* ctx = nullptr;
    const uint8_t* base = nullptr;
    uint64_t size = 0;
    Buffer owned;
    nue_file file = 0;
    nue_file_map_info map{};
    bool mapped = false;
    uint32_t pack_count = 0, record_count = 0, slots = 0;
    const uint8_t *packs = nullptr, *strings = nullptr, *records = nullptr, *hash = nullptr;
    uint64_t strings_size = 0;
    std::unique_ptr<std::atomic<const uint8_t*>[]> bases;
    nue_level_pack_resolver resolver = nullptr;
    void* resolver_user = nullptr;
    std::mutex m;
    std::string map_dir;
    std::vector<std::pair<nue_file, nue_file_map_info>> mappings;      // packages mapped by map_packs_from
    ~nue_level_index_s() {
        for (auto& mp : mappings) { nue_file_unmap(mp.first, &mp.second); nue_file_close(mp.first); }
        if (mapped) nue_file_unmap(file, &map);
        if (file) nue_file_close(file);
    }
    const uint8_t* pack_entry(uint32_t i) const { return packs + size_t(i) * kPackSize; }
    uint64_t pack_size(uint32_t i) const { return rd64(pack_entry(i) + 8); }
    const char* pack_name(uint32_t i) const { return reinterpret_cast<const char*>(strings) + rd32(pack_entry(i)); }
};

namespace {

nue_level_index_s* ix(nue_level_index i) { return reinterpret_cast<nue_level_index_s*>(i); }

nue_result parse_index(nue_level_index_s* x, uint32_t flags) {
    const uint8_t* d = x->base;
    if (x->size < kHeaderSize || rd32(d) != kMagic) { nue_set_last_error("level index: bad magic"); return NUE_ERR_CORRUPT; }
    if (rd16(d + 4) != 1) { nue_set_last_error("level index: version %u is not supported", unsigned(rd16(d + 4))); return NUE_ERR_VERSION_MISMATCH; }
    if (rd32(d + 8) != kHeaderSize || rd64(d + 16) != x->size) { nue_set_last_error("level index: size mismatch"); return NUE_ERR_CORRUPT; }
    x->pack_count = rd32(d + 24); x->record_count = rd32(d + 28); x->slots = rd32(d + 52);
    const uint64_t packs_off = rd64(d + 32), strings_off = rd64(d + 40), records_off = rd64(d + 56), hash_off = rd64(d + 64);
    x->strings_size = rd32(d + 48);
    uint64_t pe, se, re, he, t;
    if (!nuea::is_pow2(x->slots) || !mul_ok(x->pack_count, kPackSize, &t) || !add_ok(packs_off, t, &pe) || !add_ok(strings_off, x->strings_size, &se) ||
        !mul_ok(x->record_count, kRecordSize, &t) || !add_ok(records_off, t, &re) || !add_ok(hash_off, uint64_t(x->slots) * 4, &he) ||
        packs_off < kHeaderSize || pe > strings_off || se > x->size || re > hash_off || he > x->size || records_off < se || x->slots < x->record_count) {
        nue_set_last_error("level index: tables outside the file");
        return NUE_ERR_CORRUPT;
    }
    if (flags & NUE_LEVEL_INDEX_VERIFY) {
        const uint8_t zero[4] = {0, 0, 0, 0};                      // the checksum field counts as zero
        uint32_t c = nue_crc32(0, d, 88);
        c = nue_crc32(c, zero, 4);
        c = nue_crc32(c, d + 92, size_t(x->size - 92));
        if (c != rd32(d + 88)) { nue_set_last_error("level index: checksum mismatch"); return NUE_ERR_CORRUPT; }
    }
    x->packs = d + packs_off; x->strings = d + strings_off; x->records = d + records_off; x->hash = d + hash_off;
    if (x->strings_size == 0 || x->strings[x->strings_size - 1] != 0) return NUE_ERR_CORRUPT;
    for (uint32_t i = 0; i < x->pack_count; ++i) {
        const uint8_t* p = x->pack_entry(i);
        if (rd32(p) >= x->strings_size) return NUE_ERR_CORRUPT;
    }
    // every record must point inside its package, every slot at a record: checked once here so that lookups need no checks of the file's own data
    for (uint32_t i = 0; i < x->record_count; ++i) {
        const uint8_t* r = x->records + size_t(i) * kRecordSize;
        const uint32_t pk = rd32(r + 12);
        if (pk >= x->pack_count) return NUE_ERR_CORRUPT;
        const uint64_t ps = x->pack_size(pk), ao = rd64(r + 16), as = rd32(r + 32), dobj = rd64(r + 24), ds = rd32(r + 36);
        if (ao + as < ao || ao + as > ps || (dobj && (dobj + ds < dobj || dobj + ds > ps))) return NUE_ERR_CORRUPT;
    }
    for (uint32_t s = 0; s < x->slots; ++s) {
        const uint32_t v = rd32(x->hash + size_t(s) * 4);
        if (v != kEmptySlot && v >= x->record_count) return NUE_ERR_CORRUPT;
    }
    x->bases.reset(new std::atomic<const uint8_t*>[x->pack_count ? x->pack_count : 1]);
    for (uint32_t i = 0; i < x->pack_count; ++i) x->bases[i].store(nullptr);
    return NUE_OK;
}

// the bytes given for a package must be the package that was indexed
bool pack_matches(const nue_level_index_s* x, uint32_t pack, const uint8_t* bytes, uint64_t size) {
    const uint8_t* p = x->pack_entry(pack);
    return size == rd64(p + 8) && size >= 128 && rd32(bytes) == NUE_PACK_MAGIC && rd32(bytes + 120) == rd32(p + 16) && rd32(bytes + 124) == rd32(p + 20);
}

const uint8_t* pack_base(nue_level_index_s* x, uint32_t pack) {
    const uint8_t* b = x->bases[pack].load(std::memory_order_acquire);
    if (b) return b == kFailed ? nullptr : b;
    std::lock_guard<std::mutex> lock(x->m);
    b = x->bases[pack].load(std::memory_order_acquire);
    if (b) return b == kFailed ? nullptr : b;
    const uint8_t* got = nullptr;
    if (x->resolver) {
        uint64_t size = 0;
        const void* p = x->resolver(x->resolver_user, pack, x->pack_name(pack), &size);
        if (p && pack_matches(x, pack, static_cast<const uint8_t*>(p), size)) got = static_cast<const uint8_t*>(p);
        else if (p) nue_set_last_error("level index: '%s' is not the package that was indexed", x->pack_name(pack));
    }
    x->bases[pack].store(got ? got : kFailed, std::memory_order_release);
    return got;
}

const void* NUE_CALL map_resolver(void* user, uint32_t pack, const char* rel, uint64_t* out_size) {
    nue_level_index_s* x = static_cast<nue_level_index_s*>(user);
    const std::string path = x->map_dir + "/" + rel;
    nue_file f = 0;
    if (nue_file_open(path.c_str(), NUE_OPEN_READ | NUE_OPEN_RANDOM, &f) < 0) return nullptr;
    nue_file_map_info mi;
    NUE_STRUCT_INIT(&mi);
    if (nue_file_map(f, 0, 0, &mi) < 0) { nue_file_close(f); return nullptr; }
    (void)pack;
    x->mappings.push_back({f, mi});                                 // called under the index's mutex
    *out_size = mi.size;
    return mi.data;
}

}  // namespace

NUE_ASSETS_API nue_result NUE_CALL nue_level_index_open_memory(nue_assets_context ctx, const void* data, size_t size, uint32_t flags, nue_level_index* out) {
    if (!ctx || !out || (!data && size)) return NUE_ERR_INVALID_ARGUMENT;
    *out = nullptr;
    std::unique_ptr<nue_level_index_s> x(new nue_level_index_s());
    x->ctx = ctx_of(ctx);
    x->base = static_cast<const uint8_t*>(data);
    x->size = size;
    nue_result r = parse_index(x.get(), flags);
    if (r < 0) return r;
    *out = reinterpret_cast<nue_level_index>(x.release());
    return NUE_OK;
}

NUE_ASSETS_API nue_result NUE_CALL nue_level_index_open_file(nue_assets_context ctx, const char* path, uint32_t flags, nue_level_index* out) {
    if (!ctx || !path || !out) return NUE_ERR_INVALID_ARGUMENT;
    *out = nullptr;
    std::unique_ptr<nue_level_index_s> x(new nue_level_index_s());
    x->ctx = ctx_of(ctx);
    nue_result r = nue_file_open(path, NUE_OPEN_READ | NUE_OPEN_RANDOM, &x->file);
    if (r < 0) { nue_set_last_error("level index: cannot open '%s'", path); return r; }
    if (flags & NUE_LEVEL_INDEX_MAP) {
        NUE_STRUCT_INIT(&x->map);
        r = nue_file_map(x->file, 0, 0, &x->map);
        if (r < 0) return r;
        x->mapped = true;
        x->base = static_cast<const uint8_t*>(x->map.data);
        x->size = x->map.size;
    } else {
        uint64_t sz = 0;
        nue_file_size(x->file, &sz);
        r = x->owned.alloc(x->ctx, size_t(sz));
        if (r < 0) return r;
        size_t got = 0;
        r = nue_file_read_at(x->file, 0, x->owned.data(), x->owned.size(), &got);
        if (r < 0 && r != NUE_ERR_END_OF_DATA) return r;
        if (got != sz) return NUE_ERR_IO;
        x->base = x->owned.data();
        x->size = sz;
    }
    r = parse_index(x.get(), flags);
    if (r < 0) return r;
    *out = reinterpret_cast<nue_level_index>(x.release());
    return NUE_OK;
}

NUE_ASSETS_API void NUE_CALL nue_level_index_close(nue_level_index index) { delete ix(index); }
NUE_ASSETS_API uint32_t NUE_CALL nue_level_index_pack_count(nue_level_index index) { return index ? ix(index)->pack_count : 0; }
NUE_ASSETS_API const char* NUE_CALL nue_level_index_pack_path(nue_level_index index, uint32_t pack) { nue_level_index_s* x = ix(index); return x && pack < x->pack_count ? x->pack_name(pack) : nullptr; }
NUE_ASSETS_API uint64_t NUE_CALL nue_level_index_pack_size(nue_level_index index, uint32_t pack) { nue_level_index_s* x = ix(index); return x && pack < x->pack_count ? x->pack_size(pack) : 0; }
NUE_ASSETS_API uint64_t NUE_CALL nue_level_index_record_count(nue_level_index index) { return index ? ix(index)->record_count : 0; }

NUE_ASSETS_API nue_result NUE_CALL nue_level_index_set_resolver(nue_level_index index, nue_level_pack_resolver resolver, void* userdata) {
    nue_level_index_s* x = ix(index);
    if (!x) return NUE_ERR_INVALID_ARGUMENT;
    std::lock_guard<std::mutex> lock(x->m);
    x->resolver = resolver;
    x->resolver_user = userdata;
    for (uint32_t i = 0; i < x->pack_count; ++i) if (x->bases[i].load() == kFailed) x->bases[i].store(nullptr);      // a new resolver gets another try
    return NUE_OK;
}

NUE_ASSETS_API nue_result NUE_CALL nue_level_index_bind_pack(nue_level_index index, uint32_t pack, const void* bytes, uint64_t size) {
    nue_level_index_s* x = ix(index);
    if (!x || pack >= x->pack_count || !bytes) return NUE_ERR_INVALID_ARGUMENT;
    if (!pack_matches(x, pack, static_cast<const uint8_t*>(bytes), size)) { nue_set_last_error("level index: these bytes are not the package '%s'", x->pack_name(pack)); return NUE_ERR_CORRUPT; }
    x->bases[pack].store(static_cast<const uint8_t*>(bytes), std::memory_order_release);
    return NUE_OK;
}

NUE_ASSETS_API nue_result NUE_CALL nue_level_index_map_packs_from(nue_level_index index, const char* base_dir) {
    nue_level_index_s* x = ix(index);
    if (!x || !base_dir) return NUE_ERR_INVALID_ARGUMENT;
    {
        std::lock_guard<std::mutex> lock(x->m);
        x->map_dir = base_dir;
    }
    return nue_level_index_set_resolver(index, map_resolver, x);
}

NUE_ASSETS_API nue_bool NUE_CALL nue_level_index_find(nue_level_index index, const nue_level_key* key, const void* confirm_bytes, size_t confirm_size, nue_level_hit* out) {
    nue_level_index_s* x = ix(index);
    if (!x || !key || !out) return NUE_FALSE;
    uint64_t sha = 0;
    if (confirm_bytes) { uint8_t d[32]; nue_sha256(confirm_bytes, confirm_size, d); sha = rd64(d); }
    const uint32_t mask = x->slots - 1;
    uint32_t slot = key_hash(key->crc32, key->width, key->height, key->d3d_format) & mask;
    for (uint32_t step = 0; step < x->slots; ++step, slot = (slot + 1) & mask) {
        const uint32_t v = rd32(x->hash + size_t(slot) * 4);
        if (v == kEmptySlot) return NUE_FALSE;
        const uint8_t* r = x->records + size_t(v) * kRecordSize;
        if (rd32(r) != key->crc32 || rd16(r + 4) != key->width || rd16(r + 6) != key->height || rd32(r + 8) != key->d3d_format) continue;
        if (confirm_bytes && rd64(r + 40) != sha) continue;
        const uint32_t pack = rd32(r + 12);
        const uint8_t* base = pack_base(x, pack);
        if (!base) return NUE_FALSE;
        const uint64_t dxt_off = rd64(r + 24);
        if (confirm_bytes && dxt_off && (rd32(r + 36) != confirm_size || std::memcmp(base + dxt_off, confirm_bytes, confirm_size) != 0)) continue;
        nue_level_hit h;
        h.struct_size = sizeof(h);
        h.data = base + rd64(r + 16);
        h.size = rd32(r + 32);
        h.source = dxt_off ? base + dxt_off : nullptr;
        h.source_size = rd32(r + 36);
        h.pack = pack;
        h.sha64 = rd64(r + 40);
        *out = h;
        return NUE_TRUE;
    }
    return NUE_FALSE;
}

NUE_ASSETS_API uint32_t NUE_CALL nue_level_index_find_many(nue_level_index index, const nue_level_key* keys, uint32_t count, nue_level_hit* out) {
    uint32_t found = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (nue_level_index_find(index, &keys[i], nullptr, 0, &out[i])) ++found;
        else { std::memset(&out[i], 0, sizeof(out[i])); out[i].struct_size = sizeof(out[i]); }
    }
    return found;
}

NUE_ASSETS_API nue_bool NUE_CALL nue_level_index_confirm(const nue_level_hit* hit, const void* bytes, size_t size) {
    if (!hit || (!bytes && size)) return NUE_FALSE;
    uint8_t d[32];
    nue_sha256(bytes, size, d);
    if (rd64(d) != hit->sha64) return NUE_FALSE;
    if (hit->source && (hit->source_size != size || std::memcmp(hit->source, bytes, size) != 0)) return NUE_FALSE;
    return NUE_TRUE;
}
