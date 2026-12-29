// Guest registers in local variables, by the text: what is stored before a call and loaded behind it, what others see of a loop, of a slow access of memory, of a
// comparison, and which functions are left alone. That the text still does the same is the business of the guests in a32/locals and a64/locals.
#include "nue_test.h"
#include "tool/locals/locals.hpp"

using namespace nue::legacy::arm::tool::locals;

static Result g_result;

static std::string kept(const Machine& m, const std::string& body) {
    std::string text = std::string(m.function()) + "(f) {\n" + body + "}\n";
    g_result = to_locals(m, text);
    return text;
}
static std::string narrow(const std::string& body, bool convention = false, bool pages = false, uint32_t most = 15) { return kept(*a32_machine({.general = most, .vectors = 0, .convention = convention, .pages = pages}), body); }
static std::string wide(const std::string& body, uint32_t general, uint32_t vectors = 0, bool convention = false) { return kept(*a64_machine({.general = general, .vectors = vectors, .convention = convention, .pages = false}), body); }

static void same(const std::string& text, const std::string& wanted, int line) {
    CHECK(text == wanted);
    if (text != wanted) std::printf("  line %d, refused \"%s\", got\n%s  wanted\n%s", line, g_result.refused.c_str(), text.c_str(), wanted.c_str());
}
static void holds(const std::string& text, const std::string& part, bool wanted, int line) {
    const bool there = text.find(part) != std::string::npos;
    CHECK(there == wanted);
    if (there != wanted) std::printf("  line %d, refused \"%s\": \"%s\" %s\n%s", line, g_result.refused.c_str(), part.c_str(), wanted ? "is not in" : "is in", text.c_str());
}
#define SAME(text, wanted) same(text, wanted, __LINE__)
#define HAS(text, part) holds(text, part, true, __LINE__)
#define HAS_NOT(text, part) holds(text, part, false, __LINE__)

