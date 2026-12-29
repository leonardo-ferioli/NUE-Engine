// POSIX semaphores with a name: sem_open answers the same sem_t to everybody that asks for the name, and what sem_unlink has taken the name from lives until
// the last one has closed it.
#include "sync/functions.hpp"
#include "sync/posix_semaphore.hpp"

#include "nue_legacy/ps4/bridge/services.hpp"

#include <algorithm>
#include <memory>
#include <vector>

namespace nue::legacy::ps4::system::sync {
namespace {

constexpr int32_t kCreate = 0x200, kExclusive = 0x800;                      // O_CREAT, O_EXCL
constexpr size_t kLongest = 1023;

struct Named {
    uint64_t variable = 0;                                                  // the title's sem_t
    std::string name;
    uint32_t opened = 0;
    bool linked = true;                                                     // still found by its name
};
struct Table {
    std::mutex mutex;
    std::vector<std::unique_ptr<Named>> all;
    Named* find(const std::string& name) {
        for (const auto& n : all) if (n->linked && n->name == name) return n.get();
        return nullptr;
    }
    void forget(const Named* gone) {
        end_semaphore(const_cast<uint64_t*>(&gone->variable));
        all.erase(std::find_if(all.begin(), all.end(), [gone](const auto& n) { return n.get() == gone; }));
    }
};
Table& table() { static auto* t = new Table; return *t; }

uint64_t* failed(int32_t errno_number) { posix_error(errno_number); return nullptr; }      // SEM_FAILED

}  // namespace

uint64_t* sem_open(const char* name, int32_t flags, VarArgs more) {
    if (!name || name[0] != '/' || (flags & ~(kCreate | kExclusive))) return failed(kEINVAL);
    const std::string wanted(name);
    if (wanted.size() > kLongest) return failed(kENAMETOOLONG);
    Table& t = table();
    std::lock_guard lock(t.mutex);
    if (Named* const n = t.find(wanted)) {
        if ((flags & kCreate) && (flags & kExclusive)) return failed(kEEXIST);
        ++n->opened;
        return &n->variable;
    }
    if (!(flags & kCreate)) return failed(kENOENT);
    more.get<int32_t>();                                                    // the mode: all of the process may
    const uint32_t units = more.get<uint32_t>();
    auto n = std::make_unique<Named>();
    if (const int32_t error = make_semaphore(&n->variable, units, name, true)) return failed(error);
    n->name = wanted;
    n->opened = 1;
    t.all.push_back(std::move(n));
    return &t.all.back()->variable;
}

int32_t sem_close(uint64_t* sem) {
    Table& t = table();
    std::lock_guard lock(t.mutex);
    for (const auto& n : t.all) {
        if (&n->variable != sem || !n->opened) continue;
        if (!--n->opened && !n->linked) t.forget(n.get());
        return 0;
    }
    return posix_error(kEINVAL);
}

int32_t sem_unlink(const char* name) {
    Table& t = table();
    std::lock_guard lock(t.mutex);
    Named* const n = name ? t.find(name) : nullptr;
    if (!n) return posix_error(kENOENT);
    n->linked = false;
    if (!n->opened) t.forget(n);
    return 0;
}

}  // namespace nue::legacy::ps4::system::sync
