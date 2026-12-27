// What a register can hold, as far as the instructions before it show: a number, something that nobody knows but that is the same thing wherever it turns up, or an
// expression of those. Equal values are one object, so that `cmp r0, #5; mov r4, r0; ldrls pc, [pc, r4, lsl #2]` finds its bound by comparing pointers.
#pragma once
#include <cstdint>
#include <unordered_set>

namespace nue::legacy::arm::tool::a32 {

struct Expr {
    enum class Kind : uint8_t { Constant, Leaf, Choice, Add, Sub, And, Or, Xor, Lsl, Lsr, Asr, Ror, Load };      // Choice: one of a few constants
    Kind kind = Kind::Constant;
    uint8_t bytes = 0;                  // Load: of memory that nothing changes, at the address `a`
    bool sign = false;                  // Load
    uint16_t size = 1;                  // expressions in it: what grows too large is no longer followed
    uint64_t value = 0;                 // Constant: the number, and bit 32 when pc or a relocation made it. Leaf: who made it
    const Expr *a = nullptr, *b = nullptr;

    bool constant() const { return kind == Kind::Constant; }
    uint32_t number() const { return uint32_t(value); }
    bool place() const { return constant() && value >> 32; }
};
using Value = const Expr*;              // null: not followed

enum class Origin : uint8_t {
    Entry,      // it was in the register when the function began
    Caller,     // it was on the stack when the function began, `at` bytes above the stack pointer
    Popped,     // taken from the stack by the instruction `at`, from a place that was lost sight of
    Made,       // by the instruction `at`, in a way that is not followed
    Either,     // by the instruction `at` if its condition held
    Met,        // ways with different values meet `at`
};
inline Origin origin_of(Value v) { return Origin(v->value >> 40); }
inline int register_of(Value v) { return int(v->value >> 32 & 0xFF); }
inline uint32_t at_of(Value v) { return uint32_t(v->value); }
inline bool is_leaf(Value v, Origin origin, int reg) { return v && v->kind == Expr::Kind::Leaf && origin_of(v) == origin && register_of(v) == reg; }

uint32_t compute(Expr::Kind kind, uint32_t a, uint32_t b);              // the operations of two operands, shifts as the processor does them by a register

// The values of one function.
class Pool {
public:
    Value constant(uint32_t v, bool place = false);
    Value leaf(Origin origin, uint32_t at, int reg);
    Value make(Expr::Kind kind, Value a, Value b);                      // simplified; null when an operand is, or when it grows too large
    Value load(Value address, uint32_t bytes, bool sign);
    Value choice(Value a, Value b);                                     // of constants and choices; null when there are more than a few
    void clear() { found_.clear(); }
private:
    struct Hash { size_t operator()(const Expr& e) const; };
    struct Same { bool operator()(const Expr& x, const Expr& y) const; };
    Value keep(const Expr& e) { return &*found_.insert(e).first; }
    std::unordered_set<Expr, Hash, Same> found_;                        // its elements stay where they are
};

}  // namespace nue::legacy::arm::tool::a32
