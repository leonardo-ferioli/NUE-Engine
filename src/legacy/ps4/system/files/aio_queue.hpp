// Asynchronous reads and writes: what waits to be done, the threads of this machine that do it, and what became of it. aio.cpp has the functions of the title
// over this.
//
// A request is what one id stands for: one or several commands. The commands wait in a line, the request with the highest priority first and those of one
// priority as they came; a thread takes the next command of the first request in the line. So the commands of one request begin in their order, and with more
// than one thread several run at once.
#pragma once
#include "files/file.hpp"
#include "files/functions.hpp"
#include "threads/wait_queue.hpp"

#include <condition_variable>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace nue::legacy::ps4::system::files {

class AioQueue {
public:
    // The files are looked up now: a title may close a descriptor as soon as it has submitted. `ids`: one for all of them, or as many as there are commands.
    void submit(const AioCommand* commands, int32_t count, int32_t priority, Way way, int32_t* ids, bool one_each);

    // The others answer false when an id is nobody's; the rest is done all the same, and that one's state is 0.
    bool states(const int32_t* ids, int32_t count, uint32_t* states);
    bool cancel(const int32_t* ids, int32_t count, uint32_t* states);    // what nobody has begun is not done any more
    bool forget(const int32_t* ids, int32_t count, int32_t* results);    // the ids; what is on its way is finished. `results`: 0 or a kernel error
    // 0, kETIMEDOUT or kEINVAL. `deadline`: of nue_time_ns, or kForever
    int32_t wait(const int32_t* ids, int32_t count, uint32_t* states, AioWaitMode mode, int64_t deadline);

private:
    struct Step { AioCommand command{}; FileRef file; };
    struct Request {
        std::vector<Step> steps;
        Way way = Way::Read;
        size_t next = 0, running = 0;                                    // the first that nobody has taken; how many are being done
        uint32_t state = kAioSubmitted;
        bool cancelled = false;
        std::pair<int64_t, uint64_t> place;                              // in the line
        bool ended() const { return state == kAioCompleted || state == kAioAborted; }
    };
    using RequestRef = std::shared_ptr<Request>;

    void add(const AioCommand* commands, int32_t count, int32_t priority, Way way, int32_t* id);
    RequestRef find(int32_t id) const;
    void end_if_done(Request& r);
    void work();

    std::mutex mutex_;
    std::condition_variable work_;
    std::map<std::pair<int64_t, uint64_t>, RequestRef> line_;            // minus the priority, and the order they came in
    std::map<int32_t, RequestRef> requests_;                             // by id, until the title deletes them
    WaitQueue waiting_;                                                  // threads of the title. They look again whenever a request ends
    uint64_t arrivals_ = 0;
    int32_t last_id_ = 0;
    uint32_t threads_ = 0;
};
AioQueue& aio_queue();

}  // namespace nue::legacy::ps4::system::files
