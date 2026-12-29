// arc4random and its family, sceRandomGetRandomNumber, sceKernelUuidCreate.
#include "process/random.hpp"
#include "process/functions.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <mutex>
#include <random>

namespace nue::legacy::ps4::system::process {
namespace {

// The stream cipher of RFC 8439, whose blocks for a secret key look like noise to whoever does not have it.
class Generator {
public:
    void fill(uint8_t* to, size_t bytes) {
        while (bytes) {
            if (left_ == 0) next_block();
            const size_t n = std::min(bytes, left_);
            std::memcpy(to, block_ + sizeof block_ - left_, n);
            std::memset(block_ + sizeof block_ - left_, 0, n);              // what has been given out is not kept
            left_ -= n;
            to += n;
            bytes -= n;
        }
    }

private:
    static constexpr uint32_t kBlocksPerKey = 1 << 14;

    static void quarter(uint32_t* s, int a, int b, int c, int d) {
        s[a] += s[b]; s[d] = std::rotl(s[d] ^ s[a], 16);
        s[c] += s[d]; s[b] = std::rotl(s[b] ^ s[c], 12);
        s[a] += s[b]; s[d] = std::rotl(s[d] ^ s[a], 8);
        s[c] += s[d]; s[b] = std::rotl(s[b] ^ s[c], 7);
    }
    void next_block() {
        if (blocks_ == 0) {
            std::random_device source;
            state_[0] = 0x61707865; state_[1] = 0x3320646E; state_[2] = 0x79622D32; state_[3] = 0x6B206574;           // "expand 32-byte k"
            for (int i = 4; i < 16; ++i) state_[i] = source();                                                        // the key, where to begin, and the nonce
            blocks_ = kBlocksPerKey;
        }
        uint32_t s[16];
        std::memcpy(s, state_, sizeof s);
        for (int round = 0; round < 10; ++round) {
            quarter(s, 0, 4, 8, 12); quarter(s, 1, 5, 9, 13); quarter(s, 2, 6, 10, 14); quarter(s, 3, 7, 11, 15);
            quarter(s, 0, 5, 10, 15); quarter(s, 1, 6, 11, 12); quarter(s, 2, 7, 8, 13); quarter(s, 3, 4, 9, 14);
        }
        for (int i = 0; i < 16; ++i) s[i] += state_[i];
        std::memcpy(block_, s, sizeof block_);
        left_ = sizeof block_;
        ++state_[12];
        --blocks_;
    }
    uint32_t state_[16] = {};
    uint8_t block_[64] = {};
    size_t left_ = 0;
    uint32_t blocks_ = 0;
};

}  // namespace

void random_bytes(void* to, size_t bytes) {
    static std::mutex mutex;
    static auto* generator = new Generator;
    std::lock_guard lock(mutex);
    generator->fill(static_cast<uint8_t*>(to), bytes);
}

uint32_t arc4random() {
    uint32_t v;
    random_bytes(&v, sizeof v);
    return v;
}
void arc4random_buf(void* to, uint64_t bytes) { if (to) random_bytes(to, size_t(bytes)); }
uint32_t arc4random_uniform(uint32_t limit) {                               // every number below `limit` as often as the others
    if (limit < 2) return 0;
    const uint32_t uneven = (0u - limit) % limit;                           // 2^32 mod limit: that many at the beginning would come up once too often
    uint32_t v;
    do v = arc4random(); while (v < uneven);
    return v % limit;
}
void arc4random_stir() {}                                                   // the generator takes a new key by itself
void arc4random_addrandom(uint8_t*, int32_t) {}

int32_t sceKernelUuidCreate(Uuid* out) {
    if (!out) return kernel_error(kEINVAL);
    random_bytes(out, sizeof *out);
    out->time_high_and_version = uint16_t((out->time_high_and_version & 0x0FFF) | 0x4000);          // made from random numbers (RFC 4122, version 4)
    out->clock_high_and_variant = uint8_t((out->clock_high_and_variant & 0x3F) | 0x80);
    return 0;
}

int32_t sceRandomGetRandomNumber(void* to, uint64_t bytes) {
    constexpr int32_t kInvalid = static_cast<int32_t>(0x817C0016u);
    if (bytes > 64 || (!to && bytes)) return kInvalid;
    if (bytes) random_bytes(to, size_t(bytes));
    return 0;
}

}  // namespace nue::legacy::ps4::system::process
