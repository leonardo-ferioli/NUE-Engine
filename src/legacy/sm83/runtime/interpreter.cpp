// One instruction, read from memory as the processor reads it. Decoded by the fields of the opcode: x = bits 7-6, y = 5-3, z = 2-0, p = 5-4, q = 3. The order of accesses and idle cycles is the processor's:
// nue_test_legacy_sm83_interpreter compares the bus of every opcode with a model that was checked against an independent set of 500,000 vectors.
#include "nue_legacy/sm83/ops.hpp"
#include "nue_legacy/sm83/run.hpp"

namespace nue::legacy::sm83 {
namespace {

uint8_t fetch(Context& c) {
    const uint8_t v = read(c, c.pc);
    if (c.halt_bug) c.halt_bug = 0;
    else ++c.pc;
    return v;
}
uint16_t fetch16(Context& c) { const uint8_t low = fetch(c); return uint16_t(fetch(c) << 8 | low); }

uint8_t* reg(Context& c, unsigned i) {
    uint8_t* const r[8] = {&c.b, &c.c, &c.d, &c.e, &c.h, &c.l, nullptr, &c.a};
    return r[i];
}
uint8_t get(Context& c, unsigned i) { return i == 6 ? read(c, hl(c)) : *reg(c, i); }
void put(Context& c, unsigned i, uint8_t v) { if (i == 6) write(c, hl(c), v); else *reg(c, i) = v; }

uint16_t pair(const Context& c, unsigned p) { return p == 0 ? bc(c) : p == 1 ? de(c) : p == 2 ? hl(c) : c.sp; }
void set_pair(Context& c, unsigned p, unsigned v) {
    if (p == 0) set_bc(c, v);
    else if (p == 1) set_de(c, v);
    else if (p == 2) set_hl(c, v);
    else c.sp = uint16_t(v);
}

void alu(Context& c, unsigned y, uint8_t v) {
    switch (y) {
        case 0: ops::add(c, v); break;
        case 1: ops::adc(c, v); break;
        case 2: ops::sub(c, v); break;
        case 3: ops::sbc(c, v); break;
        case 4: ops::and_(c, v); break;
        case 5: ops::xor_(c, v); break;
        case 6: ops::or_(c, v); break;
        default: ops::cp(c, v); break;
    }
}
uint8_t rotate(Context& c, unsigned y, uint8_t v) {
    switch (y) {
        case 0: return ops::rlc(c, v);
        case 1: return ops::rrc(c, v);
        case 2: return ops::rl(c, v);
        case 3: return ops::rr(c, v);
        case 4: return ops::sla(c, v);
        case 5: return ops::sra(c, v);
        case 6: return ops::swap(c, v);
        default: return ops::srl(c, v);
    }
}

void step_cb(Context& c) {
    const uint8_t op = fetch(c);
    const unsigned y = op >> 3 & 7, z = op & 7;
    const uint8_t v = get(c, z);
    switch (op >> 6) {
        case 0: put(c, z, rotate(c, y, v)); break;
        case 1: ops::bit(c, y, v); break;
        case 2: put(c, z, uint8_t(v & ~(1u << y))); break;
        default: put(c, z, uint8_t(v | 1u << y)); break;
    }
}

void step_low(Context& c, unsigned y, unsigned z) {                              // 00-3F
    const unsigned p = y >> 1, q = y & 1;
    switch (z) {
        case 0:
            if (y == 0) break;                                                    // NOP
            if (y == 1) {                                                         // LD (n16),SP
                const uint16_t at = fetch16(c);
                write(c, at, uint8_t(c.sp));
                write(c, uint16_t(at + 1), uint8_t(c.sp >> 8));
            } else if (y == 2) {                                                  // STOP and the byte after it. Its cycles are the console's
                ++c.pc;
                c.bus.stop(c);
            } else {                                                              // JR
                const int8_t e = int8_t(fetch(c));
                if (y == 3 || ops::when(c, y - 4)) { tick(c, 1); c.pc = uint16_t(c.pc + e); }
            }
            break;
        case 1:
            if (q == 0) { set_pair(c, p, fetch16(c)); break; }
            tick(c, 1);
            ops::add_hl(c, pair(c, p));
            break;
        case 2: {
            const uint16_t at = pair(c, p < 2 ? p : 2);
            if (q == 0) write(c, at, c.a); else c.a = read(c, at);
            if (p == 2) set_hl(c, at + 1u);
            if (p == 3) set_hl(c, at - 1u);
            break;
        }
        case 3: tick(c, 1); set_pair(c, p, q == 0 ? pair(c, p) + 1u : pair(c, p) - 1u); break;
        case 4: put(c, y, ops::inc(c, get(c, y))); break;
        case 5: put(c, y, ops::dec(c, get(c, y))); break;
        case 6: put(c, y, fetch(c)); break;
        default:
            switch (y) {
                case 0: ops::rotate_a<ops::rlc>(c); break;
                case 1: ops::rotate_a<ops::rrc>(c); break;
                case 2: ops::rotate_a<ops::rl>(c); break;
                case 3: ops::rotate_a<ops::rr>(c); break;
                case 4: ops::daa(c); break;
                case 5: ops::cpl(c); break;
                case 6: ops::scf(c); break;
                default: ops::ccf(c); break;
            }
    }
}

void lock(Context& c) { c.locked = 1; attention(c); }

void step_high(Context& c, unsigned y, unsigned z) {                             // C0-FF
    const unsigned p = y >> 1, q = y & 1;
    switch (z) {
        case 0:
            if (y < 4) {                                                          // RET cc
                tick(c, 1);
                if (ops::when(c, y)) { c.pc = ops::pop(c); tick(c, 1); }
            } else if (y == 4) { const uint8_t n = fetch(c); write(c, uint16_t(0xFF00 | n), c.a); }
            else if (y == 6) { const uint8_t n = fetch(c); c.a = read(c, uint16_t(0xFF00 | n)); }
            else if (y == 5) { const uint8_t e = fetch(c); tick(c, 2); c.sp = ops::add_sp(c, e); }
            else { const uint8_t e = fetch(c); tick(c, 1); set_hl(c, ops::add_sp(c, e)); }
            break;
        case 1:
            if (q == 0) {
                const uint16_t v = ops::pop(c);
                if (p == 3) ops::set_af(c, v); else set_pair(c, p, v);
            } else if (p == 0 || p == 1) {                                        // RET, RETI
                c.pc = ops::pop(c);
                tick(c, 1);
                if (p == 1) { c.ime = 1; attention(c); }
            } else if (p == 2) c.pc = hl(c);
            else { tick(c, 1); c.sp = hl(c); }
            break;
        case 2:
            if (y < 4) { const uint16_t to = fetch16(c); if (ops::when(c, y)) { tick(c, 1); c.pc = to; } }
            else if (y == 4) write(c, uint16_t(0xFF00 | c.c), c.a);
            else if (y == 5) { const uint16_t at = fetch16(c); write(c, at, c.a); }
            else if (y == 6) c.a = read(c, uint16_t(0xFF00 | c.c));
            else { const uint16_t at = fetch16(c); c.a = read(c, at); }
            break;
        case 3:
            if (y == 0) { const uint16_t to = fetch16(c); tick(c, 1); c.pc = to; }
            else if (y == 1) step_cb(c);
            else if (y == 6) { c.ime = 0; c.ei_delay = 0; }
            else if (y == 7) { c.ei_delay = 1; attention(c); }
            else lock(c);
            break;
        case 4:
        case 5: {
            if (z == 5 && q == 0) { tick(c, 1); ops::push(c, p == 3 ? ops::af(c) : pair(c, p)); break; }
            if (z == 4 ? y >= 4 : p != 0) { lock(c); break; }
            const uint16_t to = fetch16(c);                                      // CALL
            if (z == 5 || ops::when(c, y)) { tick(c, 1); ops::push(c, c.pc); c.pc = to; }
            break;
        }
        case 6: alu(c, y, fetch(c)); break;
        default: tick(c, 1); ops::push(c, c.pc); c.pc = uint16_t(y * 8); break;  // RST
    }
}

}  // namespace

void step(Context& c) {
    const uint8_t op = fetch(c);
    const unsigned y = op >> 3 & 7, z = op & 7;
    switch (op >> 6) {
        case 0: step_low(c, y, z); break;
        case 1:
            if (op == 0x76) { c.halted = 1; attention(c); }
            else put(c, y, get(c, z));
            break;
        case 2: alu(c, y, get(c, z)); break;
        default: step_high(c, y, z); break;
    }
}

}  // namespace nue::legacy::sm83
