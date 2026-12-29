#pragma once
#include <stddef.h>
#define alloca __builtin_alloca
#ifdef __cplusplus
extern "C" {
#endif
void abort(void) __attribute__((noreturn, visibility("default")));
void* malloc(size_t size) __attribute__((visibility("default")));
void free(void* p) __attribute__((visibility("default")));
#ifdef __cplusplus
}
#endif
