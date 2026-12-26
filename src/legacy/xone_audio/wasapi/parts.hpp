// The parts of the WASAPI folder, for each other.
#pragma once
#include "nue_legacy/xone/combase.hpp"
#include "module.hpp"

namespace nue::legacy::xone::audio {

inline constexpr char16_t kEndpoint[] = u"{0.0.0.00000000}.{6e75652d-786f-6e65-2d61-7564696f0001}";      // the identifier of the only device
HResult give_endpoint(void** out);                          // IMMDevice
HResult activate_client(const Guid& iid, void** out);       // IAudioClient, IAudioClient2
void add_activation();                                      // mmdevapi.dll
void add_devices();                                         // MMDeviceEnumerator
void add_media_device();                                    // Windows.Media.Devices.MediaDevice

}  // namespace nue::legacy::xone::audio
