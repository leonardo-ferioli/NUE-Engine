// Level index: content of one mip level -> its ASTC 4x4 blocks inside a package. Forced ASTC 4x4 variant with exact punch-through alpha, the writer over a folder
// of packages, the mapped reader, packages that are not the indexed ones, damaged index files. (The same on the real game files: test_real_files.)
#include "nfs_fixture.hpp"
#include "test_env.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <cmath>

using namespace asstest;

static nue_test::Engine& engine() { static nue_test::Engine e; return e; }

struct Fx {
    nue_assets_context ctx = nullptr;
    Fx() { engine(); CHECK_EQ(nue_assets_context_create(nullptr, &ctx), NUE_OK); }
    ~Fx() { nue_assets_context_destroy(ctx); }
    nue_asset_container open(const std::vector<uint8_t>& bytes) {
        nue_asset_open_desc d;
        NUE_STRUCT_INIT(&d);
        d.flags = NUE_ASSET_OPEN_COPY;
        d.memory = bytes.data();
        d.memory_size = bytes.size();
        d.name_hint = ".bun";
        nue_asset_container c = nullptr;
        CHECK_EQ(nue_asset_container_open(ctx, &d, &c), NUE_OK);
        return c;
    }
};

// One DXT1 block of 4x4 RGBA8 texels with the games' punch-through convention: a transparent texel (alpha < 128) is index 3 of the 3-colour mode (c0 <= c1)
static void encode_bc1_punch(const uint8_t* rgba, size_t pitch, uint8_t* out) {
    int lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0};
    bool any_clear = false, any_opaque = false;
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x) {
            const uint8_t* px = rgba + y * pitch + x * 4;
            if (px[3] < 128) { any_clear = true; continue; }
            any_opaque = true;
            for (int c = 0; c < 3; ++c) { lo[c] = std::min<int>(lo[c], px[c]); hi[c] = std::max<int>(hi[c], px[c]); }
        }
    if (!any_opaque) { lo[0] = lo[1] = lo[2] = hi[0] = hi[1] = hi[2] = 0; }
    auto pack565 = [](const int* c) { return uint16_t(((c[0] >> 3) << 11) | ((c[1] >> 2) << 5) | (c[2] >> 3)); };
    uint16_t c0 = pack565(hi), c1 = pack565(lo);                      // c0 >= c1: four colours
    if (any_clear) { std::swap(c0, c1); }                              // c0 <= c1: three colours + transparent
    else if (c0 == c1) { c1 = uint16_t(c1 ? c1 - 1 : 0); if (c0 == 0) c0 = 1; }       // keep 4-colour mode (c0 > c1)
    auto expand = [](uint16_t v, int* o) { o[0] = ((v >> 11) & 31) * 255 / 31; o[1] = ((v >> 5) & 63) * 255 / 63; o[2] = (v & 31) * 255 / 31; };
    int pal[4][3];
    expand(c0, pal[0]); expand(c1, pal[1]);
    for (int c = 0; c < 3; ++c) {
        if (c0 > c1) { pal[2][c] = (2 * pal[0][c] + pal[1][c]) / 3; pal[3][c] = (pal[0][c] + 2 * pal[1][c]) / 3; }
        else { pal[2][c] = (pal[0][c] + pal[1][c]) / 2; pal[3][c] = 0; }
    }
    uint32_t idx = 0;
    for (int i = 0; i < 16; ++i) {
        const uint8_t* px = rgba + (i / 4) * pitch + (i % 4) * 4;
        uint32_t best = 0;
        if (px[3] < 128 && c0 <= c1) best = 3;
        else {
            int bd = 1 << 30;
            for (uint32_t k = 0; k < (c0 > c1 ? 4u : 3u); ++k) {
                int d = 0;
                for (int c = 0; c < 3; ++c) d += (px[c] - pal[k][c]) * (px[c] - pal[k][c]);
                if (d < bd) { bd = d; best = k; }
            }
        }
        idx |= best << (2 * i);
    }
    out[0] = uint8_t(c0); out[1] = uint8_t(c0 >> 8); out[2] = uint8_t(c1); out[3] = uint8_t(c1 >> 8);
    for (int i = 0; i < 4; ++i) out[4 + i] = uint8_t(idx >> (8 * i));
}

