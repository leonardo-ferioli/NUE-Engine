#include "run.hpp"

namespace integer_test {

void run_bits(Run& r) {
    X86Context& c = r.ctx();
    // what each does to a bit
    const struct { const char* name; uint32_t (*after)(uint32_t v, uint32_t bit); } kForms[] = {{"bt", [](uint32_t v, uint32_t) { return v; }}, {"bts", [](uint32_t v, uint32_t bit) { return v | bit; }},
        {"btr", [](uint32_t v, uint32_t bit) { return v & ~bit; }}, {"btc", [](uint32_t v, uint32_t bit) { return v ^ bit; }}};
    for (const auto& form : kForms) {
        const std::string name = form.name;
        for (const uint32_t v : kCorners)
            for (const uint32_t index : {0u, 5u, 31u, 32u, 63u, 0xFFFFFFFFu}) {
                const uint32_t bit = 1u << index % 32;
                CHECK_EQ(r.call(name + "_register", {v, index}), form.after(v, bit));
                CHECK_EQ(c.ecx.u32, (v & bit) != 0 ? 1u : 0u);
            }
        // a string of bits around kData + 0x100: the index goes up and down
        for (const int32_t index : {0, 31, 32, 100, -1, -32, -33, -1000}) {
            for (uint32_t n = 0; n < 0x200; n += 4) r.guest.put(kData + n, 0xA5A5F00F);
            const uint32_t word = uint32_t((index + 1024) / 32 - 32) * 4, bit = 1u << (index & 31), place = kData + 0x100 + word;
            CHECK_EQ(r.call(name + "_string", {kData + 0x100, uint32_t(index)}), (0xA5A5F00F & bit) != 0 ? 1u : 0u);
            CHECK_EQ(r.guest.get(place), form.after(0xA5A5F00F, bit));
            int others = 0;
            for (uint32_t n = 0; n < 0x200; n += 4) others += r.guest.get(kData + n) != 0xA5A5F00F;
            CHECK(others <= (form.after(0xA5A5F00F, bit) != 0xA5A5F00F ? 1 : 0));
            r.guest.put(place, 0xA5A5F00F);
            CHECK_EQ(r.call(name + "_string16", {kData + 0x100, uint32_t(index) & 0xFFFF}), (0xA5A5F00F & bit) != 0 ? 1u : 0u);      // the same bits, in halves of the words
            CHECK_EQ(r.guest.get(place), form.after(0xA5A5F00F, bit));
        }
        r.guest.put(kData, 0x0000FFF0);
        r.guest.put(kData + 4, 0);
        CHECK_EQ(r.call(name + "_constant", {kData}), 0u);           // bit 35 of an immediate is bit 3, of the first word
        CHECK_EQ(r.guest.get(kData), form.after(0x0000FFF0, 8));
        CHECK_EQ(r.guest.get(kData + 4), 0u);
    }
    for (const uint32_t v : kCorners) {
        uint32_t first = 77, last = 78;
        for (uint32_t n = 32; n-- > 0;) if (v >> n & 1) first = n;
        for (uint32_t n = 0; n < 32; ++n) if (v >> n & 1) last = n;
        CHECK_EQ(r.call("scan", {v}), first);
        CHECK(c.edx.u32 == last && c.ecx.u32 == (v == 0));
        first = 0;                                                   // nothing in the lower half: the destination as it was
        for (uint32_t n = 16; n-- > 0;) if (v >> n & 1) first = n;
        CHECK_EQ(r.call("scan16", {v}), 0xAAAA0000u | first);
    }
}

}  // namespace integer_test
