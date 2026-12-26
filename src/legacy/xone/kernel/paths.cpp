#include "kernel/paths.hpp"

namespace nue::legacy::xone::kernel {

static Path make(char letter, const std::vector<std::string>& parts, bool trailing) {
    Path p;
    const Drive* drive = nullptr;
    for (const Drive& d : configuration().drives) if (d.letter == letter) drive = &d;
    p.full = std::string(1, letter) + ":\\";
    if (!drive) { p.error = ERROR_PATH_NOT_FOUND_; return p; }
    p.host = drive->root;
    p.writable = drive->writable;
    p.root = parts.empty();
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) { p.host += '/'; p.full += '\\'; }
        p.host += parts[i];
        p.full += parts[i];
    }
    (void)trailing;
    return p;
}

Path resolve_path(const std::string& guest) {
    std::string s = guest;
    if (s.empty()) { Path p; p.error = ERROR_PATH_NOT_FOUND_; return p; }
    for (char& ch : s) if (ch == '/') ch = '\\';
    if (s.rfind("\\\\?\\", 0) == 0 || s.rfind("\\\\.\\", 0) == 0) s.erase(0, 4);
    char letter = configuration().current_drive;
    if (s.size() >= 2 && s[1] == ':') { letter = s[0]; s.erase(0, 2); }
    if (letter >= 'a' && letter <= 'z') letter = char(letter - 32);
    std::vector<std::string> parts;
    for (size_t at = 0; at <= s.size();) {
        size_t end = s.find('\\', at);
        if (end == std::string::npos) end = s.size();
        std::string part = s.substr(at, end - at);
        at = end + 1;
        if (part.empty() || part == ".") continue;
        if (part == "..") { if (!parts.empty()) parts.pop_back(); continue; }
        while (!part.empty() && (part.back() == ' ' || part.back() == '.')) part.pop_back();         // Windows drops them
        for (unsigned char ch : part) if (ch < 32 || ch == '<' || ch == '>' || ch == '"' || ch == '|' || ch == '?' || ch == '*' || ch == ':') { Path p; p.error = ERROR_INVALID_NAME_; return p; }
        if (!part.empty()) parts.push_back(std::move(part));
    }
    return make(letter, parts, false);
}

Path Path::parent() const {
    Path p = *this;
    const size_t cut = full.rfind('\\');
    if (root || cut == std::string::npos) return p;
    return resolve_path(full.substr(0, cut + 1));
}

uint32_t error_from(nue_result r, uint32_t otherwise) {
    switch (r) {
    case NUE_ERR_NOT_FOUND: return ERROR_FILE_NOT_FOUND_;
    case NUE_ERR_ALREADY_EXISTS: return ERROR_ALREADY_EXISTS_;
    case NUE_ERR_ACCESS_DENIED: return ERROR_ACCESS_DENIED_;
    case NUE_ERR_OUT_OF_MEMORY: return ERROR_NOT_ENOUGH_MEMORY_;
    case NUE_ERR_END_OF_DATA: return ERROR_HANDLE_EOF_;
    case NUE_ERR_BUSY: return ERROR_SHARING_VIOLATION_;
    case NUE_ERR_INVALID_ARGUMENT: return ERROR_INVALID_PARAMETER_;
    default: return otherwise;
    }
}

}  // namespace nue::legacy::xone::kernel
