// The machine without recompiled code: the hooks are called as generated code calls them, and handlers are host functions. The cases lie in machine/ and interrupts/.
#include "interrupts/delivery_cases.hpp"
#include "interrupts/thread_cases.hpp"
#include "machine/function_cases.hpp"
#include "machine/special_cases.hpp"
#include "machine/time_cases.hpp"

using namespace nue::legacy::dol::test;

TEST_MAIN_BEGIN
RUN(memory);
RUN(special_registers);
RUN(locked_cache);
RUN(functions_and_replacements);
RUN(jumps_with_rfi);
RUN(stepped_time);
RUN(time_base_and_decrementer);
RUN(start_and_stop);
RUN(real_time);
RUN(taken_when_allowed);
RUN(numbers_and_their_order);
RUN(masks_and_missing_handlers);
RUN(registers_come_back);
RUN(not_inside_one_another);
RUN(decrementer);
RUN(calls_of_the_scheduler);
RUN(back_through_the_context);
RUN(another_thread_in_between);
RUN(stop_inside_a_handler);
TEST_MAIN_END
