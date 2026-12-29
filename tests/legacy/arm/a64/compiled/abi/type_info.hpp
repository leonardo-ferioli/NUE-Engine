// The types of C++ while the program runs, as the Itanium C++ ABI lays them out: the compiler writes one object of these classes for each type that is thrown, caught or asked
// about. Written for the tests of the recompiler after that document (https://itanium-cxx-abi.github.io/cxx-abi/abi.html); no code of a library that has them.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace __cxxabiv1 { class __class_type_info; }

namespace std {
class type_info {
public:
    virtual ~type_info();
    bool same(const type_info& other) const;
    // May a handler for this type take an object of the type `thrown`? `object` is moved to the part that the handler sees; for pointers it becomes the pointer itself.
    virtual bool catches(const type_info& thrown, void*& object) const;
    virtual const type_info* pointed_at() const { return nullptr; }
    virtual uint32_t pointer_flags() const { return 0; }
    virtual const __cxxabiv1::__class_type_info* as_class() const { return nullptr; }
    const char* name;
};
}  // namespace std

namespace __cxxabiv1 {

// Told of every part of an object that is of a class: where it is, and whether everybody may know (every step on the way there is a public base).
struct Visitor { virtual void part(const __class_type_info& type, const void* at, bool open) = 0; };

class __class_type_info : public std::type_info {                                       // a class without bases
public:
    ~__class_type_info() override;
    bool catches(const std::type_info& thrown, void*& object) const override;
    const __class_type_info* as_class() const override { return this; }
    virtual void visit(const void* object, bool open, Visitor& visitor) const;
};
class __si_class_type_info : public __class_type_info {                                 // one base, public, at the same address
public:
    ~__si_class_type_info() override;
    void visit(const void* object, bool open, Visitor& visitor) const override;
    const __class_type_info* base;
};
class __vmi_class_type_info : public __class_type_info {                                // any others
public:
    ~__vmi_class_type_info() override;
    void visit(const void* object, bool open, Visitor& visitor) const override;
    struct Base { const __class_type_info* type; int64_t offset_flags; };               // bit 0: virtual, bit 1: public, bits 8 and up: how far, or where the table says how far
    uint32_t flags, count;
    Base bases[1];
};
class __fundamental_type_info : public std::type_info {                                 // int and the like. The compiler puts all of these objects where this destructor is
public:
    ~__fundamental_type_info() override;
};
class __pointer_type_info : public std::type_info {
public:
    ~__pointer_type_info() override;
    bool catches(const std::type_info& thrown, void*& object) const override;
    const std::type_info* pointed_at() const override { return pointee; }
    uint32_t pointer_flags() const override { return flags; }
    uint32_t flags;                                                                     // 1: const, 2: volatile, 4: restrict
    const std::type_info* pointee;
};

// The part of `whole`, an object of the class `type`, that is a `wanted`: null when there is none, or two, or when it is not public.
const void* only_part(const __class_type_info& type, const void* whole, const __class_type_info& wanted);

}  // namespace __cxxabiv1
