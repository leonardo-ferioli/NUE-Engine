// Where the components of a vertex format are in its words, once the byte order is put right.
#pragma once
#include <array>
#include <cstdint>

namespace nue::legacy::wiiu::latte {

struct VertexFormat {
    struct Field { uint8_t word = 0, at = 0, width = 0; };
    uint8_t bytes = 0;
    uint8_t element = 0;                 // bits of what a byte swap belongs to: 8, 16 or 32
    uint8_t components = 0;
    bool is_float = false;               // of 32, 16, 11 or 10 bits
    std::array<Field, 4> fields{};
};
const VertexFormat* vertex_format(uint32_t data_format);      // by SQ_DATA_FORMAT; null: not one that vertices have

// GX2's attribute formats: 20 types and four flags.
enum AttributeFlags : uint32_t { kAttributeInteger = 0x100, kAttributeSigned = 0x200, kAttributeScaled = 0x800 };
struct AttributeType { uint8_t data_format = 0, bytes = 0, endian = 0; };      // endian: what GX2 takes for "default"
const AttributeType* attribute_type(uint32_t format);         // null: there is no such format

}  // namespace nue::legacy::wiiu::latte
