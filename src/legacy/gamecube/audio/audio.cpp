#include "nue_legacy/gamecube/audio/audio.hpp"

#include "stream.hpp"

namespace nue::legacy::gamecube {
namespace {
class Parts final : public Audio {
public:
    Parts(dol::Guest& guest, const AudioDesc& desc)
        : own_(desc.sink ? nullptr : dol::make_nue_sink(guest.clock())), sink_(desc.sink ? *desc.sink : *own_),
          dsp_(dol::DspInterface::create(guest.machine(), sink_, true)), streaming_(dol::AudioInterface::create(guest.machine(), *dsp_, sink_)) {
        dsp_->add_programs(dol::common_programs());
        dsp_->add_programs(dol::gamecube_ax_programs());
        dsp_->add_programs(dol::jaudio_programs());
        if (desc.stream) streaming_->set_stream(audio::Stream(desc.stream));
        guest.bus().attach(dol::DspInterface::kBase, dol::DspInterface::kBytes, *dsp_);
        guest.bus().attach(0x0C006C00, dol::AudioInterface::kBytes, *streaming_);
    }
    dol::DspInterface& dsp() override { return *dsp_; }
private:
    const std::unique_ptr<dol::SoundSink> own_;
    dol::SoundSink& sink_;
    const std::unique_ptr<dol::DspInterface> dsp_;
    const std::unique_ptr<dol::AudioInterface> streaming_;
};
}  // namespace

std::unique_ptr<Audio> Audio::create(dol::Guest& guest, const AudioDesc& desc) { return std::make_unique<Parts>(guest, desc); }

}  // namespace nue::legacy::gamecube