static const std::string kCall = R"(    c.r[4] = c.r[4] + 1;
    c.r[4] = c.r[4] + c.r[5];
    A32_CALL(g, 0x100u, 0x10u);
    c.r[6] = c.r[4] + c.r[4];
    c.r[6] = c.r[6] + c.r[4];
    A32_RETURN(c.r[14]);
)";
TEST_CASE(around_a_call) {
    SAME(narrow(kCall), R"(A32_FUNC(f) {
    [[maybe_unused]] uint32_t r4_ = c.r[4]; [[maybe_unused]] uint32_t r6_ = 0;
    r4_ = r4_ + 1;
    r4_ = r4_ + c.r[5];
    c.r[4] = r4_; A32_CALL(g, 0x100u, 0x10u); r4_ = c.r[4];
    r6_ = r4_ + r4_;
    r6_ = r6_ + r4_;
    c.r[6] = r6_; A32_RETURN(c.r[14]);
}
)");
    CHECK(g_result.changed && g_result.kept.count() == 2 && g_result.loads == 2 && g_result.stores == 2);
    // r4 comes back from a call as it was, says the convention. The callee saves it, and so it still has to be in the context.
    HAS(narrow(kCall, true), "    c.r[4] = r4_; A32_CALL(g, 0x100u, 0x10u);\n");
    // The best one alone.
    const std::string one = narrow(kCall, false, false, 1);
    HAS(one, "r4_ = r4_ + 1;");
    HAS(one, "c.r[6] = r4_ + r4_;");
}
TEST_CASE(nothing_to_gain) {
    const std::string body = "    c.r[0] = c.r[0] + 1;\n    A32_RETURN(c.r[14]);\n";
    SAME(narrow(body), "A32_FUNC(f) {\n" + body + "}\n");
    CHECK(!g_result.changed && g_result.refused.empty());
}
TEST_CASE(statements_without_braces) {
    const std::string text = narrow(R"(    c.r[4] = c.r[4] + c.r[4];
    c.r[4] = c.r[4] + 2;
    if (to == 0x100u) A32_CALL(g, 0x100u, 0x10u);
    else A32_CALL_KEY(to, 0x10u);
    c.r[4] = c.r[4] + 3;
    c.r[4] = c.r[4] + 4;
    A32_JUMP(c.r[4]);
)");
    HAS(text, "    if (to == 0x100u) { c.r[4] = r4_; A32_CALL(g, 0x100u, 0x10u); r4_ = c.r[4]; }\n    else { c.r[4] = r4_; A32_CALL_KEY(to, 0x10u); r4_ = c.r[4]; }\n");
    HAS(text, "    c.r[4] = r4_; A32_JUMP(r4_);\n");
}
static const std::string kLoop = R"(L_00000008: ;
    c.r[0] = c.r[0] + c.r[1];
    c.r[2] = c.r[2] - 1;
    if (c.r[2] != 0) {
        A32_POLL(1, 0x8u);
        goto L_00000008;
    }
    A32_RETURN(c.r[14]);
)";
TEST_CASE(a_loop_that_polls) {
    const std::string text = narrow(kLoop);
    HAS(text, "        A32_POLL_KEEPING(1, 0x8u, c.r[0] = r0_; c.r[2] = r2_;, r0_ = c.r[0]; r1_ = c.r[1]; r2_ = c.r[2];);\n");
    HAS(text, "    r0_ = r0_ + r1_;\n");
    HAS(text, "    if (r2_ != 0) {\n");
    HAS(text, "    c.r[0] = r0_; c.r[2] = r2_; A32_RETURN(c.r[14]);\n");
    // Coming back into the middle of it: the head goes there with everything loaded, because the switch is behind the declarations.
    HAS(narrow("    switch (c.r[15]) {\n        case 0x8u: goto L_00000008;\n    }\n" + kLoop), "uint32_t r2_ = c.r[2];\n    switch (c.r[15]) {\n");
}
TEST_CASE(memory_with_devices) {
    const std::string body = R"(    c.r[0] = c.r[0] + 1;
    c.r[0] = c.r[0] + c.r[0];
    c.r[1] = A32_LDR(c.r[0] + 4);
    {
        const uint32_t a = c.r[13];
        const uint32_t v4 = A32_LD32(a);
        const uint32_t v5 = A32_LD32(a + 4);
        A32_ST32(a + 8, c.r[0]);
        c.r[0] = v4 + v5;
    }
    if (c.z) A32_STR(c.r[0], c.r[0]);
    A32_RETURN(c.r[14]);
)";
    const std::string paged = narrow(body, false, true);
    HAS(paged, "    A32_SHOW_IF(a32_is_device<A32_M>(c.read_pages, r0_ + 4), c.r[0] = r0_;); c.r[1] = A32_LDR(r0_ + 4);\n");
    HAS(paged, "        A32_SHOW_IF(a32_is_device<A32_M>(c.read_pages, a) || a32_is_device<A32_M>(c.read_pages, a + 4), c.r[0] = r0_;); const uint32_t v4 = A32_LD32(a);\n        const uint32_t v5 = A32_LD32(a + 4);\n");
    HAS(paged, "        A32_SHOW_IF(a32_is_device<A32_M>(c.write_pages, a + 8), c.r[0] = r0_;); A32_ST32(a + 8, r0_);\n");
    HAS(paged, "    if (c.z) { A32_SHOW_IF(a32_is_device<A32_M>(c.write_pages, r0_), c.r[0] = r0_;); A32_STR(r0_, r0_); }\n");
    HAS_NOT(narrow(body), "A32_SHOW_IF");                               // memory that is one block has no devices
    HAS(narrow("    c.r[0] = c.r[0] + 1;\n    c.r[0] = c.r[0] + 2;\n    A32_ALIGNED(c.r[0], 8u, 0x10u);\n    c.r[0] = A32_LDREX(c.r[0]);\n    A32_JUMP(c.r[0]);\n"),
        "    A32_SHOW_IF((r0_) & ((8u) - 1u), c.r[0] = r0_;); A32_ALIGNED(r0_, 8u, 0x10u);\n");
}
TEST_CASE(flags_of_32_bit_code) {
    const std::string body = R"(L_00000008: ;
    c.r[0] = a32_qadd(c.r[1], c.r[2], c.q);
    c.c = c.r[0] >> 31;
    if (c.c && !c.z) goto L_00000008;
    c.r[3] = a32_status(c);
    A32_CALL(g, 0x100u, 0x10u);
    A32_RETURN(c.r[14]);
)";
    const std::string text = narrow(body);
    HAS(text, "r0_ = a32_qadd(r1_, r2_, q_);\n    c_ = r0_ >> 31;\n    if (c_ && !z_) goto L_00000008;\n    c.c = c_; c.q = q_; c.r[3] = a32_status(c);\n");
    HAS(text, "    c.r[0] = r0_; A32_CALL(g, 0x100u, 0x10u);\n");
    // By the convention nobody asks for the carry behind a call, but Q is not theirs to lose.
    HAS(narrow("L_00000008: ;\n    c.r[0] = a32_qadd(c.r[1], c.r[2], c.q);\n    c.c = c.r[0] >> 31;\n    if (c.c) goto L_00000008;\n    A32_CALL(g, 0x100u, 0x10u);\n    A32_RETURN(c.r[14]);\n", true),
        "    c.r[0] = r0_; c.q = q_; A32_CALL(g, 0x100u, 0x10u);\n");
}
TEST_CASE(what_is_not_understood) {
    const std::string twice = "    c.r[0] = c.r[0] + 1;\n    c.r[0] = c.r[0] + c.r[0];\n    c.r[0] = c.r[0] + c.r[0];\n";
    const auto refused = [&](const std::string& more, const std::string& why) {
        const std::string body = twice + more + "    A32_RETURN(c.r[14]);\n";
        SAME(narrow(body, false, true), "A32_FUNC(f) {\n" + body + "}\n");
        CHECK(!g_result.changed && g_result.refused.find(why) != std::string::npos);
        if (g_result.refused.find(why) == std::string::npos) std::printf("  \"%s\" is not \"%s\"\n", g_result.refused.c_str(), why.c_str());
    };
    refused("    A32_NEW(3);\n", "A32_NEW");
    refused("    a32_new(c, 3);\n", "the context, given to a32_new");
    refused("    c.r[n] = 3;\n", "c.r");
    refused("    c.host->stop(c);\n", "c.host");
    refused("    c.bank_spsr[0] = 1;\n", "c.bank_spsr");
    refused("    uint32_t* const p = &c.r[0];\n", "the address of a register");
    refused("    while (c.r[0]) c.r[0] = 0;\n", "while");
    refused("    goto L_10;\n", "L_10, which is nowhere");
    refused("    { const uint32_t r0_ = 3; c.r[1] = r0_; }\n", "its own name r0_");
    refused("    c.r[1] = A32_LDR(A32_LDR(c.r[0]));\n", "an address that comes from a device");
    refused("    { const uint32_t a = c.r[1], v = A32_LDR(a); c.r[2] = v; }\n", "declares");
    refused("    c.r[1] = A32_MRC(15, 0, 1, 0, 0) + c.r[2];\n", "beside a word");
    refused("    if (A32_MRC(15, 0, 1, 0, 0)) c.r[1] = 2;\n", "a condition that changes registers");
    refused("    c.r[1] = (3;\n", "bracket");
    refused("    c.r[1] = 3 @ 4;\n", "the character @");
    CHECK_EQ(g_result.kept.count(), 0u);
}

