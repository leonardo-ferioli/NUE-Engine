// What a title saves is written to `settings.txt` in the hard disk's folder, one line for each setting that is not what the host program says:
//
//   0007 01000000 03000000          the number of the setting, the bytes the host program had for it, the bytes the title saved
//
// It counts in the next run as long as the host program still says the same. So a language chosen in the host program afterwards is not undone by an old file.
#include "ex/settings.hpp"

#include "nue/core.h"
#include "nue/storage.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::xbox::system::ex {
namespace {
constexpr std::string_view kTitle = "NUE: saved settings of an Xbox title";
constexpr std::string_view kRefurbished = "refurbished";

std::string path_of(const Kernel& k) { return k.config.hard_disk + "settings.txt"; }

std::string text_of(std::span<const uint8_t> bytes) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string s;
    for (const uint8_t b : bytes) { s += kDigits[b >> 4]; s += kDigits[b & 15]; }
    return s;
}
int digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
bool bytes_of(std::string_view text, std::span<uint8_t> out) {
    if (text.size() != 2 * out.size()) return false;
    for (size_t n = 0; n < out.size(); ++n) {
        const int high = digit(text[2 * n]), low = digit(text[2 * n + 1]);
        if (high < 0 || low < 0) return false;
        out[n] = uint8_t(high << 4 | low);
    }
    return true;
}
std::string_view cut(std::string_view& from, std::string_view ends) {      // up to one of `ends`, which goes as well
    const size_t end = std::min(from.find_first_of(ends), from.size());
    const std::string_view part = from.substr(0, end);
    from.remove_prefix(std::min(end + 1, from.size()));
    return part;
}
bool number_of(std::string_view text, uint32_t& out) {
    out = 0;
    for (const char c : text) {
        if (digit(c) < 0) return false;
        out = out << 4 | uint32_t(digit(c));
    }
    return !text.empty() && text.size() <= 8;
}
}  // namespace

void Settings::load(Kernel& k) {
    void* data = nullptr;
    size_t size = 0;
    if (NUE_FAILED(nue_file_load(path_of(k).c_str(), &data, &size))) return;                // the first run
    const std::string all(static_cast<const char*>(data), size);
    nue_free(data);
    std::string_view rest = all;
    if (cut(rest, "\r\n") != kTitle) { k.bridge.log("xbox: " + path_of(k) + " is not a file of saved settings, and is left alone until the title saves one"); return; }
    while (!rest.empty()) {
        std::string_view line = cut(rest, "\r\n");
        const std::string_view name = cut(line, " "), before = cut(line, " "), after = cut(line, " ");
        if (name.empty()) continue;
        if (name == kRefurbished) { bytes_of(before, std::span(reinterpret_cast<uint8_t*>(&refurb_), sizeof(refurb_))); continue; }
        uint32_t index;
        const Setting* s = number_of(name, index) ? find_setting(index) : nullptr;
        std::array<uint8_t, 16> was{}, is{};
        if (!s || s->bytes > was.size() || !bytes_of(before, std::span(was).first(s->bytes)) || !bytes_of(after, std::span(is).first(s->bytes))) {
            k.bridge.log("xbox: " + path_of(k) + ": no setting: " + std::string(name));
            continue;
        }
        if (std::memcmp(&configured_[s->offset], was.data(), s->bytes) == 0) std::memcpy(&bytes_[s->offset], is.data(), s->bytes);
    }
}

void Settings::keep(Kernel& k) const {
    std::string text(kTitle);
    text += '\n';
    for (const Setting& s : single_settings()) {
        const std::span<const uint8_t> was(&configured_[s.offset], s.bytes), is(&bytes_[s.offset], s.bytes);
        if (!std::equal(was.begin(), was.end(), is.begin())) text += Kernel::hex(s.index, 4) + " " + text_of(was) + " " + text_of(is) + "\n";
    }
    if (refurb_.PowerCycles) text += std::string(kRefurbished) + " " + text_of(std::span(reinterpret_cast<const uint8_t*>(&refurb_), sizeof(refurb_))) + "\n";
    if (NUE_FAILED(nue_file_save(path_of(k).c_str(), text.data(), text.size())))
        k.log_once("xbox: what the title saves in the settings memory is gone after this run: " + path_of(k) + " cannot be written");
}

}  // namespace nue::legacy::xbox::system::ex
