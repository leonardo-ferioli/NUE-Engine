#include "draw/candidate.hpp"
#include "draw/d3d11_gpu.hpp"

namespace d3d11x_test {
bool Candidate::open(std::string* why) { return create_d3d11_gpu(true, why) != nullptr; }
const char* Candidate::name() const { return "WARP"; }
bool Candidate::strict() const { return false; }
nue::d3d11x::Gpu& Candidate::fresh(std::function<void(const std::string&)>) { gpu_ = create_d3d11_gpu(true, nullptr); return *gpu_; }
void Candidate::done() { gpu_.reset(); }
void Candidate::close() {}
}