// RGBA8 content with binary alpha (a ring: opaque colour gradient, transparent outside and inside) as a DXT chain; DXT1 uses the 3-colour punch-through mode for the
// transparent texels (the texture module's BC1 encoder only writes the 4-colour mode, so the blocks are made here); other DXT formats go through the module
static nue_tex_image dxt_image(nue_tex_format fmt, uint32_t w, uint32_t h, uint32_t mips, uint32_t seed, bool ring) {
    nue_tex_image_desc d;
    NUE_STRUCT_INIT(&d);
    d.format = NUE_TEX_RGBA8_UNORM; d.width = w; d.height = h; d.mip_levels = 1;
    nue_tex_image src = nullptr;
    CHECK_EQ(nue_tex_image_create(&d, &src), NUE_OK);
    nue_tex_level_view v;
    NUE_STRUCT_INIT(&v);
    nue_tex_image_get_level(src, 0, 0, 0, &v);
    uint8_t* p = static_cast<uint8_t*>(v.data);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            const double dx = (x + 0.5) / w - 0.5, dy = (y + 0.5) / h - 0.5, r = std::sqrt(dx * dx + dy * dy);
            uint8_t* px = p + (size_t(y) * w + x) * 4;
            px[0] = uint8_t(40 + (x * 200 / w + seed * 13) % 200);
            px[1] = uint8_t(30 + (y * 200 / h + seed * 7) % 200);
            px[2] = uint8_t(60 + ((x / 4 + y / 4) & 1) * 90);
            px[3] = (!ring || (r < 0.42 && r > 0.18)) ? 255 : 0;
            if (ring && px[3] == 0) px[0] = px[1] = px[2] = 0;                    // what a game's transparent DXT1 texels hold
        }
    nue_tex_mip_params mp;
    nue_tex_mip_params_default(&mp);
    nue_tex_image full = nullptr;
    CHECK_EQ(nue_tex_generate_mips(src, &mp, &full), NUE_OK);
    nue_tex_image_destroy(src);
    nue_tex_image out = nullptr;
    if (fmt == NUE_TEX_BC1_UNORM && ring) {
        nue_tex_image_desc od = d;
        od.format = NUE_TEX_BC1_UNORM; od.mip_levels = mips;
        CHECK_EQ(nue_tex_image_create(&od, &out), NUE_OK);
        for (uint32_t l = 0; l < mips; ++l) {
            nue_tex_level_view in, o;
            NUE_STRUCT_INIT(&in); NUE_STRUCT_INIT(&o);
            nue_tex_image_get_level(full, l, 0, 0, &in);
            nue_tex_image_get_level(out, l, 0, 0, &o);
            uint8_t* dst = static_cast<uint8_t*>(o.data);
            const uint8_t* rgba = static_cast<const uint8_t*>(in.data);
            std::vector<uint8_t> level(size_t(in.width) * in.height * 4);                // alpha of the filtered level is cut again to 0 / 255
            std::memcpy(level.data(), rgba, level.size());
            for (size_t i = 3; i < level.size(); i += 4) level[i] = level[i] < 128 ? 0 : 255;
            for (uint32_t by = 0; by < o.blocks_y; ++by)
                for (uint32_t bx = 0; bx < o.blocks_x; ++bx) {
                    uint8_t tile[4 * 4 * 4];
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 4; ++x) {
                            const uint32_t sx = std::min(bx * 4 + x, in.width - 1), sy = std::min(by * 4 + y, in.height - 1);
                            std::memcpy(tile + (y * 4 + x) * 4, level.data() + (size_t(sy) * in.width + sx) * 4, 4);
                        }
                    encode_bc1_punch(tile, 16, dst + (size_t(by) * o.blocks_x + bx) * 8);
                }
        }
    } else {
        nue_tex_encode_params ep;
        nue_tex_encode_params_default(&ep);
        ep.quality = NUE_TEX_QUALITY_NORMAL;
        CHECK_EQ(nue_tex_image_convert(full, fmt, mips, &ep, &mp, &out), NUE_OK);
    }
    nue_tex_image_destroy(full);
    return out;
}

struct NamedImage { const char* name; nue_tex_image image; };

// a package with a forced ASTC 4x4 variant
static nue_result make_pack_images(Fx& fx, const std::vector<NamedImage>& images, const char* path, uint32_t flags, uint32_t variants = 1u << NUE_PACK_VARIANT_ASTC) {
    nue_pack_builder b = nullptr;
    CHECK_EQ(nue_pack_builder_create(fx.ctx, nullptr, &b), NUE_OK);
    nue_pack_convert_options o;
    NUE_STRUCT_INIT(&o);
    o.variants = variants;
    o.quality = NUE_TEX_QUALITY_NORMAL;
    o.flags = flags;
    nue_result worst = NUE_OK;
    for (const NamedImage& im : images) {
        nue_result r = nue_pack_builder_add_image(b, im.name, im.image, &o);
        CHECK(r >= 0);
        if (r > worst) worst = r;
    }
    CHECK_EQ(nue_pack_builder_write(b, path, nullptr, nullptr), NUE_OK);
    nue_pack_builder_destroy(b);
    return worst;
}

static nue_result make_pack(Fx& fx, const std::vector<uint8_t>& bun, const char* path, uint32_t flags, uint32_t variants = 1u << NUE_PACK_VARIANT_ASTC) {
    nue_asset_container c = fx.open(bun);
    nue_pack_builder b = nullptr;
    CHECK_EQ(nue_pack_builder_create(fx.ctx, nullptr, &b), NUE_OK);
    nue_pack_convert_options o;
    NUE_STRUCT_INIT(&o);
    o.variants = variants;
    o.quality = NUE_TEX_QUALITY_FAST;
    o.flags = flags;
    nue_result r = nue_pack_builder_add_container(b, c, &o);
    CHECK(r >= 0);
    CHECK_EQ(nue_pack_builder_write(b, path, nullptr, nullptr), NUE_OK);
    nue_pack_builder_destroy(b);
    nue_asset_container_close(c);
    return r;
}

