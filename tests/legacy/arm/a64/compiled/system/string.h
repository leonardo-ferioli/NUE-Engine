#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
void* memcpy(void* to, const void* from, size_t size) __attribute__((visibility("default")));
void* memmove(void* to, const void* from, size_t size) __attribute__((visibility("default")));
void* memset(void* to, int value, size_t size) __attribute__((visibility("default")));
int strcmp(const char* a, const char* b) __attribute__((visibility("default")));
size_t strlen(const char* s) __attribute__((visibility("default")));
#ifdef __cplusplus
}
#endif
