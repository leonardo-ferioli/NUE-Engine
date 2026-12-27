// Vector unit 0 in macro mode through the whole path: assembled (make_ee_float_vu0.cpp), translated by nue_mips_recomp, compiled, run. Here: what calculates. The registers, the memory and the programs of the unit are
// in test_ee_float_unit.cpp. The truth: what a PlayStation 2 answered where ps2autotests asked (tests/vu, ISC, commit 97469ffb; the lines are quoted), and for every operation, lane and flag the rules written another
// way (ee_float_reference.hpp).
#include "ee_float_reference.hpp"
#include "ee_float_vu0_machine.hpp"
#include "ee_float_vu0_operations.hpp"

using namespace nue::legacy::mips;
using namespace nue::legacy::mips::test;
namespace reference = ee_float_reference;

namespace {

struct State { Vec4 x, y, acc; uint32_t q, i, mac, status; uint8_t over; };
State some_state(reference::Random& random) {
    State s = {};
    for (unsigned n = 0; n < 4; ++n) {
        s.x.u32[n] = random.operand();
        s.y.u32[n] = random.beside(s.x.u32[n]);
        const bool over = random.next() % 8 == 0;
        s.over = uint8_t(s.over | (over ? 8u >> n : 0u));
        s.acc.u32[n] = over ? 0x7FFFFFFF | (random.next() & 0x80000000) : random.next() % 2 ? random.operand() : random.beside(reference::mul(s.x.u32[n], s.y.u32[n]).bits);
    }
    s.q = random.beside(s.x.u32[0]);
    s.i = random.beside(s.x.u32[2]);
    s.mac = random.next() & 0xFFFF;
    s.status = random.next() & 0xFFF;
    return s;
}
void set(UnitMachine& m, const State& s) {
    m.ctx.vf[1] = s.x;
    m.ctx.vf[2] = s.y;
    m.ctx.vf[3] = m.ctx.vf[4] = kGarbage;
    m.ctx.vacc = s.acc;
    m.ctx.vacc_over = s.over;
    m.ctx.vu_q.u32 = s.q;
    m.ctx.vu_i.u32 = s.i;
    m.ctx.vu_mac = s.mac;
    m.ctx.vu_status = s.status;
    m.ctx.vu_clip = 0x00ABCDEF;
}
// What stays as it was, whatever the operation
void check_the_rest(UnitMachine& m, const State& s, const std::string& name) {
    expect(m.ctx.vu_q.u32, s.q, name + ", Q");
    expect(m.ctx.vu_i.u32, s.i, name + ", I");
    expect(m.ctx.vu_clip, 0x00ABCDEF, name + ", clip flags");
}

// The four lanes of an operation
void calculate(const VectorOperation& o, const State& s, reference::Outcome (&lanes)[4]) {
    for (unsigned n = 0; n < 4; ++n) {
        uint32_t x = s.x.u32[n], y = s.y.u32[n];
        switch (o.operand) {
        case 'q': y = s.q; break;
        case 'i': y = s.i; break;
        case 'v': break;
        default: y = s.y.u32[o.operand == 'w' ? 3 : o.operand - 'x']; break;
        }
        const bool over = s.over >> (3 - n) & 1;
        char symbol = o.symbol;
        if (symbol == 'o') {                                                    // x from y and z, y from z and x, z from x and y; w is not written
            if (n == 3) { lanes[n] = {}; continue; }
            x = s.x.u32[(n + 1) % 3];
            y = s.y.u32[(n + 2) % 3];
            symbol = o.to_acc ? '*' : 's';
        }
        switch (symbol) {
        case '+': lanes[n] = reference::add(x, y); break;
        case '-': lanes[n] = reference::sub(x, y); break;
        case '*': lanes[n] = reference::mul(x, y); break;
        case 'a': lanes[n] = reference::madd(s.acc.u32[n], over, x, y, false); break;
        case 's': lanes[n] = reference::madd(s.acc.u32[n], over, x, y, true); break;
        case '>': lanes[n] = {reference::maximum(x, y)}; break;
        default: lanes[n] = {reference::minimum(x, y)}; break;
        }
    }
}
Vec4 placed(const Vec4& before, const reference::Outcome (&lanes)[4], unsigned dest) {
    Vec4 v = before;
    for (unsigned n = 0; n < 4; ++n) if (dest >> (3 - n) & 1) v.u32[n] = lanes[n].bits;
    return v;
}
uint8_t over_after(uint8_t before, const reference::Outcome (&lanes)[4], unsigned dest) {
    for (unsigned n = 0; n < 4; ++n) if (dest >> (3 - n) & 1) before = uint8_t((before & ~(8u >> n)) | (lanes[n].over ? 8u >> n : 0u));
    return before;
}

}  // namespace

