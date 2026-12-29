// CHECK_STR for strings that a call has just made: it keeps them until it has compared them.
#pragma once
#include "nue_test.h"

#include <string>

#define CHECK_TEXT(a, b) \
    do { ++nue_test::checks(); const std::string ta_ = (a), tb_ = (b); if (ta_ != tb_) { ++nue_test::failures(); \
         std::printf("  FAIL %s:%d: \"%s\" vs \"%s\"\n", __FILE__, __LINE__, ta_.c_str(), tb_.c_str()); } } while (0)
