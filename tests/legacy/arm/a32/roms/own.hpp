// An image of our own that is built like arm.gba and thumb.gba of gba-tests and has the parts of them that are hardest on a recompiler and on this harness, so that both are
// tested where those images are not at hand. Every test ends with the zero flag set, or its number goes to r12; then the image waits for the picture, which is where the
// run ends.
//
// The tests are translated from arm/{block_transfer,data_processing,single_transfer}.asm and thumb/memory.asm of https://github.com/jsmolka/gba-tests, commit a7113b6 (MIT,
// Copyright (c) 2019 Julian Smolka; licenses/gba-tests-MIT.txt); the number of the original is beside each.
#pragma once
#include "a32/roms/rom.hpp"
#include "a32_asm.hpp"

namespace roms {

inline constexpr uint32_t kOwnTests = 22;                               // the last one fails in the image `wrong`: does the harness say so?

class Own {
public:
    explicit Own(bool wrong) : wrong_(wrong) {}
    std::vector<uint8_t> make() {
        using namespace arm_test;
        a.b("main");
        while (a.here() < kRom + kHeaderBytes) a.word(0);
        a.label("main");
        a.mov(0, imm(4));
        a.orr(0, 0, imm(0x400));
        a.mov(1, imm(0x04000000));
        a.strh(0, 1);                                                   // the display's control register
        a.mov(12, imm(0));
        a.mov(11, imm(0x03000000));                                     // r11: free memory
        a.add(11, 11, imm(0x400));

        loads_of_pc();
        blocks_of_nothing();
        modes();
        bases();
        in_thumb();

        a.mov(0, imm(1));                                               // the last one
        a.cmp(0, imm(wrong_ ? 2 : 1));
        end();
        a.label("eval");
        a.push(3);
        a.mov(0, imm(0x04000000));
        for (const char* wait : {"while the picture is blank", "until it is"}) {
            a.label(wait);
            a.ldr(1, 0, 4);
            a.tst(1, imm(1));
            a.b(wait, wait[0] == 'w' ? NE : EQ);
        }
        a.pop(3);
        a.label("idle");
        a.b("idle");
        if (number_ != kOwnTests + 1) throw std::runtime_error("own.hpp has " + std::to_string(number_ - 1) + " tests");
        return a.finish();
    }

private:
    std::string failed() const { return "failed " + std::to_string(number_); }
    void say_so() { a.mov(12, arm_test::imm(number_)); a.b("eval"); }
    void end() {                                                        // equal: on to the next one
        a.b(failed(), arm_test::NE);
        a.add(11, 11, arm_test::imm(0x80));
        a.b("after " + std::to_string(number_));
        a.label(failed());
        say_so();
        a.label("after " + std::to_string(number_++));
    }

    void loads_of_pc() {
        using namespace arm_test;
        a.adr(1, "loaded by ldm");                                      // 509
        a.stm(11, 3, Block::DB, true);
        a.ldm(11, 0x8001, Block::IA, true);
        say_so();
        a.label("loaded by ldm");
        a.cmp(0, reg(0));
        end();

        a.adr(0, "loaded by ldr");                                      // 357
        a.str(0, 11);
        a.mem(Mem::LDR, 15, 11, 32, At::Post);
        say_so();
        a.label("loaded by ldr");
        a.sub(11, 11, imm(32));
        a.ldr(1, 11);
        a.cmp(0, reg(1));
        end();

        a.stm(11, 0x8001, Block::DB, true);                             // 510: pc is stored 12 further
        a.mov(0, reg(15));
        a.ldm(11, 6, Block::IA, true);
        a.cmp(0, reg(2));
        end();

        a.mov(0, imm(0));                                               // 226: a call of the next instruction
        a.mov(2, reg(14));
        a.bl("next");
        a.label("next");
        a.mov(1, reg(14));
        a.mov(14, reg(2));
        a.add(0, 15, reg(0));
        a.add(1, 1, imm(16));
        a.cmp(1, reg(0));
        end();

        a.mov(0, imm(32));                                              // 355
        a.str(0, 11);
        a.ldr(1, 11, 3);
        a.cmp(1, reg(0, ROR, 24));
        end();

        a.mem(Mem::LDR, 0, 15, -8);                                     // 363: a load of the instruction itself
        a.mov(1, imm(0x08));
        a.orr(1, 1, imm(0x1F0000));
        a.orr(1, 1, imm(0xE5000000));
        a.cmp(0, reg(1));
        end();
    }

