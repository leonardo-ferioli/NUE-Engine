// /dev (devices.hpp).
#include "files/devices.hpp"
#include "files/descriptors.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <mutex>
#include <random>
#include <string_view>

namespace nue::legacy::ps4::system::files {
namespace {

enum class Is : uint8_t { Null, Zero, Random, RandomByRequest, Console, Descriptor };
struct Known { const char* name; Is is; int32_t number = -1; };
const Known kDevices[] = {
    {"console", Is::Console}, {"deci_stderr", Is::Console}, {"deci_stdin", Is::Console}, {"deci_stdout", Is::Console}, {"deci_tty6", Is::Console},
    {"deci_tty7", Is::Console},
    {"fd/0", Is::Descriptor, 0}, {"fd/1", Is::Descriptor, 1}, {"fd/2", Is::Descriptor, 2}, {"null", Is::Null}, {"random", Is::Random},
    {"rng", Is::RandomByRequest},
    {"srandom", Is::Random}, {"stderr", Is::Descriptor, 2}, {"stdin", Is::Descriptor, 0}, {"stdout", Is::Descriptor, 1}, {"urandom", Is::Random},
    {"zero", Is::Zero},
};
const Known* known(const std::string& guest) {
    if (guest.compare(0, 5, "/dev/")) return nullptr;
    const std::string_view name = std::string_view(guest).substr(5);
    const auto it = std::find_if(std::begin(kDevices), std::end(kDevices), [&](const Known& d) { return name == d.name; });
    return it == std::end(kDevices) ? nullptr : it;
}

class Device : public File {
public:
    using File::File;
    int64_t seek(int64_t, int32_t) override { return 0; }
    int64_t stat(Stat& out) override {
        Info info;
        info.kind = Kind::Device;
        fill(out, place_of(guest()), info);
        return 0;
    }
    int64_t sync() override { return 0; }
    int64_t request(uint32_t request, void*) override { return request == kSetNonBlock || request == kSetAsynchronous ? 0 : -kENOTTY; }
};

class Null final : public Device {
public:
    using Device::Device;
    int64_t read(const Iovec*, int32_t, int64_t) override { return 0; }
    int64_t write(const Iovec* pieces, int32_t count, int64_t) override { return bytes_of(pieces, count); }
};

class Zero final : public Device {
public:
    using Device::Device;
    int64_t read(const Iovec* pieces, int32_t count, int64_t) override {
        for (int32_t i = 0; i < count; ++i) if (pieces[i].bytes) std::memset(pieces[i].base, 0, size_t(pieces[i].bytes));
        return bytes_of(pieces, count);
    }
    int64_t write(const Iovec* pieces, int32_t count, int64_t) override { return bytes_of(pieces, count); }
};

class Random final : public Device {
public:
    Random(int32_t flags, std::string guest, bool by_request) : Device(flags, std::move(guest)), by_request_(by_request) {}
    int64_t read(const Iovec* pieces, int32_t count, int64_t) override {
        if (by_request_) return 0;
        for (int32_t i = 0; i < count; ++i) random_bytes(pieces[i].base, pieces[i].bytes);
        return bytes_of(pieces, count);
    }
    int64_t write(const Iovec* pieces, int32_t count, int64_t) override { return bytes_of(pieces, count); }      // a title may add to the disorder
    int64_t request(uint32_t request, void* argument) override {
        if (!by_request_ || (request != kRandomBytes && request != kRandomBytesToo)) return Device::request(request, argument);
        struct Answer { int32_t result; uint8_t bytes[64]; } answer;
        static_assert(sizeof(Answer) == 0x44);                           // as the number of the request says
        answer.result = 0;
        random_bytes(answer.bytes, sizeof answer.bytes);
        std::memcpy(argument, &answer, sizeof answer);
        return 0;
    }
private:
    const bool by_request_;
};

// What a title writes comes in pieces; the log has lines.
class Console final : public Device {
public:
    using Device::Device;
    ~Console() override { if (!line_.empty()) say(); }
    int64_t read(const Iovec*, int32_t, int64_t) override { return 0; }
    int64_t write(const Iovec* pieces, int32_t count, int64_t) override {
        std::lock_guard lock(mutex_);
        for (int32_t i = 0; i < count; ++i) {
            std::string_view text(static_cast<const char*>(pieces[i].base), size_t(pieces[i].bytes));
            while (!text.empty()) {
                const size_t end = std::min(text.find('\n'), text.size());
                line_.append(text.substr(0, end));
                if (end == text.size() && line_.size() < kLongest) break;
                say();
                text.remove_prefix(std::min(end + 1, text.size()));
            }
        }
        return bytes_of(pieces, count);
    }
    bool terminal() const override { return true; }
private:
    static constexpr size_t kLongest = 4096;                             // a title that never ends a line is heard all the same
    void say() {
        while (!line_.empty() && line_.back() == '\r') line_.pop_back();
        NUE_LOGI("title", "%s", line_.c_str());
        line_.clear();
    }
    std::mutex mutex_;
    std::string line_;
};

}  // namespace

bool is_device(const std::string& guest) { return known(guest) != nullptr; }
void for_each_device(const std::function<void(const char*)>& name) {
    for (const Known& d : kDevices) if (!std::strchr(d.name, '/')) name(d.name);
}

Opened open_device(const std::string& guest, int32_t flags) {
    const Known* const d = known(guest);
    if (!d) return {nullptr, kENOENT};
    switch (d->is) {
    case Is::Null: return {std::make_shared<Null>(flags, guest)};
    case Is::Zero: return {std::make_shared<Zero>(flags, guest)};
    case Is::Random: return {std::make_shared<Random>(flags, guest, false)};
    case Is::RandomByRequest: return {std::make_shared<Random>(flags, guest, true)};
    case Is::Descriptor: return {descriptors().get(d->number)};          // they are never empty
    case Is::Console: break;
    }
    return {std::make_shared<Console>(flags, guest)};
}

FileRef open_console() { return std::make_shared<Console>(kReadWrite, "/dev/console"); }

void random_bytes(void* to, uint64_t bytes) {
    std::random_device device;                                           // the system's own generator on every host
    auto* at = static_cast<uint8_t*>(to);
    while (bytes) {
        const uint32_t v = uint32_t(device());
        const size_t n = size_t(std::min<uint64_t>(bytes, sizeof v));
        std::memcpy(at, &v, n);
        at += n;
        bytes -= n;
    }
}

}  // namespace nue::legacy::ps4::system::files
