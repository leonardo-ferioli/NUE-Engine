// TextureCache: when a picture is decoded again and when not, what is kept, and what goes when the budget is exceeded.
#include "nue_legacy/raster/null.hpp"
#include "nue_legacy/raster/software.hpp"
#include "nue_legacy/raster/surfaces.hpp"
#include "nue_test.h"

#include <cstring>
#include <vector>

using namespace nue::legacy::raster;

// A guest with a little memory, textures of 4 x 4 bytes in it, and a count of how often one was decoded.
struct Guest {
    std::vector<uint8_t> memory = std::vector<uint8_t>(4096);
    int decoded = 0;
    Texture get(TextureCache& cache, uint32_t address, uint64_t key = 1) {
        const std::span<const uint8_t> bytes(memory.data() + address, 16);
        return cache.get(key, address, bytes, [&] {
            ++decoded;
            return Image{4, 4, Format::r8, std::vector<uint8_t>(bytes.begin(), bytes.end())};
        });
    }
};
static constexpr uint64_t kPlenty = 1 << 20;

TEST_CASE(a_changed_byte_decodes_again) {
    NullDevice device;
    {
        TextureCache cache(device, kPlenty, false);
        Guest guest;
        const Texture first = guest.get(cache, 256);
        CHECK(bool(first));
        CHECK(guest.get(cache, 256) == first);
        CHECK_EQ(guest.decoded, 1);
        CHECK_EQ(cache.used(), uint64_t(16));

        // Written, but with the same bytes: looked at once more, not decoded.
        cache.wrote(256, 16);
        CHECK(guest.get(cache, 256) == first);
        CHECK_EQ(guest.decoded, 1);

        guest.memory[271] = 5;
        cache.wrote(271, 1);
        const Texture second = guest.get(cache, 256);
        CHECK(!(second == first));
        CHECK_EQ(guest.decoded, 2);
        uint8_t pixels[16] = {};
        CHECK(device.read_back(second, {}, pixels, 4));
        CHECK_EQ(int(pixels[15]), 5);

        // The bytes from before are still known: no third picture.
        guest.memory[271] = 0;
        cache.wrote(271, 1);
        CHECK(guest.get(cache, 256) == first);
        CHECK_EQ(guest.decoded, 2);
        CHECK_EQ(cache.pictures(), size_t(2));
    }
    CHECK(device.errors().empty());
    CHECK_EQ(device.counts().textures, 2u);
}

TEST_CASE(writes_beside_it) {
    // Only a write that touches the texture makes the cache look again: here the bytes change without a word to it, and it keeps the picture; that is how one sees whether it looked.
    NullDevice device;
    TextureCache cache(device, kPlenty, false);
    Guest guest;
    guest.get(cache, 64);
    guest.get(cache, 1024, 2);
    guest.memory[70] = 1;
    cache.wrote(80, 100);
    cache.wrote(0, 64);
    cache.wrote(64, 0);
    guest.get(cache, 64);
    CHECK_EQ(guest.decoded, 2);
    cache.wrote(0, 65);                    // one byte of it
    guest.get(cache, 64);
    CHECK_EQ(guest.decoded, 3);
    guest.memory[79] = 1;
    cache.wrote(79, 4000);                 // the last one, and all that comes after
    guest.memory[1024] = 1;
    guest.get(cache, 64);
    guest.get(cache, 1024, 2);
    CHECK_EQ(guest.decoded, 5);
}

TEST_CASE(looked_at_in_every_frame) {
    // Nobody tells who writes: a change is seen in the next frame, not in the same one.
    NullDevice device;
    TextureCache cache(device, kPlenty, true);
    Guest guest;
    const Texture first = guest.get(cache, 0);
    guest.memory[3] = 1;
    CHECK(guest.get(cache, 0) == first);
    cache.end_frame();
    CHECK(!(guest.get(cache, 0) == first));
    cache.end_frame();
    guest.get(cache, 0);
    CHECK_EQ(guest.decoded, 2);
}

TEST_CASE(what_the_key_says) {
    NullDevice device;
    TextureCache cache(device, kPlenty, false);
    Guest guest;
    const Texture one = guest.get(cache, 0, 1);
    CHECK(!(guest.get(cache, 0, 2) == one));           // the same bytes with another palette
    CHECK_EQ(guest.decoded, 2);
    CHECK(guest.get(cache, 512, 1) == one);            // the same picture at another place
    CHECK_EQ(guest.decoded, 2);
    guest.memory[512] = 1;
    cache.wrote(512, 1);
    CHECK(!(guest.get(cache, 512, 1) == one));
    CHECK(guest.get(cache, 0, 1) == one);
    CHECK_EQ(guest.decoded, 3);
}

TEST_CASE(the_budget) {
    // Pictures of 16 bytes, room for four of them.
    NullDevice device;
    {
        TextureCache cache(device, 64, false);
        Guest guest;
        for (uint32_t n = 0; n < 10; ++n) guest.memory[n * 16] = uint8_t(n + 1);
        for (uint32_t n = 0; n < 10; ++n) guest.get(cache, n * 16);
        cache.end_frame();
        CHECK_EQ(cache.used(), uint64_t(160));         // all of them were needed for this frame
        for (uint32_t frame = 0; frame < 3; ++frame) {
            guest.get(cache, 0);
            guest.get(cache, 16);
            cache.end_frame();
        }
        CHECK_EQ(cache.used(), uint64_t(64));          // within the budget, and no further than needed
        CHECK_EQ(guest.decoded, 10);
        guest.get(cache, 0);
        guest.get(cache, 16);
        CHECK_EQ(guest.decoded, 10);                   // the ones in use stayed
        for (uint32_t n = 0; n < 10; ++n) guest.get(cache, n * 16);
        CHECK_EQ(guest.decoded, 16);                   // six had gone
        cache.clear();
        CHECK_EQ(cache.used(), uint64_t(0));
        guest.get(cache, 0);
        CHECK_EQ(guest.decoded, 17);
    }
    CHECK(device.errors().empty());                    // nothing destroyed twice
}

