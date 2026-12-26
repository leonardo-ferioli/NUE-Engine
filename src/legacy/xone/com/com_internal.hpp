#pragma once
#include "nue_legacy/xone/combase.hpp"
#include "nue_legacy/xone/library.hpp"
namespace nue::legacy::xone::com {
void add_strings(); void add_objects(); void add_small(); void add_exports();
void* task_memory(uint64_t bytes);                             // CoTaskMemAlloc
void* object_context();                                        // the only one, with one more reference
void random_bytes(void* out, size_t bytes);                    // of the system's generator
}  // namespace nue::legacy::xone::com
