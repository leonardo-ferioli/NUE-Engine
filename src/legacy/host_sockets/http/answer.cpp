// The parts of an answer, line by line.
#include "http/answer.hpp"

#include "http/text.hpp"

#include <charconv>
#include <system_error>

namespace nue::legacy::host_sockets {

const std::string* find_header(const HttpHeaders& headers, std::string_view name) {
    for (const auto& h : headers) if (http::same(h.first, name)) return &h.second;
    return nullptr;
}

namespace http {
namespace {
template <class T> bool number(std::string_view s, T& out, int base) {
    const auto r = std::from_chars(s.data(), s.data() + s.size(), out, base);
    return !s.empty() && r.ec == std::errc() && r.ptr == s.data() + s.size();
}
constexpr uint64_t kMost = uint64_t(1) << 62;               // bytes of a body

// The last word of the last Transfer-Encoding: "gzip, chunked"
bool is_chunked(std::string_view codings) {
    if (const size_t comma = codings.rfind(','); comma != codings.npos) codings = codings.substr(comma + 1);
    return same(trimmed(codings.substr(0, codings.find(';'))), "chunked");
}
}  // namespace

bool Answer::feed(std::span<const uint8_t> data, std::vector<uint8_t>& body) {
    while (!data.empty() && !complete()) {
        if (stage_ == Stage::Sized || stage_ == Stage::ChunkData || stage_ == Stage::UntilClose) {
            const size_t n = stage_ == Stage::UntilClose ? data.size() : size_t(std::min<uint64_t>(left_, data.size()));
            body.insert(body.end(), data.begin(), data.begin() + ptrdiff_t(n));
            data = data.subspan(n);
            if (stage_ == Stage::UntilClose) continue;
            left_ -= n;
            if (!left_) stage_ = stage_ == Stage::Sized ? Stage::Complete : Stage::ChunkEnd;
            continue;
        }
        const auto end = std::find(data.begin(), data.end(), uint8_t('\n'));
        const bool whole = end != data.end();
        const size_t n = size_t(end - data.begin());
        taken_ += n + whole;
        if (taken_ > kMaxHead) return false;
        line_.append(reinterpret_cast<const char*>(data.data()), n);
        if (!whole) return true;
        data = data.subspan(n + 1);
        if (!line_.empty() && line_.back() == '\r') line_.pop_back();
        if (!take_line()) return false;
        line_.clear();
    }
    return true;                                            // what follows the end belongs to nobody
}

bool Answer::take_line() {
    switch (stage_) {
    case Stage::StatusLine: return line_.empty() || take_status();          // some servers begin with an empty line
    case Stage::Headers: return line_.empty() ? end_of_head() : take_header();
    case Stage::ChunkSize: return take_chunk_size();
    case Stage::ChunkEnd: stage_ = Stage::ChunkSize; taken_ = 0; return line_.empty();
    case Stage::Trailers: if (line_.empty()) stage_ = Stage::Complete; return true;       // nobody asked for them
    default: return false;
    }
}

// HTTP/1.1 200 OK
bool Answer::take_status() {
    std::string_view s = line_;
    if (s.substr(0, 5) != "HTTP/") return false;
    const size_t space = s.find(' ');
    if (space == s.npos || space < 6 || !digit(s[5])) return false;
    const std::string_view code = trimmed(s.substr(space)).substr(0, 4);
    if (code.size() < 3 || (code.size() == 4 && code[3] != ' ') || !number(code.substr(0, 3), status, 10) || status < 100) return false;
    status_line = line_;
    stage_ = Stage::Headers;
    return true;
}

bool Answer::take_header() {
    if (line_[0] == ' ' || line_[0] == '\t') {              // the old way to go on with a value in the next line
        if (headers.empty()) return false;
        std::string& value = headers.back().second;
        if (!value.empty()) value += ' ';
        value += trimmed(line_);
        return true;
    }
    const size_t colon = line_.find(':');
    if (colon == line_.npos) return false;
    const std::string_view name = trimmed(std::string_view(line_).substr(0, colon));
    if (!is_token(name)) return false;
    headers.emplace_back(name, trimmed(std::string_view(line_).substr(colon + 1)));
    return true;
}

bool Answer::end_of_head() {
    if (status < 200) {                                     // 100 Continue, 103 Early Hints: the answer comes after them. 101 would be another protocol, which nobody asked for
        if (status == 101) return false;
        headers.clear();
        stage_ = Stage::StatusLine;
        return true;
    }
    uint64_t said = 0;
    bool sized = false, coded = false, chunked = false;
    for (const auto& [name, value] : headers) {
        if (same(name, "Transfer-Encoding")) {
            coded = true;
            chunked = is_chunked(value);
        } else if (same(name, "Content-Length")) {
            std::string_view rest = value;                  // "42", or the same number several times: "42, 42"
            for (size_t comma = 0; comma != rest.npos;) {
                comma = rest.find(',');
                uint64_t n = 0;
                if (!number(trimmed(rest.substr(0, comma)), n, 10) || n > kMost || (sized && n != said)) return false;
                said = n;
                sized = true;
                if (comma != rest.npos) rest.remove_prefix(comma + 1);
            }
        }
    }
    const bool none = only_head_ || status == 204 || status == 304;
    length = sized && !coded ? int64_t(said) : status == 204 ? 0 : -1;
    left_ = said;
    taken_ = 0;
    stage_ = none ? Stage::Complete : chunked ? Stage::ChunkSize : sized && !coded ? (said ? Stage::Sized : Stage::Complete) : Stage::UntilClose;
    return true;
}

// 1a;name=value
bool Answer::take_chunk_size() {
    if (!number(trimmed(std::string_view(line_).substr(0, line_.find(';'))), left_, 16) || left_ > kMost) return false;
    taken_ = 0;
    stage_ = left_ ? Stage::ChunkData : Stage::Trailers;
    return true;
}

bool Answer::ended() {
    if (stage_ == Stage::UntilClose || stage_ == Stage::Trailers) stage_ = Stage::Complete;      // after the last chunk only an empty line is missing
    return complete();
}

}  // namespace http
}  // namespace nue::legacy::host_sockets