TEST_CASE(every_vector_operation) {
    UnitMachine m;
    reference::Random random;
    const std::vector<VectorOperation> operations = vector_operations();
    CHECK_EQ(operations.size(), size_t(5 * 7 + 1 + 2 * 6 + 5 * 7 + 1));
    unsigned looked = 0;
    for (const VectorOperation& o : operations) {
        const bool cross = o.symbol == 'o';
        for (unsigned round = 0; round < 150; ++round) {
            const State s = some_state(random);
            reference::Outcome lanes[4];
            calculate(o, s, lanes);
            const int failures = nue_test::failures();
            // `dest`: the lanes that have flags. They are written too, unless the destination is vf0.
            const auto check = [&](const std::string& name, const Vec4& got, const Vec4& before, unsigned dest, bool written = true) {
                const std::string about = name + " of " + text(s.x) + " and " + text(s.y);
                expect(got, written ? placed(before, lanes, dest) : before, about);
                expect(m.ctx.vu_mac, o.flags() ? reference::mac(lanes, dest) : s.mac, about + ", MAC");
                expect(m.ctx.vu_status, o.flags() ? reference::status(s.status, reference::mac(lanes, dest), lanes, dest) : s.status, about + ", status");
                if (o.to_acc) expect(m.ctx.vacc_over, over_after(s.over, lanes, dest), about + ", what the accumulator remembers");
                else { expect(m.ctx.vacc, s.acc, about + ", accumulator"); CHECK_EQ(m.ctx.vacc_over, s.over); }
                check_the_rest(m, s, name);
            };
            for (const DestName& d : kDests) {
                if (cross && d.dest != vu0::xyzw) continue;
                const std::string name = o.name + "_" + d.name;
                set(m, s);
                m.run(name);
                check(name, o.to_acc ? m.ctx.vacc : m.ctx.vf[3], o.to_acc ? s.acc : kGarbage, cross ? unsigned(vu0::xyz) : d.dest);
                expect(m.ctx.vf[1], s.x, name + " changes its first operand");
                expect(m.ctx.vf[2], s.y, name + " changes its second operand");
                if (o.to_acc) expect(m.ctx.vf[3], kGarbage, name + " changes vf3");
            }
            const unsigned dest = cross ? vu0::xyz : vu0::xyzw;
            if (!o.to_acc) {
                set(m, s);
                m.run(o.name + "_to_first");
                check(o.name + "_to_first", m.ctx.vf[1], s.x, dest);
                set(m, s);
                m.run(o.name + "_to_second");
                check(o.name + "_to_second", m.ctx.vf[2], s.y, dest);
                set(m, s);
                m.run(o.name + "_to_zero");
                check(o.name + "_to_zero", m.ctx.vf[3], kGarbage, dest, false);
            }
            if (o.flags()) {
                // vsub.w of 1 and 1 comes right after it: MAC and the first four bits of status are of that one, the bits that stay of both
                set(m, s);
                m.run(o.name + "_unseen");
                expect(o.to_acc ? m.ctx.vacc : m.ctx.vf[3], placed(o.to_acc ? s.acc : kGarbage, lanes, vu0::xyz), o.name + "_unseen");
                if (o.to_acc) CHECK_EQ(m.ctx.vacc_over, over_after(s.over, lanes, vu0::xyz));
                expect(m.ctx.vf[4], vec(0x1337, 0x1338, 0x1339, 0), o.name + "_unseen, the second operation");
                expect(m.ctx.vu_mac, 0x0001, o.name + "_unseen, MAC");
                const uint32_t between = reference::status(s.status, reference::mac(lanes, vu0::xyz), lanes, vu0::xyz);
                expect(m.ctx.vu_status, (between & 0xFF0) | 0x041, o.name + "_unseen, status");
            }
            if (nue_test::failures() != failures) break;
            ++looked;
        }
    }
    CHECK_EQ(looked, 84u * 150);
}

