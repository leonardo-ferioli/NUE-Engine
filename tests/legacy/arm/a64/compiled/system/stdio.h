#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct Test_file FILE;
#define stderr ((FILE*)0)
int fprintf(FILE* to, const char* format, ...) __attribute__((visibility("default")));
int fflush(FILE* file) __attribute__((visibility("default")));
#ifdef __cplusplus
}
#endif
