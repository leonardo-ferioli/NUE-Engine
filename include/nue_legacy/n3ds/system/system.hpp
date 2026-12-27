// The system side of a Nintendo 3DS title: the kernel, the services behind its messages, the applets, the modules it loads, and the pieces of parts.hpp behind them.
//
//   auto title = n3ds::read_title(reader, bytes, &error);
//   n3ds::SystemConfig config; config.gpu = gpu.get(); config.dsp = dsp.get(); config.hid = &hid; config.files = &files;
//   auto system = n3ds::System::create(*title, config, &error);
//   system->process().attach(game_module);
//   while (running && !system->ended()) system->run_picture();
#pragma once
#include "nue_legacy/n3ds/bridge/process.hpp"

namespace nue::legacy::n3ds {

// Where archives live on the host: folders, by name ("save", "extdata/00000123", "sdmc", "system/cfg"). One with NUE's VFS behind it, one in memory for tests.
class Storage {
public:
    virtual ~Storage() = default;
    virtual bool exists(const std::string& path, bool& directory, uint64_t& bytes) = 0;     // paths with '/', from the storage's root
    virtual bool read(const std::string& path, uint64_t offset, std::span<uint8_t> bytes, uint64_t& read) = 0;
    virtual bool write(const std::string& path, uint64_t offset, std::span<const uint8_t> bytes) = 0;
    virtual bool create(const std::string& path, uint64_t bytes) = 0;
    virtual bool resize(const std::string& path, uint64_t bytes) = 0;
    virtual bool create_directory(const std::string& path) = 0;
    virtual bool remove(const std::string& path, bool recursively) = 0;
    virtual bool rename(const std::string& from, const std::string& to) = 0;
    struct Item { std::string name; bool directory = false; uint64_t bytes = 0; };
    virtual bool list(const std::string& path, std::vector<Item>& items) = 0;
    virtual uint64_t free_bytes() = 0;
};
std::unique_ptr<Storage> create_vfs_storage(const std::string& root);                       // a root of NUE's virtual file system, "user:n3ds/"
std::unique_ptr<Storage> create_memory_storage();

struct UserProfile {
    std::u16string name = u"NUE";
    uint8_t birth_month = 1, birth_day = 1, language = 1, region = 1, country = 49;         // language: 0 Japanese, 1 English, 2 French, 3 German, 4 Italian, 5 Spanish ... region: 1 USA
};
struct SystemConfig {
    GpuDevice* gpu = nullptr;
    DspDevice* dsp = nullptr;
    CsndDevice* csnd = nullptr;                 // null: csnd:SND answers and is silent
    HidSource* hid = nullptr;
    SocketProvider* sockets = nullptr;
    Storage* files = nullptr;                   // null: one in memory
    UserProfile user;
    ProcessConfig process;
    std::vector<uint8_t> shared_font;           // BCFNT; empty: the layer's own
    std::function<int64_t()> local_time;        // milliseconds since 1900 in local time; empty: the host's clock at the start, and guest time after it
    std::function<void(const std::string&)> output;                                         // svcOutputDebugString; empty: NUE's log
};

class System {
public:
    static std::unique_ptr<System> create(const Title& title, const SystemConfig& config, std::string* error);
    virtual ~System() = default;
    virtual Process& process() = 0;
    virtual void add_module(const arm::A32Module& module) = 0;                              // recompiled CROs, found by the hash of their code when the game loads one
    virtual void run_picture() = 0;             // to the next vertical blank of the top screen
    virtual void run(Tick until) = 0;
    virtual Tick now() const = 0;
    virtual bool ended() const = 0;             // svcExitProcess, svcBreak or a fatal error
    virtual void request_exit() = 0;            // the program closes: the title is told as by the HOME menu
};

}  // namespace nue::legacy::n3ds
