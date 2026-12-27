// The executables on a disc. The console starts default.xbe, and a title may start others by itself (XLaunchNewImage): a launcher and the game, for instance. All of them
// load at the same address, so each is a program of its own to the recompiler, with a name of its own before its functions.
#pragma once
#include "nue_legacy/xbox/loader/xdvdfs.hpp"

namespace nue::legacy::xbox::loader {

struct DiscProgram {
    std::string path;                                               // "default.xbe", "media/game.xbe"
    std::string name;                                               // an identifier that no other on the disc has: "default", "game"
    const DiscEntry* file = nullptr;
};
// Every *.xbe of the disc, the root's default.xbe first and the others in the order of their paths. A name is that of the file, with its folders where two files have the
// same one. `prefix` goes before all of them ("mine" makes mine_default).
std::vector<DiscProgram> find_programs(const Disc& disc, const std::string& prefix = {});

}  // namespace nue::legacy::xbox::loader
