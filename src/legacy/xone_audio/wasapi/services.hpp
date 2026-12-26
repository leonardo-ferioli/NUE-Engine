// What IAudioClient::GetService gives: small objects over one Stream.
#pragma once
#include "wasapi/stream.hpp"

namespace nue::legacy::xone::audio {

class Services {
public:
    ~Services();
    HResult get(const Guid& iid, const std::shared_ptr<Stream>& stream, void** out);
private:
    struct Made { Guid iid; GuestRef object; };
    std::vector<Made> made_;
};
// Each file makes its own; null when the identifier is another's.
void* make_render_client(const Guid& iid, const std::shared_ptr<Stream>& stream);
void* make_clock(const Guid& iid, const std::shared_ptr<Stream>& stream);
void* make_volume(const Guid& iid, const std::shared_ptr<Stream>& stream);

}  // namespace nue::legacy::xone::audio