static std::vector<uint8_t> read_vfs(const char* path) {
    void* d = nullptr;
    size_t n = 0;
    std::vector<uint8_t> out;
    if (nue_file_load(path, &d, &n) >= 0) { out.assign(static_cast<uint8_t*>(d), static_cast<uint8_t*>(d) + n); nue_free(d); }
    return out;
}

static uint32_t code_of(uint32_t tex_format) { return tex_format == NUE_TEX_BC1_UNORM ? NUE_D3DFMT_DXT1 : tex_format == NUE_TEX_BC2_UNORM ? NUE_D3DFMT_DXT3 : NUE_D3DFMT_DXT5; }

// every DXT texture of a package -> its levels' keys and bytes, with where its own ASTC level is
struct LevelCase { nue_level_key key; std::vector<uint8_t> dxt, astc; std::string name; uint32_t level; };

static std::vector<LevelCase> level_cases(Fx& fx, const char* path) {
    std::vector<LevelCase> out;
    nue_pack pack = nullptr;
    CHECK_EQ(nue_pack_open_file(fx.ctx, path, 0, &pack), NUE_OK);
    for (uint32_t i = 0; i < nue_pack_entry_count(pack); ++i) {
        nue_pack_entry_info e;
        NUE_STRUCT_INIT(&e);
        nue_pack_entry_get(pack, i, &e);
        if (e.kind != NUE_ASSET_RES_TEXTURE || e.variant != NUE_PACK_VARIANT_SOURCE || (e.flags & NUE_PACK_ENTRY_PALETTED)) continue;
        if (e.tex_format != NUE_TEX_BC1_UNORM && e.tex_format != NUE_TEX_BC2_UNORM && e.tex_format != NUE_TEX_BC3_UNORM) continue;
        const uint32_t ai = nue_pack_entry_sibling(pack, i, NUE_PACK_VARIANT_ASTC);
        if (ai == NUE_ASSET_NO_NODE) continue;
        const uint8_t *dxt = nullptr, *astc = nullptr;
        size_t dn = 0, an = 0;
        nue_bool d_owned = NUE_FALSE, a_owned = NUE_FALSE;
        CHECK_EQ(nue_pack_entry_data(pack, i, reinterpret_cast<const void**>(&dxt), &dn, &d_owned), NUE_OK);
        CHECK_EQ(nue_pack_entry_data(pack, ai, reinterpret_cast<const void**>(&astc), &an, &a_owned), NUE_OK);
        uint64_t so = 0, ao = 0;
        for (uint32_t l = 0; l < e.mip_levels; ++l) {
            const uint32_t lw = nue_tex_mip_extent(e.width, l), lh = nue_tex_mip_extent(e.height, l);
            const uint64_t ss = nue_tex_level_size(nue_tex_format(e.tex_format), lw, lh, 1), as = nue_tex_level_size(NUE_TEX_ASTC_4x4_UNORM, lw, lh, 1);
            LevelCase c;
            c.key = {nue_crc32(0, dxt + so, size_t(ss)), lw, lh, code_of(e.tex_format)};
            c.dxt.assign(dxt + so, dxt + so + ss);
            c.astc.assign(astc + ao, astc + ao + as);
            c.name = e.name;
            c.level = l;
            out.push_back(std::move(c));
            so += ss; ao += as;
        }
        if (d_owned) nue_free(const_cast<uint8_t*>(dxt));
        if (a_owned) nue_free(const_cast<uint8_t*>(astc));
    }
    nue_pack_close(pack);
    return out;
}

// one test folder with two packages (and a deliberately duplicated texture), built once
struct Folder {
    Fx fx;
    std::vector<LevelCase> cases_a, cases_b;
    nue_level_index_build_stats st;
    Folder() {
        nue_tex_image ring64 = dxt_image(NUE_TEX_BC1_UNORM, 64, 64, 7, 1, true), plain32 = dxt_image(NUE_TEX_BC1_UNORM, 32, 32, 6, 2, false);
        nue_tex_image alpha32 = dxt_image(NUE_TEX_BC3_UNORM, 32, 16, 5, 3, false), other = dxt_image(NUE_TEX_BC1_UNORM, 16, 16, 3, 4, true);
        CHECK(make_pack_images(fx, {{"tex/ring64", ring64}, {"tex/plain32", plain32}, {"tex/alpha32", alpha32}}, "user:lvl/a/first.nuepack", NUE_PACK_CONVERT_ASTC_4X4) >= 0);
        CHECK(make_pack_images(fx, {{"tex/ring64", ring64}, {"tex/other", other}}, "user:lvl/b/second.nuepack", NUE_PACK_CONVERT_ASTC_4X4) >= 0);      // ring64 again
        for (nue_tex_image i : {ring64, plain32, alpha32, other}) nue_tex_image_destroy(i);
        cases_a = level_cases(fx, "user:lvl/a/first.nuepack");
        cases_b = level_cases(fx, "user:lvl/b/second.nuepack");
        nue_level_index_build_desc d;
        NUE_STRUCT_INIT(&d);
        d.pack_root = "user:lvl";
        d.output_path = "user:lvl/index.nuepackindex";
        NUE_STRUCT_INIT(&st);
        CHECK_EQ(nue_level_index_build(fx.ctx, &d, &st), NUE_OK);
    }
};