TEST_CASE(lane_by_lane) {
    UnitMachine m;
    reference::Random random;
    const auto one = [](const std::string& name, const Vec4& v, unsigned n) -> uint32_t {
        const uint32_t x = v.u32[n];
        if (name == "vabs") return x & 0x7FFFFFFF;
        if (name == "vmove") return x;
        if (name == "vmr32") return v.u32[(n + 1) % 4];
        const int places = std::atoi(name.c_str() + 5);
        return name[1] == 'i' ? reference::from_int(x, places) : reference::to_int(x, places);
    };
    for (const LaneOperation& o : kLaneOperations) {
        for (unsigned round = 0; round < 200; ++round) {
            State s = some_state(random);
            if (round % 2) for (uint32_t& x : s.x.u32) x = (x & 0x807FFFFF) | (0x3B800000 + (random.next() % 40 << 23));                  // where conversions do something
            Vec4 wanted;
            for (unsigned n = 0; n < 4; ++n) wanted.u32[n] = one(o.name, s.x, n);
            for (const DestName& d : kDests) {
                const std::string name = std::string(o.name) + "_" + d.name;
                set(m, s);
                m.run(name);
                Vec4 v = kGarbage;
                for (unsigned n = 0; n < 4; ++n) if (d.dest >> (3 - n) & 1) v.u32[n] = wanted.u32[n];
                expect(m.ctx.vf[3], v, name + " of " + text(s.x));
                CHECK_EQ(m.ctx.vu_mac, s.mac);
                CHECK_EQ(m.ctx.vu_status, s.status);
                check_the_rest(m, s, name);
            }
            set(m, s);
            m.run(std::string(o.name) + "_to_itself");
            expect(m.ctx.vf[1], wanted, std::string(o.name) + " to itself, of " + text(s.x));
            m.run(std::string(o.name) + "_to_zero");
        }
    }
}

TEST_CASE(divider) {
    UnitMachine m;
    reference::Random random;
    const char* const names[4] = {"x", "y", "z", "w"};
    for (unsigned round = 0; round < 1200; ++round) {
        const State s = some_state(random);
        const unsigned lane = round % 4;
        const uint32_t x = s.x.u32[lane], y = s.y.u32[(lane + 1) % 4];
        const struct { const char* name; reference::Outcome r; } kinds[] = {{"vdiv_", reference::div(x, y)}, {"vsqrt_", reference::root(y)}, {"vrsqrt_", reference::rsqrt(x, y)}};
        for (const auto& kind : kinds) {
            const std::string name = std::string(kind.name) + names[lane];
            set(m, s);
            m.run(name);
            expect(m.ctx.vu_q.u32, kind.r.bits, name + " of " + text(s.x) + " and " + text(s.y));
            // status: I is bit 4, D bit 5, and again 6 further up, where they stay
            const uint32_t now = (kind.r.invalid ? 0x10u : 0u) | (kind.r.by_zero ? 0x20u : 0u);
            expect(m.ctx.vu_status, (s.status & ~0x30u) | now | now << 6, name + ", status");
            CHECK_EQ(m.ctx.vu_mac, s.mac);
            expect(m.ctx.vf[1], s.x, name);
            expect(m.ctx.vf[2], s.y, name);
        }
    }
}

