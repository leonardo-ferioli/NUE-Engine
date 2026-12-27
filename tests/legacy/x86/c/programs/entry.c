// Where the test enters: one function, by the address in the header of the file. Program -1: where the function is that raises an exception, for faults of the processor.
#include "programs.h"
#include "seh.h"

int entry(int which, char* out, int size) {
    if (which == -1) return (int)(u32)raise_exception;
    return run_program(which, out, size);
}