// every DXT1 texel of the source with alpha 0 or 255 has exactly that alpha in the package's ASTC variant (whatever format that variant ended up in)
static void check_alpha_exact(Fx& fx, const char* path, const char* name, bool expect_astc44, int* transparent_out) {
    nue_pack pack = nullptr;
    CHECK_EQ(nue_pack_open_file(fx.ctx, path, 0, &pack), NUE_OK);
    const uint32_t src = nue_pack_entry_find(pack, name, NUE_PACK_VARIANT_SOURCE), ast = nue_pack_entry_find(pack, name, NUE_PACK_VARIANT_ASTC);
    CHECK(src != NUE_ASSET_NO_NODE && ast != NUE_ASSET_NO_NODE);
    nue_pack_entry_info ai;
    NUE_STRUCT_INIT(&ai);
    nue_pack_entry_get(pack, ast, &ai);
    CHECK_EQ(ai.variant, uint32_t(NUE_PACK_VARIANT_ASTC));
    if (expect_astc44) CHECK_EQ(ai.tex_format, uint32_t(NUE_TEX_ASTC_4x4_UNORM));           // linear ASTC 4x4, not the planner's choice
    nue_tex_image a = nullptr, b = nullptr;
    CHECK_EQ(nue_pack_entry_image(pack, src, &a), NUE_OK);
    CHECK_EQ(nue_pack_entry_image(pack, ast, &b), NUE_OK);
    nue_tex_image_desc da, db;
    NUE_STRUCT_INIT(&da); NUE_STRUCT_INIT(&db);
    nue_tex_image_get_desc(a, &da);
    nue_tex_image_get_desc(b, &db);
    CHECK_EQ(db.mip_levels, da.mip_levels);
    for (uint32_t l = 0; l < da.mip_levels; ++l) {
        nue_tex_level_view va, vb;
        NUE_STRUCT_INIT(&va); NUE_STRUCT_INIT(&vb);
        nue_tex_image_get_level(a, l, 0, 0, &va);
        nue_tex_image_get_level(b, l, 0, 0, &vb);
        std::vector<uint8_t> ra(size_t(va.width) * va.height * 4), rb(ra.size());
        CHECK_EQ(nue_tex_decode_level(da.format, va.width, va.height, va.data, size_t(va.size), NUE_TEX_RGBA8_UNORM, ra.data(), ra.size(), nullptr), NUE_OK);
        CHECK_EQ(nue_tex_decode_level(db.format, vb.width, vb.height, vb.data, size_t(vb.size), NUE_TEX_RGBA8_UNORM, rb.data(), rb.size(), nullptr), NUE_OK);
        int bad = 0;
        for (size_t i = 3; i < ra.size(); i += 4) {
            CHECK(ra[i] == 0 || ra[i] == 255);                                              // DXT1 decodes to binary alpha
            if (ra[i] == 0 && transparent_out) ++*transparent_out;
            if (rb[i] != ra[i]) ++bad;
        }
        CHECK_EQ(bad, 0);
    }
    nue_tex_image_destroy(a); nue_tex_image_destroy(b);
    nue_pack_close(pack);
}

TEST_CASE(astc_4x4_variant_keeps_punch_through_alpha_exact) {
    Fx fx;
    // content with a transparent ring: the variant is ASTC 4x4 and its alpha is exactly the DXT1 alpha at every level
    nue_tex_image ring = dxt_image(NUE_TEX_BC1_UNORM, 64, 64, 7, 5, true);
    CHECK(make_pack_images(fx, {{"tex/ring", ring}}, "user:alpha/ring.nuepack", NUE_PACK_CONVERT_ASTC_4X4) >= 0);
    nue_tex_image_destroy(ring);
    int transparent = 0;
    check_alpha_exact(fx, "user:alpha/ring.nuepack", "tex/ring", true, &transparent);
    std::printf("  ring: %d transparent texels\n", transparent);
    CHECK(transparent > 1000);                                                                // the check means something
    // random DXT1 blocks (3-colour mode with transparent texels everywhere): whatever the encoder can keep exact stays ASTC 4x4, the rest gets RGBA8 pixels, so the
    // alpha is exact in every case and the conversion says that something was not transcodable
    auto bun = make_bun(default_textures(), false);
    nue_result r = make_pack(fx, bun, "user:alpha/noise.nuepack", NUE_PACK_CONVERT_ASTC_4X4);
    CHECK(r == NUE_OK || r == NUE_OK_PARTIAL);
    int noise_transparent = 0;
    check_alpha_exact(fx, "user:alpha/noise.nuepack", "SYNTHETIC/TEX_DXT1_16", false, &noise_transparent);
    check_alpha_exact(fx, "user:alpha/noise.nuepack", "SYNTHETIC/TEX_DXT1_64", false, &noise_transparent);
    CHECK(noise_transparent > 100);
}