// tests/vu/games/triace.expected: products and sums with I on vector unit 0
//   b063b75b 8701ce82 46fcc888 793cc535
//   b3e2a618 8b5b19e9 4b1ed4a7 7d1ca47b
//   42546666 c7f079b3 4b1ed5e7 7d1ca47b
TEST_CASE(sums_and_products_that_a_console_made) {
    UnitMachine m;
    const Vec4 numbers = vec(0xB063B75B, 0x8701CE82, 0x46FCC888, 0x793CC535), products = vec(0xB3E2A618, 0x8B5B19E9, 0x4B1ED4A7, 0x7D1CA47B), sums = vec(0x42546666, 0xC7F079B3, 0x4B1ED5E7, 0x7D1CA47B);
    const uint32_t factors[4] = {0x42FECCCD, 0x43D80D3E, 0x43A0DA10, 0x43546E14}, terms[4] = {0x42546666, 0xC7F079B3, 0x43A02666, 0x42F23333};
    for (unsigned n = 0; n < 4; ++n) {
        m.ctx.vf[1] = numbers;
        m.ctx.vu_i.u32 = factors[n];
        m.run("vmuli_xyzw");
        expect(m.ctx.vf[3].u32[n], products.u32[n], "vmuli");
        m.ctx.vf[1] = m.ctx.vf[3];
        m.ctx.vu_i.u32 = terms[n];
        m.run("vaddi_xyzw");
        expect(m.ctx.vf[3].u32[n], sums.u32[n], "vaddi");
    }
}

// tests/vu/upper/clip.expected
TEST_CASE(clipping) {
    UnitMachine m;
    constexpr uint32_t two = 0x40000000, minus_two = 0xC0000000, minus_one = 0xBF800000, most = 0x7FFFFFFF, least = 0xFFFFFFFF;
    const Vec4 full = vec(two, two, two, two), full_negative = vec(minus_two, minus_two, minus_two, minus_two), half = vec(two, minus_two, two, minus_two), half_negative = vec(minus_two, two, minus_two, two);
    const auto same_four = [](uint32_t v) { return vec(v, v, v, v); };
    const struct { const char* name; Vec4 v, limit; uint32_t flags; } recorded[] = {
        {"FULL POS x -1", full, same_four(minus_one), 0x15},          {"FULL NEG x -1", full_negative, same_four(minus_one), 0x2A}, {"HALF POS x -1", half, same_four(minus_one), 0x19},
        {"HALF NEG x -1", half_negative, same_four(minus_one), 0x26}, {"HALF NEG x  0", half_negative, same_four(0), 0x26},         {"HALF NEG x -0", half_negative, same_four(0x80000000), 0x26},
        {" 0 x -0", same_four(0), same_four(0x80000000), 0},          {"-0 x  0", same_four(0x80000000), same_four(0), 0},          {"FULL POS x FULL POS", full, full, 0},
        {"HALF NEG x HALF NEG", half_negative, half_negative, 0},     {"MIN x 0", same_four(least), same_four(0), 0x2A},            {"MAX x 0", same_four(most), same_four(0), 0x15},
        {"0 x MIN", same_four(0), same_four(least), 0},               {"0 x MAX", same_four(0), same_four(most), 0},
        // not in the record: a small number is zero on both sides
        {"small x 0", same_four(0x007FFFFF), same_four(0), 0},        {"1 x small", same_four(0x3F800000), same_four(0x807FFFFF), 0x15},
    };
    for (const auto& r : recorded) {
        m.ctx.vf[1] = r.v;
        m.ctx.vf[2] = r.limit;
        m.ctx.vu_clip = 0;
        expect(m.call("vclipw"), r.flags, r.name);
        m.ctx.vu_clip = 0x00FFFFFF;                                              // the ones before move up, the oldest falls out
        expect(m.call("vclipw"), 0x00FFFFC0 | r.flags, r.name);
    }
    // "Multi test": the flags after each of the four, of which the record shows the low half: 0015, 056a, 0a99, 0666
    m.ctx.vf[1] = full;
    m.ctx.vf[2] = full_negative;
    m.ctx.vf[3] = half;
    m.ctx.vf[4] = half_negative;
    m.ctx.vu_clip = 0;
    const uint32_t out = kData;
    m.call("clip4", out);
    const uint32_t after[4] = {0x0015, 0x056A, 0x0A99, 0x0666};
    for (uint32_t n = 0; n < 4; ++n) expect(m.inner.read<uint32_t>(out + 4 * n) & 0xFFF, after[n], "one of four");
}

