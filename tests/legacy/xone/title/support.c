// What Visual C++ links into every program. Apart from cxx.cpp, because clang gives both names a meaning of its own there.
void __std_terminate(void) { __builtin_trap(); }                                    // an exception leaves a destructor
static void* type_info_destroy(void* p, unsigned flags) { (void)flags; return p; }
void* const type_info_table[] __asm__("??_7type_info@@6B@") = {(void*)type_info_destroy};