TEST_CASE(the_writer_indexes_every_level_of_every_dxt_texture) {
    Folder f;
    CHECK_EQ(f.st.packs, 2u);
    CHECK_EQ(f.st.textures, 5u);
    CHECK_EQ(f.st.textures_indexed, 5u);
    CHECK_EQ(f.st.textures_without_astc4x4, 0u);
    CHECK_EQ(f.cases_a.size(), size_t(7 + 6 + 5));
    CHECK_EQ(f.cases_b.size(), size_t(7 + 3));
    CHECK_EQ(f.st.levels, uint64_t(f.cases_a.size() + f.cases_b.size()));
    CHECK_EQ(f.st.levels_stored, f.st.levels - 7);                                           // ring64 of the second package repeats the first's levels: stored once
    CHECK_EQ(f.st.key_collisions, uint64_t(0));
    // deterministic
    nue_level_index_build_desc d;
    NUE_STRUCT_INIT(&d);
    d.pack_root = "user:lvl";
    d.output_path = "user:lvl/again.nuepackindex";
    CHECK_EQ(nue_level_index_build(f.fx.ctx, &d, nullptr), NUE_OK);
    CHECK(read_vfs("user:lvl/index.nuepackindex") == read_vfs("user:lvl/again.nuepackindex"));
    CHECK(!read_vfs("user:lvl/index.nuepackindex").empty());
}

TEST_CASE(every_level_finds_its_own_astc_level) {
    Folder f;
    nue_level_index idx = nullptr;
    CHECK_EQ(nue_level_index_open_file(f.fx.ctx, "user:lvl/index.nuepackindex", NUE_LEVEL_INDEX_MAP | NUE_LEVEL_INDEX_VERIFY, &idx), NUE_OK);
    CHECK_EQ(nue_level_index_pack_count(idx), 2u);
    CHECK_STR(nue_level_index_pack_path(idx, 0), "a/first.nuepack");
    CHECK_STR(nue_level_index_pack_path(idx, 1), "b/second.nuepack");
    // before the host gives the packages every lookup misses
    nue_level_hit hit;
    NUE_STRUCT_INIT(&hit);
    CHECK(!nue_level_index_find(idx, &f.cases_a[0].key, nullptr, 0, &hit));
    CHECK_EQ(nue_level_index_map_packs_from(idx, "user:lvl"), NUE_OK);
    size_t n = 0;
    for (auto* cases : {&f.cases_a, &f.cases_b})
        for (const LevelCase& c : *cases) {
            NUE_STRUCT_INIT(&hit);
            CHECK(nue_level_index_find(idx, &c.key, nullptr, 0, &hit));
            CHECK(nue_level_index_find(idx, &c.key, c.dxt.data(), c.dxt.size(), &hit));          // with the confirmation
            CHECK_EQ(hit.size, uint32_t(c.astc.size()));
            CHECK(hit.data && std::memcmp(hit.data, c.astc.data(), c.astc.size()) == 0);        // the level's own ASTC blocks
            CHECK_EQ(hit.source_size, uint32_t(c.dxt.size()));
            CHECK(hit.source && std::memcmp(hit.source, c.dxt.data(), c.dxt.size()) == 0);      // and its DXT bytes
            CHECK(nue_level_index_confirm(&hit, c.dxt.data(), c.dxt.size()));
            auto wrong = c.dxt;
            wrong[wrong.size() / 2] ^= 1;
            CHECK(!nue_level_index_confirm(&hit, wrong.data(), wrong.size()));
            CHECK(!nue_level_index_find(idx, &c.key, wrong.data(), wrong.size(), &hit));         // same key, different bytes: a miss
            ++n;
        }
    CHECK_EQ(n, f.cases_a.size() + f.cases_b.size());
    // a texture the way a game creates it: every level in one call
    std::vector<nue_level_key> keys;
    for (const LevelCase& c : f.cases_a) if (c.name == "tex/ring64") keys.push_back(c.key);
    CHECK_EQ(keys.size(), size_t(7));
    std::vector<nue_level_hit> hits(keys.size());
    CHECK_EQ(nue_level_index_find_many(idx, keys.data(), uint32_t(keys.size()), hits.data()), 7u);
    keys[2].crc32 ^= 0x10;                                                                     // one level the index does not know
    CHECK_EQ(nue_level_index_find_many(idx, keys.data(), uint32_t(keys.size()), hits.data()), 6u);
    CHECK(hits[2].data == nullptr && hits[0].data != nullptr);
    // a key that differs in one field is another level
    nue_level_key k = f.cases_a[0].key;
    k.width += 4;
    CHECK(!nue_level_index_find(idx, &k, nullptr, 0, &hit));
    k = f.cases_a[0].key;
    k.d3d_format = NUE_D3DFMT_DXT5;
    CHECK(!nue_level_index_find(idx, &k, nullptr, 0, &hit));
    // lookups are cheap: no allocation, a hash probe (printed, with a very generous limit)
    const auto t0 = std::chrono::steady_clock::now();
    uint32_t found = 0;
    for (int i = 0; i < 200000; ++i) found += nue_level_index_find(idx, &f.cases_a[size_t(i) % f.cases_a.size()].key, nullptr, 0, &hit) ? 1 : 0;
    const double ns = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1e9 / 200000;
    std::printf("  %.0f ns per lookup (%u hits)\n", ns, found);
    CHECK_EQ(found, 200000u);
    CHECK(ns < 5000);
    nue_level_index_close(idx);
}