TEST_CASE(the_oldest_goes_first) {
    NullDevice device;
    TextureCache cache(device, 32, false, 1);
    Guest guest;
    for (uint32_t n = 0; n < 3; ++n) {
        guest.memory[n * 16] = uint8_t(n + 1);
        guest.get(cache, n * 16);
        cache.end_frame();
    }
    CHECK_EQ(cache.used(), uint64_t(32));
    guest.get(cache, 32);
    guest.get(cache, 16);
    CHECK_EQ(guest.decoded, 3);
    guest.get(cache, 0);
    CHECK_EQ(guest.decoded, 4);
}

TEST_CASE(pictures_with_levels) {
    const std::unique_ptr<Device> device = create_software_device();
    TextureCache cache(*device, kPlenty, false);
    const uint8_t bytes[4] = {1, 2, 3, 4};
    const Texture texture = cache.get(1, 0, bytes, [] { return Image{4, 2, Format::r8, {10, 10, 10, 10, 10, 10, 10, 10, 20, 20, 30}, 3}; });
    CHECK(bool(texture));
    CHECK_EQ(cache.used(), uint64_t(11));
    // Level 2, through a program.
    const Texture target = device->create_texture({1, 1, 1, Format::r8, true});
    ProgramBuilder b;
    b.output(b.fetch(0, b.value(0, 0, 2, 0)));
    Vertex v[3];
    v[0].x = -1, v[0].y = 1, v[1].x = 3, v[1].y = 1, v[2].x = -1, v[2].y = -3;
    DrawDesc d;
    d.program = device->create_program(b.finish("level 2"));
    d.vertices = v;
    d.textures[0] = texture;
    PassDesc pass;
    pass.color = target;
    device->begin_pass(pass);
    device->draw(d);
    device->end_pass();
    uint8_t pixel = 0;
    CHECK(device->read_back(target, {}, &pixel, 1));
    CHECK_EQ(int(pixel), 30);
}

TEST_CASE(pictures_that_are_none) {
    // An empty image (the layer does not know the format), and one with too few bytes: no texture, and nobody is asked again.
    NullDevice device;
    TextureCache cache(device, kPlenty, false);
    const uint8_t bytes[4] = {};
    int asked = 0;
    for (int n = 0; n < 3; ++n) {
        CHECK(!cache.get(1, 0, bytes, [&] { ++asked; return Image{}; }));
        CHECK(!cache.get(2, 0, bytes, [&] { ++asked; return Image{4, 4, Format::rgba8, std::vector<uint8_t>(63)}; }));
    }
    CHECK_EQ(asked, 2);
    CHECK_EQ(device.counts().textures, 0u);
    CHECK_EQ(cache.used(), uint64_t(0));
}

TEST_CASE(the_hash) {
    std::vector<uint8_t> bytes(24);
    const uint64_t zeros = hash_memory(bytes);
    CHECK(zeros != hash_memory(std::span<const uint8_t>(bytes).first(23)));                      // the length counts
    CHECK(zeros != hash_memory(std::span<const uint8_t>(bytes).first(16)));
    // The top bit of two words: what plain FNV-1a on words does not see.
    bytes[7] = 0x80;
    const uint64_t one = hash_memory(bytes);
    bytes[15] = 0x80;
    const uint64_t two = hash_memory(bytes);
    CHECK(one != zeros && two != zeros && two != one);
    // Each single bit makes a difference, in whole words and in the rest.
    std::vector<uint64_t> all;
    bytes.assign(13, 0x5A);
    for (int bit = 0; bit < 13 * 8; ++bit) {
        bytes[size_t(bit / 8)] = uint8_t(bytes[size_t(bit / 8)] ^ 1 << bit % 8);
        all.push_back(hash_memory(bytes));
        bytes[size_t(bit / 8)] = uint8_t(bytes[size_t(bit / 8)] ^ 1 << bit % 8);
    }
    int same = 0;
    for (size_t a = 0; a < all.size(); ++a) for (size_t b = a + 1; b < all.size(); ++b) same += all[a] == all[b];
    CHECK_EQ(same, 0);
    // Two pieces one after the other are not the same as the other way round.
    const uint8_t x[3] = {1, 2, 3}, y[3] = {4, 5, 6};
    CHECK(hash_memory(y, hash_memory(x)) != hash_memory(x, hash_memory(y)));
}

TEST_MAIN_BEGIN
RUN(a_changed_byte_decodes_again);
RUN(writes_beside_it);
RUN(looked_at_in_every_frame);
RUN(what_the_key_says);
RUN(the_budget);
RUN(the_oldest_goes_first);
RUN(pictures_with_levels);
RUN(pictures_that_are_none);
RUN(the_hash);
TEST_MAIN_END
