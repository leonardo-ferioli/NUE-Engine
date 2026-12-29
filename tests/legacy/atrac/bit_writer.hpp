// The other direction of common/: bits written one after another, and the codewords of a prefix code. Written apart from the decoder: a codeword is looked up in a list made from the
// counts, where the decoder compares against limits.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace atrac_test {

class BitWriter {
public:
    void put(uint32_t value, uint32_t count) {
        for (uint32_t i = count; i-- > 0;) bits_.push_back(static_cast<uint8_t>((value >> i) & 1));
    }
    void flag(bool set) { put(set ? 1 : 0, 1); }
    size_t size() const { return bits_.size(); }
    std::vector<uint8_t> bytes(size_t at_least = 0) const {
        std::vector<uint8_t> out((bits_.size() + 7) / 8);
        for (size_t i = 0; i < bits_.size(); ++i) out[i / 8] = static_cast<uint8_t>(out[i / 8] | (bits_[i] << (7 - i % 8)));
        if (out.size() < at_least) out.resize(at_least);
        return out;
    }

private:
    std::vector<uint8_t> bits_;
};

class CodeWriter {
public:
    struct Word { uint32_t symbol, bits, length; };

    CodeWriter() = default;
    CodeWriter(const uint8_t* counts, const uint8_t* symbols) {
        uint32_t next = 0;
        for (uint32_t length = 1; length <= 12; ++length) {
            for (uint32_t i = 0; i < counts[length - 1]; ++i) words_.push_back({*symbols++, next++, length});
            next *= 2;
        }
    }
    bool put(BitWriter& out, uint32_t symbol) const {   // false: the code has no such symbol
        for (const Word& word : words_) {
            if (word.symbol != symbol) continue;
            out.put(word.bits, word.length);
            return true;
        }
        return false;
    }
    const std::vector<Word>& words() const { return words_; }

private:
    std::vector<Word> words_;
};

class Dice {                                            // the same numbers on every machine
public:
    explicit Dice(uint32_t seed) : state_(seed * 2654435761u + 1u) {}
    uint32_t next() {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }
    uint32_t below(uint32_t limit) { return (next() >> 8) % limit; }
    int32_t from(int32_t low, int32_t high) { return low + static_cast<int32_t>(below(static_cast<uint32_t>(high - low + 1))); }

private:
    uint32_t state_;
};

}  // namespace atrac_test
