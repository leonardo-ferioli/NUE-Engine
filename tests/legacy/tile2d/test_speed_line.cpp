// All of it for each line (speed.hpp), and that nobody asks for memory on the way.
#include "speed.hpp"

#include <cstdlib>
#include <new>

namespace {
unsigned g_asked = 0;                                                               // how often somebody did
}
void* operator new(std::size_t size) {
    ++g_asked;
    if (void* p = std::malloc(size ? size : 1)) return p;
    std::abort();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

namespace {

TEST_CASE(a_full_line) {
    speed::Scene scene;
    CHECK(g_asked != 0);                                                            // the count works
    uint32_t sum = 0;
    const unsigned before = g_asked;
    const double time = speed::measure("a full line", [&](uint32_t y) {
        scene.draw_layers(y);
        scene.draw_sprites(y);
        scene.put_together(y);
        sum += scene.picture[y];
    });
    CHECK_EQ(g_asked, before);
    CHECK(sum != 0);
    CHECK_FASTER(time, 40);
}

}  // namespace

TEST_MAIN_BEGIN
RUN(a_full_line);
TEST_MAIN_END
