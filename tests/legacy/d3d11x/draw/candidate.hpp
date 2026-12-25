// The renderer under test: NUE's bgfx when the build has it, else WARP.
#pragma once
#include "nue_legacy/d3d11x/gpu.hpp"
#include <functional>
#include <memory>
#include <string>

namespace d3d11x_test {
class Candidate {
public:
    bool open(std::string* why);
    const char* name() const;
    bool strict() const;   // the same GPU as the reference: made-up numbers in real shaders must come out alike too. WARP rounds and picks mips its own way.
    nue::d3d11x::Gpu& fresh(std::function<void(const std::string&)> log);   // an adapter nobody has used; done() before the next one
    void done();
    void close();
private:
    std::unique_ptr<nue::d3d11x::Gpu> gpu_;
};
}
