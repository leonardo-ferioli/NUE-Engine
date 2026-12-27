// Functions whose callers must not know that nothing in them raises.
#include "seh.h"

int divide(int a, int b) { return a / b; }
static volatile int touched;
void touch(void) { ++touched; }