    void blocks_of_nothing() {
        using namespace arm_test;
        a.adr(0, "loaded by nothing");                                  // 513
        a.str(0, 11);
        a.mov(0, reg(11));
        a.word(0xE8B00000);                                             // ldmia r0!, {}
        say_so();
        a.label("loaded by nothing");
        a.sub(0, 0, imm(0x40));
        a.cmp(0, reg(11));
        end();

        struct Store { uint32_t word; int32_t at; bool up; };
        for (const Store s : {Store{0xE8A00000, 0, true}, Store{0xE8200000, -0x3C, false}, Store{0xE9200000, -0x40, false}, Store{0xE9A00000, 4, true}}) {     // 515, 530 to 532
            a.mov(0, reg(11));
            a.word(s.word);                                             // stm r0!, {}
            a.mov(1, reg(15));
            a.mem(Mem::LDR, 2, 11, s.at);
            a.cmp(2, reg(1));
            a.b(failed(), NE);
            a.dp(s.up ? SUB : ADD, 0, 0, imm(0x40));
            a.cmp(0, reg(11));
            end();
        }
    }

    void modes() {
        using namespace arm_test;
        const auto enter = [&] {                                        // FIQ mode with another r8, and system mode saved
            a.mov(8, imm(32));
            a.msr(9, imm(0x11));
            a.mov(8, imm(64));
            a.msr(9, imm(0x1F), true);
        };
        enter();                                                        // 223
        a.word(0xE25FF004);                                             // subs pc, pc, #4
        a.cmp(8, imm(32));
        end();

        enter();                                                        // 234: this comparison takes the saved status register
        a.word(0xE15FF000);                                             // cmp pc, pc, r0
        a.nop();
        a.nop();
        a.b(failed(), EQ);
        a.cmp(8, imm(32));
        end();

        a.mov(8, imm(0));                                               // 235: and goes on with the next instruction
        a.word(0xE15FF000);
        a.mov(8, imm(1));
        a.cmp(8, imm(1));
        end();

        a.mov(0, reg(11));                                              // 511
        a.mov(8, imm(32));
        a.msr(9, imm(0x11));
        a.mov(8, imm(64));
        a.stm(0, 0x300, Block::DB, false, true);
        a.msr(9, imm(0x1F));
        a.mem(Mem::LDR, 1, 0, -8);
        a.cmp(1, imm(32));
        end();

        a.mov(1, imm(10));                                              // 512
        a.str(1, 11);
        a.mov(0, reg(11));
        a.msr(9, imm(0x11));
        a.mov(8, imm(11));
        a.ldm(0, 0x300, Block::IA, false, true);
        a.nop();
        a.cmp(8, imm(11));
        a.b(failed(), NE);
        a.msr(9, imm(0x1F));
        a.cmp(8, imm(10));
        end();
    }

    void bases() {
        using namespace arm_test;
        a.mov(0, imm(10));                                              // 516: what is loaded into the base stays
        a.mov(1, reg(11));
        a.stm(1, 5, Block::DB, true);
        a.ldm(1, 6, Block::IA, true);
        a.cmp(1, imm(10));
        end();

        a.mov(0, reg(11));                                              // 518: the base first in the list goes out as it was
        a.stm(0, 3, Block::DB, true);
        a.ldm(0, 6, Block::IA, true);
        a.cmp(1, reg(11));
        end();

        a.mov(1, reg(11));                                              // 522: and later in the list as it is afterwards
        a.stm(1, 15, Block::DB, true);
        a.ldm(1, 0xF0, Block::IA, true);
        a.sub(0, 11, imm(16));
        a.cmp(0, reg(5));
        end();
    }

    // In Thumb state r6 is the free memory. The two halves of the numbers' way back lie in ARM code.
    void in_thumb() {
        using namespace arm_test;
        const auto leave = [&] {                                        // to `say_so` in ARM state
            a.t_mov(0, number_);
            a.t_mov_any(12, 0);
            a.align(4);
            a.t_bx(15);
            a.half(0x46C0);
            a.b("eval");
        };
        a.adr(0, "thumb", 1);
        a.bx(0);
        a.label("thumb");
        a.t_mov_any(6, 11);
        a.t_mov_any(0, 6);                                              // 229
        a.half(0xC000);                                                 // stm r0!, {}
        a.t_mov_any(1, 15);
        a.t_ldr(2, 6);
        a.t_alu(Alu::CMP, 2, 1);
        a.t_b("thumb failed 1", NE);
        a.t_sub(0, 0x40);
        a.t_alu(Alu::CMP, 0, 6);
        a.t_b("thumb after 1", EQ);
        a.label("thumb failed 1");
        leave();
        a.label("thumb after 1");
        ++number_;
        a.t_adr(0, "thumb loaded by nothing");                          // 227
        a.t_str(0, 6);
        a.t_mov_any(0, 6);
        a.half(0xC800);                                                 // ldm r0!, {}
        a.label("thumb failed 2");
        a.align(4);
        leave();
        a.label("thumb loaded by nothing");
        a.t_sub(0, 0x40);
        a.t_alu(Alu::CMP, 0, 6);
        a.t_b("thumb failed 2", NE);
        ++number_;
        a.align(4);
        a.t_adr(0, "arm again");
        a.t_bx(0);
        a.align(4);
        a.label("arm again");
    }

    arm_test::A32Asm a{kRom};
    bool wrong_;
    uint32_t number_ = 1;
};

inline std::vector<uint8_t> own(bool wrong) { return Own(wrong).make(); }

}  // namespace roms
