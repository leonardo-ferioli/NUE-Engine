// The analysis of nue_mips_recomp: functions, labels and jump tables of programs that the tests assemble. The truth is the assembler's: where a function was begun, where a label was bound.
#include "analyse_functions.hpp"
#include "analyse_random.hpp"
#include "analyse_report.hpp"
#include "analyse_state.hpp"
#include "analyse_tables.hpp"

using namespace nue::legacy::mips::test;

TEST_MAIN_BEGIN
RUN(stripped_like_named);
RUN(labels);
RUN(fall_through);
RUN(shared_tail);
RUN(jumps_ahead);
RUN(after_a_call_that_does_not_return);
RUN(linking_branches);
RUN(jumps_through_registers);
RUN(landings);
RUN(overlays);
RUN(pointer_with_a_relocation);
RUN(names_without_a_type);
RUN(address_before_a_store_conditional);
RUN(problems);
RUN(not_code);
RUN(imports);
RUN(functions_of_the_configuration);
RUN(switches_of_every_processor);
RUN(switches_of_later_processors);
RUN(neighbouring_tables);
RUN(table_with_relocations);
RUN(array_of_functions);
RUN(table_of_the_configuration);
RUN(written_and_read_back);
RUN(names_and_comments);
RUN(overlays_read_back);
RUN(random_programs);
TEST_MAIN_END