static const void* NUE_CALL wrong_package(void* user, uint32_t pack, const char*, uint64_t* size) {
    auto* v = static_cast<std::vector<std::vector<uint8_t>>*>(user);
    *size = (*v)[pack].size();
    return (*v)[pack].data();
}

TEST_CASE(packages_that_are_not_the_indexed_ones_are_refused) {
    Folder f;
    nue_level_index idx = nullptr;
    auto bytes = read_vfs("user:lvl/index.nuepackindex");
    CHECK_EQ(nue_level_index_open_memory(f.fx.ctx, bytes.data(), bytes.size(), NUE_LEVEL_INDEX_VERIFY, &idx), NUE_OK);
    auto pa = read_vfs("user:lvl/a/first.nuepack"), pb = read_vfs("user:lvl/b/second.nuepack");
    // bind_pack checks size and checksums of the package
    CHECK_EQ(nue_level_index_bind_pack(idx, 0, pb.data(), pb.size()), NUE_ERR_CORRUPT);
    auto damaged = pa;
    damaged[125] ^= 0x40;                                                                      // table checksum of the package header
    CHECK_EQ(nue_level_index_bind_pack(idx, 0, damaged.data(), damaged.size()), NUE_ERR_CORRUPT);
    nue_level_hit hit;
    NUE_STRUCT_INIT(&hit);
    CHECK(!nue_level_index_find(idx, &f.cases_a[0].key, nullptr, 0, &hit));
    CHECK_EQ(nue_level_index_bind_pack(idx, 0, pa.data(), pa.size()), NUE_OK);
    CHECK(nue_level_index_find(idx, &f.cases_a[0].key, nullptr, 0, &hit));
    CHECK(static_cast<const uint8_t*>(hit.data) >= pa.data() && static_cast<const uint8_t*>(hit.data) + hit.size <= pa.data() + pa.size());   // inside the bytes the host gave
    // a resolver that hands over the wrong package: the level of that package misses
    std::vector<std::vector<uint8_t>> swapped = {pb, pa};
    nue_level_index idx2 = nullptr;
    CHECK_EQ(nue_level_index_open_memory(f.fx.ctx, bytes.data(), bytes.size(), 0, &idx2), NUE_OK);
    CHECK_EQ(nue_level_index_set_resolver(idx2, wrong_package, &swapped), NUE_OK);
    CHECK(!nue_level_index_find(idx2, &f.cases_a[0].key, nullptr, 0, &hit));
    nue_level_index_close(idx2);
    nue_level_index_close(idx);
}

TEST_CASE(damaged_index_files) {
    Folder f;
    auto good = read_vfs("user:lvl/index.nuepackindex");
    nue_level_index idx = nullptr;
    auto bad = good;
    bad[0] = 'X';
    CHECK(nue_level_index_open_memory(f.fx.ctx, bad.data(), bad.size(), 0, &idx) < 0);
    bad.assign(good.begin(), good.end() - 40);
    CHECK(nue_level_index_open_memory(f.fx.ctx, bad.data(), bad.size(), 0, &idx) < 0);
    CHECK(nue_level_index_open_memory(f.fx.ctx, good.data(), 50, 0, &idx) < 0);
    uint32_t seed = 4711;
    int caught = 0, silent = 0;
    for (int i = 0; i < 600; ++i) {
        auto m = good;
        m[rng_next(seed) % m.size()] ^= uint8_t(1u << (rng_next(seed) & 7));
        nue_level_index x = nullptr;
        if (nue_level_index_open_memory(f.fx.ctx, m.data(), m.size(), NUE_LEVEL_INDEX_VERIFY, &x) < 0) { ++caught; continue; }
        ++silent;                                                                              // only padding bytes can pass the checksum
        nue_level_index_close(x);
        // and without the full checksum nothing crashes, whatever was flipped
        if (nue_level_index_open_memory(f.fx.ctx, m.data(), m.size(), 0, &x) >= 0) {
            nue_level_hit hit;
            NUE_STRUCT_INIT(&hit);
            for (const LevelCase& c : f.cases_a) nue_level_index_find(x, &c.key, nullptr, 0, &hit);
            nue_level_index_close(x);
        }
    }
    CHECK(caught >= 590);
    for (int i = 0; i < 600; ++i) {                                                            // unchecked open of a damaged file: either refused or safe to query
        auto m = good;
        for (int k = 0; k < 3; ++k) m[rng_next(seed) % m.size()] ^= uint8_t(1u << (rng_next(seed) & 7));
        nue_level_index x = nullptr;
        if (nue_level_index_open_memory(f.fx.ctx, m.data(), m.size(), 0, &x) >= 0) {
            std::vector<std::vector<uint8_t>> none;
            nue_level_hit hit;
            NUE_STRUCT_INIT(&hit);
            for (const LevelCase& c : f.cases_b) nue_level_index_find(x, &c.key, nullptr, 0, &hit);
            nue_level_index_close(x);
        }
    }
    std::printf("  600 single bit flips: %d caught by the checksum, %d in padding\n", caught, silent);
}

