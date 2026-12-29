// A renderer that draws nothing and writes down what the front end asks of it, with the state and the batch as they were at that moment.
#pragma once
#include "kelvin/state.hpp"

#include <functional>
#include <memory>

namespace xbox_test {

enum class Asked { Clear, Draw, Blit, ResetCount, Report, Finish, Present };

struct Call {
    Asked what;
    uint32_t value = 0;                                             // of a clear or a report
    std::shared_ptr<nue::legacy::xbox::gfx::KelvinState> state;     // of a clear or a draw
    nue::legacy::xbox::gfx::Batch batch;
    nue::legacy::xbox::gfx::Blit blit{};
    nue::legacy::xbox::gfx::Picture picture;
};

// Called on the FIFO's thread; the test looks at `calls` after Nv2a::finish().
class RecordingRenderer final : public nue::legacy::xbox::gfx::Renderer {
public:
    std::vector<Call> calls;
    std::function<void(const Call&)> hook;                          // while the method that asked still runs

    void clear(const nue::legacy::xbox::gfx::KelvinState& state, uint32_t what) override {
        Call c{Asked::Clear, what, std::make_shared<nue::legacy::xbox::gfx::KelvinState>(state), {}, {}, {}};
        note(std::move(c));
    }
    void draw(const nue::legacy::xbox::gfx::KelvinState& state, const nue::legacy::xbox::gfx::Batch& batch) override {
        Call c{Asked::Draw, 0, std::make_shared<nue::legacy::xbox::gfx::KelvinState>(state), batch, {}, {}};
        note(std::move(c));
    }
    void blit(const nue::legacy::xbox::gfx::Blit& blit) override { note({Asked::Blit, 0, nullptr, {}, blit, {}}); }
    void reset_pixel_count() override { note({Asked::ResetCount, 0, nullptr, {}, {}, {}}); }
    void report(uint32_t physical) override { note({Asked::Report, physical, nullptr, {}, {}, {}}); }
    void finish() override { note({Asked::Finish, 0, nullptr, {}, {}, {}}); }
    void present(const nue::legacy::xbox::gfx::Picture& picture) override { note({Asked::Present, 0, nullptr, {}, {}, picture}); }

    unsigned count(Asked what) const { unsigned n = 0; for (const Call& c : calls) n += c.what == what; return n; }
    const Call* last(Asked what) const { for (size_t n = calls.size(); n--;) if (calls[n].what == what) return &calls[n]; return nullptr; }

private:
    void note(Call c) { calls.push_back(std::move(c)); if (hook) hook(calls.back()); }
};

}  // namespace xbox_test
