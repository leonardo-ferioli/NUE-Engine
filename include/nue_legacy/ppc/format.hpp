// The guest's printf for host code that stands in for OSReport, _sys_printf, sprintf and the like: the format and the strings lie in guest memory, the arguments come
// from the registers of the call or from a va_list of the guest.
//
//   uint32_t OSReport(PPCContext750& ctx, const char* format, VarArgs750 arguments) { print(format_guest(base, format, arguments)); ... }
#pragma once
#include "nue_legacy/ppc/abi_750.hpp"
#include "nue_legacy/ppc/abi_cell.hpp"

#include <string>

namespace nue::legacy::ppc {

class FormatReader {                            // one argument after the other
public:
    explicit FormatReader(bool long_is_64) : long_is_64(long_is_64) {}
    virtual ~FormatReader() = default;
    virtual uint32_t word() = 0;                // int, a pointer, and what is promoted to int
    virtual uint64_t doubleword() = 0;          // long long; long where it has 64 bits
    virtual double real() = 0;
    const bool long_is_64;
};
// Every conversion of C (d i u o x X c s p f F e E g G a A n %), its flags, width, precision and lengths. A string stops at its precision or its zero, a null one
// prints as (null); %n writes to the guest. What is no conversion is copied as it is.
std::string format_guest(uint8_t* base, const char* format, FormatReader& reader);

namespace detail {
template <class Args> class ReadArguments final : public FormatReader {       // VarArgs750, VarArgsCell
public:
    ReadArguments(Args& args, bool long_is_64) : FormatReader(long_is_64), args_(args) {}
    uint32_t word() override { return args_.template get<uint32_t>(); }
    uint64_t doubleword() override { return args_.template get<uint64_t>(); }
    double real() override { return args_.template get<double>(); }
private:
    Args& args_;
};
template <class List> class ReadList final : public FormatReader {            // VaList750, VaListCell
public:
    ReadList(List& list, bool long_is_64) : FormatReader(long_is_64), list_(list) {}
    uint32_t word() override { return list_.word(); }
    uint64_t doubleword() override { return list_.doubleword(); }
    double real() override { return list_.real(); }
private:
    List& list_;
};
}  // namespace detail

inline std::string format_guest(uint8_t* base, const char* format, VarArgs750 arguments) { detail::ReadArguments r(arguments, false); return format_guest(base, format, r); }
inline std::string format_guest(uint8_t* base, const char* format, VaList750 list) { detail::ReadList r(list, false); return format_guest(base, format, r); }
inline std::string format_guest(uint8_t* base, const char* format, VarArgsCell arguments) { detail::ReadArguments r(arguments, true); return format_guest(base, format, r); }
inline std::string format_guest(uint8_t* base, const char* format, VaListCell list) { detail::ReadList r(list, true); return format_guest(base, format, r); }

}  // namespace nue::legacy::ppc
