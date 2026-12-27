#include "ex/ex.hpp"
#include "ex/settings.hpp"

#include <array>
#include <cstring>

namespace nue::legacy::xbox::system::ex {
namespace {

NtStatus ExQueryNonVolatileSetting(X86Context& ctx, uint32_t index, Guest<uint32_t> type, uint32_t value, uint32_t room, Guest<uint32_t> result) {
    Kernel& k = Kernel::of(ctx);
    const Setting* s = find_setting(index);
    if (!s) { k.log_once("xbox: ExQueryNonVolatileSetting: there is no setting " + Kernel::hex(index, 4)); return kStatusObjectNameNotFound; }
    if (result) *k.ptr(result) = s->bytes;
    if (room < s->bytes) return kStatusBufferTooSmall;
    if (type) *k.ptr(type) = s->type;
    uint8_t* const out = k.ptr<uint8_t>(value);
    std::memset(out, 0, room);
    std::memcpy(out, &Settings::of(k).bytes()[s->offset], s->bytes);
    return kStatusSuccess;
}

// A console that is sold keeps what the factory wrote. The type is not looked at. What is shorter than its place is filled up with zeros.
NtStatus ExSaveNonVolatileSetting(X86Context& ctx, uint32_t index, uint32_t, uint32_t value, uint32_t length) {
    Kernel& k = Kernel::of(ctx);
    const Setting* s = find_setting(index);
    if (!s || index == kEncryptedBlock || (index > kUserBlock && index <= kLastFactory)) {
        k.log_once("xbox: ExSaveNonVolatileSetting: setting " + Kernel::hex(index, 4) + " cannot be saved");
        return kStatusObjectNameNotFound;
    }
    if (length > s->bytes) return kStatusInvalidParameter;
    std::array<uint8_t, 256> bytes{};
    std::memcpy(bytes.data(), k.ptr<uint8_t>(value), length);
    Settings::of(k).write(k, s->offset, std::span<const uint8_t>(bytes).first(s->bytes));
    return kStatusSuccess;
}

// What a title writes without the signature is not given back: zeros.
NtStatus ExReadWriteRefurbInfo(X86Context& ctx, uint32_t info, uint32_t length, uint8_t write) {
    Kernel& k = Kernel::of(ctx);
    if (length != sizeof(RefurbInfo)) return kStatusInvalidParameter;
    Settings& s = Settings::of(k);
    RefurbInfo& kept = s.refurb_info(k);
    uint8_t* const at = k.ptr<uint8_t>(info);
    if (write) {
        std::memcpy(&kept, at, length);
        s.keep(k);
    } else {
        const RefurbInfo out = kept.Signature == kRefurbSignature ? kept : RefurbInfo{};
        std::memcpy(at, &out, length);
    }
    return kStatusSuccess;
}
}  // namespace

void add_settings(Exports& e) {
    NUE_XBOX_EXPORT(e, ExQueryNonVolatileSetting);
    NUE_XBOX_EXPORT(e, ExSaveNonVolatileSetting);
    NUE_XBOX_EXPORT(e, ExReadWriteRefurbInfo);
}

}  // namespace nue::legacy::xbox::system::ex
