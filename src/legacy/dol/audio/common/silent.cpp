#include "common/programs.hpp"

#include <utility>

namespace nue::legacy::dol::audio {
namespace {
class Silent final : public DspProgram {
public:
    explicit Silent(DspPort port) : port_(std::move(port)) {}
    void start() override { port_.mail(kTaskReady); port_.interrupt(); }
    void mail(uint32_t) override {}
private:
    DspPort port_;
};
}  // namespace

std::unique_ptr<DspProgram> make_silent(DspPort port) { return std::make_unique<Silent>(std::move(port)); }

}  // namespace nue::legacy::dol::audio
