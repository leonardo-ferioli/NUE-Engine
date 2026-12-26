// A trophy was unlocked: for a port that shows it. The state itself is kept in the folder NetDesc::trophies. Owner: package ps3-np.
#pragma once
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace nue::legacy::ps3 {

struct Trophy { int32_t id = 0; char grade = 'B'; /* P G S B */ bool hidden = false; std::string name, detail; std::vector<uint8_t> icon; /* PNG */ };
void set_trophy_listener(std::function<void(const Trophy&)> unlocked);      // called on the guest thread that unlocked it

}  // namespace nue::legacy::ps3
