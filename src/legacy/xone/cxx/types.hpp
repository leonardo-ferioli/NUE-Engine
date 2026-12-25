// C++ types of the layer's own, as Visual C++ describes them to a program: what typeid and dynamic_cast read before an object's table of functions, and what a
// throw says about the thrown object. A program matches types by their decorated name (".?AVlength_error@std@@"), wherever the description is.
#pragma once
#include "nue_legacy/xone/bridge.hpp"

#include <initializer_list>

namespace nue::legacy::xone::cxx {

struct TypeInfo { const uint64_t* vtable; std::atomic<char*> name; char raw[1]; };
struct Locator { uint32_t signature, offset, constructor_offset, type, hierarchy, self; };
struct Hierarchy { uint32_t signature, attributes, count, bases; };
struct Base { uint32_t type, contained; int32_t member, table, inside; uint32_t attributes; };
struct ThrowInfo { uint32_t attributes, destructor, forward, types; };
struct Catchable { uint32_t properties, type; int32_t member, table, inside; uint32_t size, copy; };
enum : uint32_t { kSimple = 1, kHandle = 8 };                   // Catchable::properties: copied as bytes; a Windows Runtime handle, which counts references
enum : uint32_t { kWindowsRuntime = 16 };                       // ThrowInfo::attributes: the thrown object is a handle, and its real type is written before it

uint32_t relative(const void* p);                               // 32-bit address in bridge::types_image()
uint32_t relative(uint64_t p);
const TypeInfo* type(const char* raw);                          // always the same one for a name

// The word that goes before a table of functions, for a class whose bases follow one another from the last one derived. `offset`: of the table in the object.
struct BaseAt { const char* raw; int32_t offset; };
const Locator* locator(std::initializer_list<BaseAt> self_and_bases, uint32_t offset = 0);
// The table itself, with its locator before it.
const uint64_t* functions(const Locator* locator, std::initializer_list<uint64_t> list);

struct CatchAs { const char* raw; uint32_t properties; int32_t offset; uint32_t size; uint64_t copy; };       // copy: address of the copy constructor, or 0
const ThrowInfo* throw_info(uint32_t attributes, uint64_t destructor, const CatchAs* list, uint32_t count);

// Throws from a host function that received `c`. The object may be a local variable: the catch blocks run before this leaves.
[[noreturn]] void raise(X64Context& c, const void* object, const ThrowInfo* info);

}  // namespace nue::legacy::xone::cxx