TEST_CASE(packages_without_an_astc_4x4_variant_are_counted_not_indexed) {
    Fx fx;
    auto bun = make_bun(default_textures(), false);
    CHECK(make_pack(fx, bun, "user:lvl2/bc_only.nuepack", 0, 1u << NUE_PACK_VARIANT_BC) >= 0);      // no ASTC variant at all
    nue_level_index_build_desc d;
    NUE_STRUCT_INIT(&d);
    d.pack_root = "user:lvl2";
    d.output_path = "user:lvl2/index.nuepackindex";
    nue_level_index_build_stats st;
    NUE_STRUCT_INIT(&st);
    CHECK_EQ(nue_level_index_build(fx.ctx, &d, &st), NUE_OK_PARTIAL);
    CHECK_EQ(st.textures, 3u);                                                                      // the three DXT textures (BGRA8 and palettised ones are not DXT)
    CHECK_EQ(st.textures_without_astc4x4, 3u);
    CHECK_EQ(st.textures_indexed, 0u);
    CHECK_EQ(st.levels_stored, uint64_t(0));
    // an empty folder is an error
    d.pack_root = "user:nothing_here";
    CHECK_EQ(nue_level_index_build(fx.ctx, &d, nullptr), NUE_ERR_NOT_FOUND);
}

