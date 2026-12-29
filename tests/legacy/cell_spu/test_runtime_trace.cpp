// NUE_SPU_TRACE: each image that runs, and each code that has none, is in the log once.
#include "nue/core.h"
#include "test_runtime.hpp"

using namespace nue::legacy::cell_spu;
using namespace nue::legacy::cell_spu::test;

namespace {
std::vector<std::string> lines;                                         // of this module
void NUE_CALL keep(void*, const nue_log_record* record) { if (std::strcmp(record->tag, "cell_spu") == 0) lines.emplace_back(record->message); }
int with(const std::string& text) {
    int n = 0;
    for (const std::string& line : lines) n += line.find(text) != std::string::npos;
    return n;
}
void switch_on() {                                                      // before anything asks for it
#if defined(_WIN32)
    _putenv_s("NUE_SPU_TRACE", "1");
#else
    setenv("NUE_SPU_TRACE", "1", 1);
#endif
}

Assembler known(uint32_t address) {
    Assembler a(address);
    a.i(Op::il, 3, 7);
    a.i(Op::bra, 0x5000);
    a.i(Op::il, 9, 9);                                                  // address + 8: nobody translated it
    a.back();
    return a;
}
SPU_FUNC(known_program) {
    ctx.r[3] = spu_il(7);
    SPU_GO(0x5000);
}
}  // namespace

TEST_CASE(what_ran) {
    nue_log_sink_desc sink;
    NUE_STRUCT_INIT(&sink);
    sink.kind = NUE_LOG_SINK_CALLBACK;
    sink.callback = keep;
    nue_log_sink_id id = 0;
    CHECK_EQ(nue_log_add_sink(&sink, &id), NUE_OK);

    const Assembler a = known(0x4000);
    add("the known one", a, {{0x4000, known_program}});
    Assembler b(0x5000);
    b.i(Op::ai, 3, 3, 1);
    b.i(Op::brasl, 0, 0x4008);
    b.stop(1);
    for (int n = 0; n < 3; ++n) {
        auto s = make(a);
        b.place(s->ls);
        CHECK(s->run(0x4000) == kStopped);
        CHECK(s->word(3) == 8 && s->word(9) == 9);
    }
    char hash[24];
    CHECK_EQ(with("\"the known one\" runs"), 1);
    CHECK_EQ(with("0x04000 to 0x04010"), 1);
    std::snprintf(hash, sizeof hash, "0x%016llX", static_cast<unsigned long long>(code_hash(a.bytes())));
    CHECK_EQ(with(hash), 1);
    CHECK_EQ(with("interpreted: 0x05000 to 0x0500C"), 1);
    std::snprintf(hash, sizeof hash, "0x%016llX", static_cast<unsigned long long>(code_hash(b.bytes())));
    CHECK_EQ(with(hash), 1);
    CHECK_EQ(with("with \"ai $3, $3, 1\""), 1);
    CHECK_EQ(with("interpreted: 0x04008 to 0x04010"), 1);               // a place without a function, and whose image it is
    CHECK_EQ(with("\"the known one\" has no function there"), 1);
    CHECK_EQ(lines.size(), size_t(3));
    if (nue_test::failures()) for (const std::string& line : lines) std::printf("  %s\n", line.c_str());
    CHECK_EQ(nue_log_remove_sink(id), NUE_OK);
}

TEST_MAIN_BEGIN
switch_on();
RUN(what_ran);
TEST_MAIN_END
