// What the usual result codes mean, in English. Windows takes these texts from its own tables, in the user's language.
#include "winrt/platform.hpp"

namespace nue::legacy::xone::platform {
std::string_view error_text(HResult code) {
    static constexpr struct { uint32_t code; const char* text; } kTexts[] = {
        {0x80004001, "Not implemented"}, {0x80004002, "The object does not have this interface"}, {0x80004003, "Invalid pointer"}, {0x80004004, "Operation canceled"}, {0x80004005, "Unspecified error"},
        {0x8000FFFF, "Unexpected failure"}, {0x8000000B, "An index was outside the valid range"}, {0x8000000C, "The collection changed while it was in use"}, {0x8000000E, "A method was called at a time it was not expected"},
        {0x80000013, "The object has been closed"}, {0x80010108, "The object is disconnected from its clients"}, {0x8001010E, "The interface was called from a thread it does not belong to"}, {0x80040154, "Class not registered"},
        {0x80040111, "The library does not have this class"}, {0x80070002, "The file was not found"}, {0x80070003, "The path was not found"}, {0x80070005, "Access is denied"}, {0x80070006, "The handle is not valid"},
        {0x8007000E, "Not enough memory"}, {0x80070020, "The file is in use by another process"}, {0x80070032, "The request is not supported"}, {0x80070050, "The file exists"}, {0x80070057, "An argument is not valid"},
        {0x80070070, "There is not enough space on the disk"}, {0x8007007A, "The buffer is too small"}, {0x800700B7, "The file already exists"}, {0x800703E3, "The operation was canceled"}, {0x80070490, "The element was not found"},
        {0x800704C7, "The user canceled the operation"}, {0x800704CF, "The network location cannot be reached"}, {0x800705B4, "The operation timed out"}, {0x80072EE2, "The network operation timed out"},
        {0x80072EE7, "The server's name could not be resolved"}, {0x80072EFD, "There is no connection with the server"}, {0x80190190, "Bad request (400)"}, {0x80190191, "Unauthorized (401)"}, {0x80190193, "Forbidden (403)"},
        {0x80190194, "Not found (404)"}, {0x801901F7, "Service unavailable (503)"},
    };
    for (const auto& t : kTexts) if (int32_t(t.code) == code) return t.text;
    return {};
}
}  // namespace nue::legacy::xone::platform