// tests/vu/lower/random.expected
TEST_CASE(random_numbers) {
    UnitMachine m;
    m.ctx.vf[1] = vec(0x01234567, 0x89ABCDEF, 0xFEDCBA98, 0x76543210);
    const char* const names[4] = {"x", "y", "z", "w"};
    const uint32_t first[4] = {0x3FA34567, 0x3FABCDEF, 0x3FDCBA98, 0x3FD43210}, mixed[4] = {0x3FA34567, 0x3F888888, 0x3FD43210, 0x3F800000};
    const uint32_t next[4][4] = {{0x3FC68ACE, 0x3F8D159D, 0x3F9A2B3B, 0x3FB45677}, {0x3FD79BDE, 0x3FAF37BC, 0x3FDE6F79, 0x3FBCDEF2}, {0x3FB97530, 0x3FF2EA61, 0x3FE5D4C3, 0x3FCBA987}, {0x3FA86420, 0x3FD0C840, 0x3FA19081, 0x3FC32102}};
    for (unsigned n = 0; n < 4; ++n) {
        m.run(std::string("vrinit_") + names[n]);
        expect(m.ctx.vf[3], vec(first[n], first[n], first[n], first[n]), "vrinit, vrget");
        expect(m.call("cfc2_20"), first[n] & 0x7FFFFF, "cfc2 of R");
        for (const uint32_t v : next[n]) {
            m.run("vrnext");
            expect(m.ctx.vf[3], vec(v, v, v, v), "vrnext");
        }
    }
    m.ctx.vu_r = 0x3F800000;
    for (unsigned n = 0; n < 4; ++n) {
        m.ctx.vf[3] = kGarbage;
        m.run(std::string("vrxor_") + names[n]);
        expect(m.ctx.vf[3], vec(mixed[n], 0x1338, mixed[n], 0x133A), "vrxor, vrget.xz");
    }
    m.ctx.vu_r = 0x3FFFFFFF;
    m.run("vrnext_to_zero");
    expect(m.ctx.vu_r, 0x3FFFFFFE, "vrnext to vf0");
}

// The same two operations with readers in different places. Whatever the recompiler leaves out, everybody who reads sees what the console's registers would have held.
TEST_CASE(flags_reach_their_readers) {
    UnitMachine m;
    reference::Random random;
    const uint32_t out = kData;
    for (unsigned round = 0; round < 300; ++round) {
        Vec4 v[5];
        for (unsigned n = 0; n < 4; ++n) {
            v[1].u32[n] = random.operand();
            v[2].u32[n] = random.beside(v[1].u32[n]);
            v[3].u32[n] = random.operand();
            v[4].u32[n] = random.beside(v[3].u32[n]);
        }
        reference::Outcome sum[4], product[4];
        for (unsigned n = 0; n < 4; ++n) {
            sum[n] = reference::add(v[1].u32[n], v[2].u32[n]);
            product[n] = reference::mul(v[3].u32[n], v[4].u32[n]);
        }
        const uint32_t before = random.next() & 0xFFF, mac_of_sum = reference::mac(sum, vu0::xyzw), mac_of_product = reference::mac(product, vu0::xyz);
        const uint32_t after_sum = reference::status(before, mac_of_sum, sum, vu0::xyzw), after_both = reference::status(after_sum, mac_of_product, product, vu0::xyz);
        const auto call = [&](const char* name, uint32_t x = 0) {
            for (unsigned k = 1; k < 5; ++k) m.ctx.vf[k] = v[k];
            m.ctx.vu_status = before;
            m.ctx.vu_mac = 0xFFFF;
            return m.call(name, x);
        };
        const auto at_the_end = [&](const std::string& name, uint32_t mac, uint32_t status) {
            expect(m.ctx.vu_mac, mac, name + ", MAC at the end");
            expect(m.ctx.vu_status, status, name + ", status at the end");
        };
        expect(call("flags_of_the_last", out), after_both, "status");
        expect(m.inner.read<uint32_t>(out), mac_of_product, "MAC");
        at_the_end("flags_of_the_last", mac_of_product, after_both);
        expect(call("flags_of_both", out), after_both, "status after both");
        expect(m.inner.read<uint32_t>(out), mac_of_sum, "MAC of the first");
        expect(m.inner.read<uint32_t>(out + 4), after_sum, "status of the first");
        expect(m.inner.read<uint32_t>(out + 8), mac_of_product, "MAC of the second");
        expect(call("flags_on_one_way", 0), 0, "nobody reads");
        at_the_end("flags_on_one_way, the way with both", mac_of_product, after_both);
        expect(call("flags_on_one_way", 1), mac_of_sum, "MAC on the other way");
        at_the_end("flags_on_one_way, the way with one", mac_of_sum, after_sum);
        const uint32_t turns = 1 + round % 5;
        expect(call("flags_around_a_loop", turns), 0x000F + (turns - 1) * mac_of_product, "MAC, every turn");
        CHECK_EQ(m.ctx.vu_mac, mac_of_product);
        expect(call("flags_for_a_callee"), mac_of_sum, "MAC in a function that was called");
        expect(call("flags_cleared"), reference::status(0, mac_of_product, product, vu0::xyz) | (before & 0x30), "status, cleared in between");
        if (nue_test::failures()) break;
    }
}