TEST_CASE(flags_of_64_bit_code) {
    const std::string body = R"(L_8: ;
    {  // 8 subs x0, x0, #1
        c.x[0] = a64_subs<uint64_t>(c, c.x[0], 0x1ull);
    }
    {  // C b.ge 8
        if (c.n == c.o) {
            goto L_8;
        }
    }
    {
        c.x[1] = uint64_t(!c.z && c.n == c.o) + c.c + uint64_t(c.n != c.o ? 1 : c.o);
    }
    {
        A64_CALL(g, A64_IMAGE(p, 0x14ull));
    }
    {
        if (c.z) a64_subs<uint64_t>(c, c.x[0], 0x5ull);
        else a64_set_flags(c, 4);
    }
    {
        return;
    }
)";
    const std::string text = wide(body, 6);
    HAS(text, "        x0_ = a64_local_subs<uint64_t>(n_, z_, c_, l_, x0_, 0x1ull);\n");
    HAS(text, "        if (!l_) {\n            goto L_8;\n");
    HAS(text, "uint64_t(!z_ && !l_) + c_ + uint64_t((l_ != 0) ? 1 : (n_ != l_));\n");
    HAS(text, "c.n = n_; c.z = z_; c.c = c_; c.o = n_ ^ l_; A64_CALL(g, A64_IMAGE(p, 0x14ull)); x0_ = c.x[0]; n_ = c.n; z_ = c.z; c_ = c.c; l_ = c.n ^ c.o;\n");
    HAS(text, "        if (z_) a64_local_subs<uint64_t>(n_, z_, c_, l_, ");
    HAS(text, "        else a64_local_set_flags(n_, z_, c_, l_, 4);\n");
    HAS(text, "        c.n = n_; c.z = z_; c.c = c_; c.o = n_ ^ l_; return;\n");
    // By the convention the flags of a function are its own.
    const std::string own = wide(body, 6, 0, true);
    HAS_NOT(own, "c.o = n_ ^ l_");
    HAS(own, "        c.x[0] = x0_; A64_CALL(g, A64_IMAGE(p, 0x14ull));");
    // A comparison of floating-point numbers writes the context: the locals are loaded from there.
    HAS(wide("L_8: ;\n    {\n        a64_fcmp_d(c, a64_d(c.v[0]), a64_d(c.v[1]));\n    }\n    {\n        if (c.n != c.o) {\n            goto L_8;\n        }\n    }\n    {\n        if (c.z) {\n            goto L_8;\n        }\n    }\n    {\n        return;\n    }\n", 6),
        "        a64_fcmp_d(c, a64_d(c.v[0]), a64_d(c.v[1])); n_ = c.n; z_ = c.z; c_ = c.c; l_ = c.n ^ c.o;\n");
}
TEST_CASE(vector_registers) {
    const std::string body = R"(L_8: ;
    {
        c.v[0] = a64_v(a64_fmadd_s(c, a64_s(c.v[1]), a64_s(c.v[2]), a64_s(c.v[0])));
    }
    {
        c.v[3] = A64_LOAD128(c.x[0]);
        c.v[1] = 0x3F800000ull;
    }
    {
        A64_STORE128(c.x[0], c.v[0]);
        if (c.x[0] != 0) {
            goto L_8;
        }
    }
    {
        A64_CALL(g, A64_IMAGE(p, 0x14ull));
    }
    {
        return;
    }
)";
    const std::string text = wide(body, 0, 2);
    HAS(text, "        v0_ = a64_local_v( a64_v(a64_fmadd_s(c, a64_s(a64_local_q(v1_)), a64_s(c.v[2]), a64_s(a64_local_q(v0_)))));\n");
    HAS(text, "        v1_ = a64_local_v( 0x3F800000ull);\n");
    HAS(text, "        A64_STORE128(c.x[0], a64_local_q(v0_));\n");
    HAS(text, "c.v[0] = a64_local_q(v0_); c.v[1] = a64_local_q(v1_); A64_CALL(g, ");
    HAS(text, "A64Local v0_ = a64_local_v(c.v[0]);");
    CHECK_EQ(g_result.kept.count(), 2u);
}
TEST_CASE(calculations_and_the_rounding_mode) {
    // The mode is the host processor's: two equal sums with a change of it between them are two sums, and only what comes out of the context again is new to the compiler.
    const std::string sums = R"(    {
        c.v[8] = a64_v(a64_fadd_d(c, a64_d(c.v[8]), a64_d(c.v[8])));
    }
    {
        c.v[8] = a64_v(a64_fadd_d(c, a64_d(c.v[8]), a64_d(c.v[9])));
    }
    {
        BETWEEN
    }
    {
        c.v[10] = a64_v(a64_fadd_d(c, a64_d(c.v[8]), a64_d(c.v[8])));
    }
    {
        c.v[11] = a64_v(a64_fadd_d(c, a64_d(c.v[8]), a64_d(c.v[8])));
    }
    {
        return;
    }
)";
    const auto with = [](std::string body, const std::string& between) { return body.replace(body.find("BETWEEN"), 7, between); };
    const std::string call = "A64_CALL(g, A64_IMAGE(p, 0x14ull));";
    HAS(wide(with(sums, "a64_set_fpcr(c, c.x[0]);"), 0, 8), "        c.v[8] = a64_local_q(v8_); a64_set_fpcr(c, c.x[0]); v8_ = a64_local_v(c.v[8]);\n");
    HAS(wide(with(sums, call), 0, 8, true), "        c.v[8] = a64_local_q(v8_); " + call + " v8_ = a64_local_v(c.v[8]);\n");

    // The convention holds where nothing is calculated.
    const std::string counting = "    c.x[19] = c.x[19] + 0x1ull;\n    c.x[19] = c.x[19] + c.x[19];\n    " + call + "\n    c.x[0] = c.x[19] + 0x1ull;\n    c.x[1] = c.x[19] + 0x2ull;\n    MORE\n    return;\n";
    const auto more = [&](const std::string& what) { std::string body = counting; return body.replace(body.find("MORE"), 4, what); };
    HAS(wide(more("c.v[0] = c.x[1];"), 6, 0, true), "    c.x[19] = x19_; " + call + "\n");
    HAS(wide(more("c.v[0] = a64_v(a64_scvtf_d(c, int64_t(c.x[19])));"), 6, 0, true), "    c.x[19] = x19_; " + call + " x19_ = c.x[19];\n");
    HAS(wide(more("a64_fcmp_d(c, a64_d(c.v[0]), 0.0);"), 6, 0, true), "    c.x[19] = x19_; " + call + " x19_ = c.x[19];\n");

    // The same for the VFP, whose registers stay in the context: what goes there from a local may not be known either.
    HAS(narrow("    c.r[4] = c.r[4] + 1;\n    c.r[4] = c.r[4] + c.r[5];\n    c.sw[0] = c.r[4];\n    A32_VMSR(c.r[0]);\n    c.sw[1] = c.r[4];\n    A32_RETURN(c.r[14]);\n"),
        "    c.r[4] = r4_; A32_VMSR(c.r[0]); r4_ = c.r[4];\n");
    HAS(narrow("    c.s[0] = a32_vcvt_f32_s32(c.sw[0], c.fpscr);\n" + kCall, true), "    c.r[4] = r4_; A32_CALL(g, 0x100u, 0x10u); r4_ = c.r[4];\n");
}
TEST_CASE(places_where_a_longjmp_lands) {
    // The text of a function with a resume point. What the handler finds in the context is what the jump put there.
    const std::string text = wide(R"(    const uint64_t entry = c.x[31];
    uint64_t at = 0;
    for (;;) {
        try {
            switch (at) {
            case 0x10: goto L_10;
            default: break;
            }
    {
        c.x[19] = c.x[0] + c.x[19];
    }
    {
        A64_CALL(g, A64_IMAGE(p, 0x10ull));
    }
L_10: ;
    {
        c.x[19] = c.x[19] + c.x[0];
    }
    {
        c.x[0] = c.x[19] + c.x[19];
    }
    {
        return;
    }
        } catch (const A64Resume& r) {
            at = r.target - p_image;
            switch (at) {
            case 0x10:
                if (c.x[31] < entry) continue;
                break;
            default: break;
            }
            throw;
        }
    }
)", 1);
    HAS(text, "uint64_t x19_ = c.x[19];\n    const uint64_t entry = c.x[31];\n");
    HAS(text, "        } catch (const A64Resume& r) { x19_ = c.x[19];\n");
    HAS(text, "        c.x[19] = x19_; A64_CALL(g, A64_IMAGE(p, 0x10ull)); x19_ = c.x[19];\n");
    HAS(text, "            throw;\n");
    CHECK_EQ(g_result.stores, 2u);
}

TEST_MAIN_BEGIN
    RUN(around_a_call);
    RUN(nothing_to_gain);
    RUN(statements_without_braces);
    RUN(a_loop_that_polls);
    RUN(memory_with_devices);
    RUN(flags_of_32_bit_code);
    RUN(what_is_not_understood);
    RUN(flags_of_64_bit_code);
    RUN(vector_registers);
    RUN(calculations_and_the_rounding_mode);
    RUN(places_where_a_longjmp_lands);
TEST_MAIN_END
