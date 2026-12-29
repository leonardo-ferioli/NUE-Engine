// A module started, stopped, unloaded and started again (process.hpp). DT_INIT is the module's own start code: it runs the constructors of its init_array itself and then
// module_start, whose address it gets as a third argument; DT_FINI does the same with module_stop.
#include "images.hpp"

#include "nue_legacy/ps4/bridge/memory.hpp"
#include "nue_legacy/ps4/bridge/thread.hpp"

#include "nue/core.h"

#include <algorithm>
#include <cstring>

namespace nue::legacy::ps4 {
namespace process {
namespace {

// Whatever happens inside a module's code (its thread may end there), those who wait for it hear of it.
class Turn {
public:
    // With the lock: waits until nobody runs the module's start or end. False: this thread is the one that does, further up.
    static bool take(std::unique_lock<std::mutex>& lock, Image& m) {
        images().changed.wait(lock, [&] { return m.stage != Stage::Busy || m.busy == std::this_thread::get_id(); });
        return m.stage != Stage::Busy;
    }
    // With the lock, which the caller gives back before the guest runs.
    explicit Turn(Image& m) : m_(m) { m.stage = Stage::Busy; m.busy = std::this_thread::get_id(); }
    ~Turn() {
        Images& all = images();
        {
            std::lock_guard lock(all.mutex);
            m_.stage = started ? Stage::Started : Stage::Waiting;
            m_.started = started;
            if (started) all.started.push_back(&m_);
        }
        all.changed.notify_all();
    }
    Turn(const Turn&) = delete;
    Turn& operator=(const Turn&) = delete;
    bool started = false;
private:
    Image& m_;
};

// The module's data as it was linked. What it had exported stays where it was.
void refresh(const Image& m) {
    for (const ModuleSegment& s : m.segments)                           // the title may have changed them
        protect_pages(s.address / kPage * kPage, (s.address % kPage + s.bytes + kPage - 1) / kPage * kPage, s.protection);
    for (const Image::Data& d : m.fresh) {
        auto* to = reinterpret_cast<uint8_t*>(static_cast<uintptr_t>(d.address));
        if (!d.bytes.empty()) std::memcpy(to, d.bytes.data(), d.bytes.size());
        std::memset(to + d.bytes.size(), 0, static_cast<size_t>(d.memory_bytes - d.bytes.size()));
    }
    if (m.tls_module) fill_tls_image(m.tls_module, reinterpret_cast<const void*>(static_cast<uintptr_t>(m.tls)), m.tls_file_bytes);
}

}  // namespace

int32_t start_one(X64Context& c, Image& m, uint64_t arguments, uint64_t pointer) {
    Images& all = images();
    std::unique_lock lock(all.mutex);
    if (!m.linked) return -1;
    if (!Turn::take(lock, m)) return 0;                                 // its own start asks for a module that needs it
    if (m.stage == Stage::Started) return m.answer;
    const bool again = m.used;
    m.used = m.in_use = true;
    m.answer = 0;
    // A program built for the first systems (before 2.00) goes on with a module that does not want to.
    const bool may_refuse = !m.needed && !(all.program && all.program->sdk_version && all.program->sdk_version < 0x02000000);
    Turn turn(m);
    lock.unlock();
    if (again) refresh(m);
    NUE_LOGD("ps4", "%s starts", m.name.c_str());
    const int32_t answer = m.init ? call_guest<int32_t>(c, m.init, arguments, pointer, m.module_start) : 0;
    if (answer < 0) NUE_LOGW("ps4", "the start of %s answers %08x", m.name.c_str(), static_cast<unsigned>(answer));
    const bool refused = answer < 0 && may_refuse;
    if (refused && m.fini) call_guest(c, m.fini, uint64_t(0), uint64_t(0), uint64_t(0));
    lock.lock();
    m.answer = answer;
    if (refused) m.in_use = false;
    lock.unlock();
    turn.started = !refused;
    return answer;
}

int32_t stop_one(X64Context& c, Image& m, uint64_t arguments, uint64_t pointer) {
    Images& all = images();
    std::unique_lock lock(all.mutex);
    if (!Turn::take(lock, m) || m.stage != Stage::Started) return 0;
    all.started.erase(std::remove(all.started.begin(), all.started.end(), &m), all.started.end());
    m.started = false;
    const Turn turn(m);
    lock.unlock();
    NUE_LOGD("ps4", "%s ends", m.name.c_str());
    return m.fini ? call_guest<int32_t>(c, m.fini, arguments, pointer, m.module_stop) : 0;
}

}  // namespace process

using namespace process;

int32_t start_module(X64Context& c, const Module& module, uint64_t arguments, uint64_t pointer) {
    Images& all = images();
    Image* m = nullptr;
    std::vector<Image*> order;
    {
        std::lock_guard lock(all.mutex);
        m = all.known(module);
        if (!m || !m->linked || m->program) return -1;
        if (m->stage == Stage::Waiting) order = start_order(*m);
    }
    for (Image* n : order) if (n != m && !n->program) start_one(c, *n, 0, 0);
    return start_one(c, *m, arguments, pointer);
}

int32_t stop_module(X64Context& c, const Module& module, uint64_t arguments, uint64_t pointer) {
    Images& all = images();
    Image* m = nullptr;
    { std::lock_guard lock(all.mutex); m = all.known(module); }
    return m ? stop_one(c, *m, arguments, pointer) : 0;
}

bool unload_module(const Module& module) {
    Images& all = images();
    Image* m = nullptr;
    bool started = false;
    {
        std::lock_guard lock(all.mutex);
        m = all.known(module);
        if (!m || m->program || m->needed || !m->in_use) return false;
        started = m->stage == Stage::Started;
    }
    if (started) stop_one(current(), *m, 0, 0);
    std::lock_guard lock(all.mutex);
    m->in_use = false;
    return true;
}

}  // namespace nue::legacy::ps4