TEST_CASE(functions) {
    UnitMachine m;
    reference::Random random;
    const uint32_t matrix = kData, in = matrix + 0x100, out = matrix + 0x1000, count = 60;
    const auto number = [&] { return 0x3F000000 + (random.next() & 0x81FFFFFF); };
    Vec4 rows[4], points[count];
    for (uint32_t k = 0; k < 4; ++k) { for (uint32_t& x : rows[k].u32) x = number(); m.set_quad(matrix + 16 * k, rows[k]); }
    for (uint32_t k = 0; k < count; ++k) { for (uint32_t& x : points[k].u32) x = number(); m.set_quad(in + 16 * k, points[k]); }
    set32(m.ctx.r[4], out);
    set32(m.ctx.r[5], in);
    set32(m.ctx.r[6], count);
    set32(m.ctx.r[7], matrix);
    m.run("transform");
    for (uint32_t k = 0; k < count; ++k) {
        Vec4 wanted;
        for (unsigned n = 0; n < 4; ++n) {
            uint32_t sum = reference::mul(rows[0].u32[n], points[k].u32[0]).bits;
            for (unsigned row = 1; row < 4; ++row) sum = reference::madd(sum, false, rows[row].u32[n], points[k].u32[row], false).bits;
            wanted.u32[n] = sum;
        }
        const uint32_t q = reference::div(0x3F800000, wanted.u32[3]).bits;
        for (unsigned n = 0; n < 3; ++n) wanted.u32[n] = reference::mul(wanted.u32[n], q).bits;
        expect(m.quad(out + 16 * k), wanted, "a point");
    }
    expect(m.quad(out + 16 * count), Vec4{}, "behind the last point");

    // (1, 0, 0) x (0, 1, 0) = (0, 0, 1), and one with numbers: (1, 2, 3) x (4, 5, 6) = (-3, 6, -3)
    m.ctx.vf[1] = vec(0x3F800000, 0, 0, 0);
    m.ctx.vf[2] = vec(0, 0x3F800000, 0, 0);
    m.ctx.vf[3] = kGarbage;
    m.run("cross");
    expect(m.ctx.vf[3], vec(0, 0, 0x3F800000, 0x133A), "a cross product");
    m.ctx.vf[1] = vec(0x3F800000, 0x40000000, 0x40400000, 0);
    m.ctx.vf[2] = vec(0x40800000, 0x40A00000, 0x40C00000, 0);
    m.run("cross");
    expect(m.ctx.vf[3], vec(0xC0400000, 0x40C00000, 0xC0400000, 0x133A), "another");
}

TEST_MAIN_BEGIN
RUN(every_vector_operation);
RUN(lane_by_lane);
RUN(divider);
RUN(sums_and_products_that_a_console_made);
RUN(clipping);
RUN(random_numbers);
RUN(flags_reach_their_readers);
RUN(functions);
TEST_MAIN_END