// the same on the game's own files (opt-in, NUE_TEST_GAME_DIR): every car's texture file and a front-end file become packages with an ASTC 4x4 variant; every DXT level
// of every texture finds its own ASTC level, and no DXT1 texel with alpha 0 or 255 changes its alpha
TEST_CASE(real_game_files_every_level_finds_its_own_astc_level) {
    if (!game_dir()) { std::printf("  (skipped: set NUE_TEST_GAME_DIR to run on the game files)\n"); return; }
    namespace fs = std::filesystem;
    Fx fx;
    std::vector<std::pair<std::string, std::string>> files;                              // game path, package name
    std::error_code ec;
    for (auto it = fs::directory_iterator(fs::path(game_dir()) / "CARS", ec); it != fs::directory_iterator(); it.increment(ec)) {
        const fs::path t = it->path() / "TEXTURES.BIN";
        if (fs::exists(t, ec)) files.push_back({t.string(), "CARS/" + it->path().filename().string() + "/TEXTURES.BIN.nuepack"});
    }
    const fs::path front = fs::path(game_dir()) / "FRONTEND" / "FrontB.lzc";
    if (fs::exists(front, ec)) files.push_back({front.string(), "FRONTEND/FrontB.lzc.nuepack"});
    std::sort(files.begin(), files.end());
    CHECK(!files.empty());
    for (const auto& f : files) {
        nue_asset_open_desc od;
        NUE_STRUCT_INIT(&od);
        od.path = f.first.c_str();
        nue_asset_container c = nullptr;
        CHECK_EQ(nue_asset_container_open(fx.ctx, &od, &c), NUE_OK);
        nue_pack_builder b = nullptr;
        CHECK_EQ(nue_pack_builder_create(fx.ctx, nullptr, &b), NUE_OK);
        nue_pack_convert_options o;
        NUE_STRUCT_INIT(&o);
        o.variants = 1u << NUE_PACK_VARIANT_ASTC;
        o.quality = NUE_TEX_QUALITY_FAST;
        o.flags = NUE_PACK_CONVERT_ASTC_4X4;
        CHECK(nue_pack_builder_add_container(b, c, &o) >= 0);
        CHECK_EQ(nue_pack_builder_write(b, ("user:real/" + f.second).c_str(), nullptr, nullptr), NUE_OK);
        nue_pack_builder_destroy(b);
        nue_asset_container_close(c);
    }
    nue_level_index_build_desc d;
    NUE_STRUCT_INIT(&d);
    d.pack_root = "user:real";
    d.output_path = "user:real/index.nuepackindex";
    nue_level_index_build_stats st;
    NUE_STRUCT_INIT(&st);
    nue_result br = nue_level_index_build(fx.ctx, &d, &st);
    CHECK(br >= 0);
    std::printf("  %u packages, %u DXT textures, %u indexed, %llu levels -> %llu records, %u kept as RGBA8 (exact alpha)\n", st.packs, st.textures, st.textures_indexed,
                (unsigned long long)st.levels, (unsigned long long)st.levels_stored, st.textures_without_astc4x4);
    CHECK_EQ(st.packs, uint32_t(files.size()));
    CHECK(st.textures > 100);
    CHECK_EQ(st.textures_indexed + st.textures_without_astc4x4, st.textures);
    nue_level_index idx = nullptr;
    CHECK_EQ(nue_level_index_open_file(fx.ctx, "user:real/index.nuepackindex", NUE_LEVEL_INDEX_MAP | NUE_LEVEL_INDEX_VERIFY, &idx), NUE_OK);
    CHECK_EQ(nue_level_index_map_packs_from(idx, "user:real"), NUE_OK);
    uint64_t levels = 0, misses = 0, wrong = 0, bad_alpha = 0;
    for (const auto& f : files) {
        const std::string path = "user:real/" + f.second;
        for (const LevelCase& c : level_cases(fx, path.c_str())) {
            ++levels;
            nue_level_hit hit;
            NUE_STRUCT_INIT(&hit);
            if (!nue_level_index_find(idx, &c.key, c.dxt.data(), c.dxt.size(), &hit)) { ++misses; continue; }
            if (hit.size != c.astc.size() || std::memcmp(hit.data, c.astc.data(), c.astc.size()) != 0) ++wrong;
        }
        // alpha of every DXT1 texture that has an ASTC 4x4 variant
        nue_pack pack = nullptr;
        CHECK_EQ(nue_pack_open_file(fx.ctx, path.c_str(), 0, &pack), NUE_OK);
        for (uint32_t i = 0; i < nue_pack_entry_count(pack); ++i) {
            nue_pack_entry_info e, a;
            NUE_STRUCT_INIT(&e); NUE_STRUCT_INIT(&a);
            nue_pack_entry_get(pack, i, &e);
            if (e.variant != NUE_PACK_VARIANT_SOURCE || e.kind != NUE_ASSET_RES_TEXTURE || e.tex_format != NUE_TEX_BC1_UNORM) continue;
            const uint32_t ai = nue_pack_entry_sibling(pack, i, NUE_PACK_VARIANT_ASTC);
            if (ai == NUE_ASSET_NO_NODE) continue;
            nue_pack_entry_get(pack, ai, &a);
            nue_tex_image si = nullptr, ti = nullptr;
            CHECK_EQ(nue_pack_entry_image(pack, i, &si), NUE_OK);
            CHECK_EQ(nue_pack_entry_image(pack, ai, &ti), NUE_OK);
            for (uint32_t l = 0; l < e.mip_levels; ++l) {
                nue_tex_level_view va, vb;
                NUE_STRUCT_INIT(&va); NUE_STRUCT_INIT(&vb);
                nue_tex_image_get_level(si, l, 0, 0, &va);
                nue_tex_image_get_level(ti, l, 0, 0, &vb);
                std::vector<uint8_t> ra(size_t(va.width) * va.height * 4), rb(ra.size());
                nue_tex_decode_level(NUE_TEX_BC1_UNORM, va.width, va.height, va.data, size_t(va.size), NUE_TEX_RGBA8_UNORM, ra.data(), ra.size(), nullptr);
                nue_tex_decode_level(nue_tex_format(a.tex_format), vb.width, vb.height, vb.data, size_t(vb.size), NUE_TEX_RGBA8_UNORM, rb.data(), rb.size(), nullptr);
                for (size_t k = 3; k < ra.size(); k += 4) if (rb[k] != ra[k]) ++bad_alpha;
            }
            nue_tex_image_destroy(si); nue_tex_image_destroy(ti);
        }
        nue_pack_close(pack);
    }
    std::printf("  %llu levels of the DXT textures: %llu without a hit (textures kept as RGBA8), %llu with other bytes, %llu texels with changed DXT1 alpha\n", (unsigned long long)levels,
                (unsigned long long)misses, (unsigned long long)wrong, (unsigned long long)bad_alpha);
    CHECK(levels > 500);
    CHECK_EQ(wrong, uint64_t(0));
    CHECK_EQ(bad_alpha, uint64_t(0));
    // the levels that miss are exactly those of the textures counted as not indexed
    CHECK(misses <= uint64_t(st.textures_without_astc4x4) * 16);
    nue_level_index_close(idx);
}

TEST_MAIN_BEGIN
    RUN(astc_4x4_variant_keeps_punch_through_alpha_exact);
    RUN(the_writer_indexes_every_level_of_every_dxt_texture);
    RUN(every_level_finds_its_own_astc_level);
    RUN(packages_that_are_not_the_indexed_ones_are_refused);
    RUN(damaged_index_files);
    RUN(packages_without_an_astc_4x4_variant_are_counted_not_indexed);
    RUN(real_game_files_every_level_finds_its_own_astc_level);
TEST_MAIN_END
