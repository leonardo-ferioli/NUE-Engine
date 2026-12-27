// The title's table of handles.
#include "kernel/objects.hpp"
#include "nue_test.h"

using namespace nue::legacy::nx;

TEST_CASE(open_find_close) {
    kernel::Handles handles;
    const auto event = std::make_shared<kernel::EventObject>();
    const Handle a = handles.open(event), b = handles.open(event);
    CHECK(a != 0 && b != 0 && a != b);
    CHECK(handles.find(a) == event && handles.find_as<kernel::EventObject>(b) == event);
    CHECK(handles.find_as<kernel::SharedMemoryObject>(a) == nullptr);
    CHECK(handles.close(a));
    CHECK(!handles.close(a) && handles.find(a) == nullptr && handles.find(b) == event);
    CHECK(handles.open(event) != a);            // a handle that was closed does not come back at once
}

TEST_CASE(full) {
    kernel::Handles handles;
    const auto event = std::make_shared<kernel::EventObject>();
    Handle last = 0;
    for (int i = 0; i < 1024; ++i) {
        last = handles.open(event);
        CHECK(last != 0 && last < 0x40000000);
    }
    CHECK_EQ(handles.open(event), 0u);
    CHECK(handles.close(last));
    CHECK(handles.open(event) != 0);
}

TEST_MAIN_BEGIN
RUN(open_find_close);
RUN(full);
TEST_MAIN_END
