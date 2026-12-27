// The part of an operating system and of a C run time that __try needs, for the guest: seh.c.
#pragma once

typedef struct { unsigned code, flags; void* next; void* address; unsigned count, information[15]; } Record;

void raise_exception(unsigned code);    // comes back when a filter says that the program goes on
int divide(int a, int b);               // in another file, so that the compiler does not know what it can do
void touch(void);
