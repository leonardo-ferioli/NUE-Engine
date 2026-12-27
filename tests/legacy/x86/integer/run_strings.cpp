#include "run.hpp"

namespace integer_test {

void run_strings(Run& r) {
    X86Context& c = r.ctx();
    char* const text = reinterpret_cast<char*>(r.memory(kData));
    const auto address = [&](const char* p) { return uint32_t(p - text) + kData; };
    // memory fills with its first byte, element after element
    std::memset(text, '.', 64);
    text[0] = '#';
    r.call("fill_over", {kData, 20});
    CHECK(std::string(text, 22) == std::string(21, '#') + ".");

    for (uint32_t n = 0; n < 256; ++n) text[n] = char(n * 5 + 1);
    for (uint32_t n = 0; n < 40; ++n) {
        std::memset(text + 0x200, 0, 64);
        CHECK_EQ(r.call("copy", {kData + 0x201, kData + 3, n}), kData + 0x201 + n);
        CHECK(std::memcmp(text + 0x201, text + 3, n) == 0 && text[0x200] == 0 && text[0x201 + n] == 0);
    }
    // upwards onto itself from below, and downwards: what memmove needs
    std::string want(text + 8, 40);
    r.call("copy", {kData, kData + 8, 40});
    CHECK(std::string(text, 40) == want);
    want.assign(text, 40);
    CHECK_EQ(r.call("copy_down", {kData + 6 + 36, kData + 36, 10}), kData - 4);
    CHECK(std::string(text + 6, 40) == want && !(c.eflags & X86_DF));
    // upwards onto itself from above: every word is copied from what was written before
    for (uint32_t n = 0; n < 8; ++n) r.guest.put(kData + 4 * n, n + 1);
    r.call("copy", {kData + 8, kData, 24});
    CHECK(r.guest.get(kData + 8) == 1 && r.guest.get(kData + 12) == 2 && r.guest.get(kData + 16) == 1 && r.guest.get(kData + 28) == 2);
    CHECK_EQ(r.call("copy_words", {kData + 0x40, kData, 5}), kData + 0x4A);
    CHECK(std::memcmp(text + 0x40, text, 10) == 0);

    std::memset(text, 0, 64);
    CHECK_EQ(r.call("fill", {kData + 4, 0x44332211, 3}), kData + 4 + 15);
    CHECK(r.guest.get(kData) == 0 && r.guest.get(kData + 4) == 0x44332211 && r.guest.get(kData + 12) == 0x44332211 && r.guest.get(kData + 16) == 0x00112211);

    std::memcpy(text, "one/two/three", 14);
    CHECK_EQ(r.call("length", {kData}), 13u);
    CHECK_EQ(r.call("length", {kData + 13}), 0u);
    CHECK_EQ(r.call("find_last", {kData + 12, 13, '/'}), kData + 7);
    CHECK_EQ(r.call("find_last", {kData + 12, 13, 'o'}), kData + 6);
    CHECK_EQ(r.call("find_last", {kData + 12, 13, 'x'}), 0u);
    std::memcpy(text + 32, "one/two/thrfe", 14);
    CHECK_EQ(r.call("compare", {address(text), address(text + 32), 13}), 0xFFFFFFFFu);
    CHECK_EQ(r.call("compare", {address(text + 32), address(text), 13}), 1u);
    CHECK_EQ(r.call("compare", {address(text), address(text + 32), 11}), 0u);
    CHECK_EQ(r.call("compare", {address(text), address(text + 32), 0}), 0u);          // nothing compared: the flags of the xor
    text[1] = char(0xFF);                                                             // bytes compare without sign
    CHECK_EQ(r.call("compare", {address(text), address(text + 32), 13}), 1u);
    text[1] = 'n';
    CHECK_EQ(r.call("compare_words", {address(text), address(text + 32), 4}), 1u);    // the third word differs
    CHECK_EQ(r.call("compare_words", {address(text), address(text + 32), 2}), 0u);
    std::memcpy(text, "aabbccdd", 8);
    std::memcpy(text + 32, "eeffccgg", 8);
    CHECK_EQ(r.call("first_equal", {address(text), address(text + 32), 4}), 1u);
    for (uint32_t n = 0; n < 6; ++n) r.guest.put(kData + 4 * n, n < 4 ? 7 : 8);
    CHECK_EQ(r.call("skip", {kData, 7, 6}), 1u);
    CHECK_EQ(r.call("sum_of_words", {kData, 4}), 14u);
    std::memcpy(text, "\x01" "same more", 10);
    std::memcpy(text + 32, "\x02" "same less", 10);
    CHECK_EQ(r.call("step_pairs", {address(text), address(text + 32)}), 0x0101u);
    for (uint32_t n = 0; n < 4; ++n) r.guest.put(GuestHost::kBlock + 0x100 + 4 * n, 0x01010101 * (n + 0x80));
    CHECK_EQ(r.call("from_the_block", {kData, 3}), 0x83u);
    CHECK(r.guest.get(kData) == 0x80808080 && r.guest.get(kData + 8) == 0x82828282);

    // the second view of memory, and across the end of what the guest has below it
    r.guest.put(kData + 0x80, 0x12345678);
    r.guest.put(kData + 0x84, 0x9ABCDEF0);
    CHECK_EQ(r.call("copy", {0xF0000000 + kData + 0x100, kData + 0x80, 8}), 0xF0000000 + kData + 0x108);
    CHECK_EQ(r.guest.get(kData + 0x104), 0x9ABCDEF0u);
    r.call("copy", {kData + 0x140, 0xF0000000 + kData + 0x100, 7});
    CHECK_EQ(r.guest.get(kData + 0x144), 0x00BCDEF0u | (r.guest.get(kData + 0x144) & 0xFF000000));
    r.call("fill_over", {0xF0000000 + kData + 0x100, 6});
    CHECK_EQ(r.guest.get(kData + 0x100), 0x78787878u);
    CHECK_EQ(r.guest.get(kData + 0x104), 0x9A787878u);
    CHECK(r.machine.accesses.empty());                                                // none of it was hardware
}

}  // namespace integer_test
