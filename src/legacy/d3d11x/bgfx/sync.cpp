// Submissions, fences, queries and the end of the frame. A fence is an epoch: the number of the submission it ended.
#include "bgfx/gpu.hpp"
#include <algorithm>
#include <cstring>

namespace nue::d3d11x {

uint64_t BgfxGpuImpl::submit() {
    if (recorded_) {
        d3d::end(list_);
        last_ = d3d::submit(list_);
        d3d::begin(list_, true);
        recorded_ = false; draws_ = 0; uploaded_ = 0;
    }
    std::lock_guard lock(sync_mutex_);
    submitted_.emplace_back(epoch_, last_);
    return epoch_++;
}

// Any thread. An epoch that is still being recorded is not reached, and waiting for it would never end.
bool BgfxGpuImpl::reached(uint64_t epoch, bool wait) {
    d3d::Serial serial = 0;
    {
        std::lock_guard lock(sync_mutex_);
        while (!submitted_.empty() && d3d::isComplete(submitted_.front().second)) { done_ = submitted_.front().first; submitted_.pop_front(); }
        if (epoch <= done_) return true;
        if (!wait || epoch >= epoch_) return false;
        for (const auto& [e, s] : submitted_) if (e == epoch) serial = s;
    }
    return d3d::wait(serial);
}

uint64_t BgfxGpuImpl::insert_fence() { return submit(); }
bool BgfxGpuImpl::fence_done(uint64_t f) { return reached(f, false); }
void BgfxGpuImpl::wait_fence(uint64_t f) { reached(f, true); }
// Titles flush after every few lists to keep the console's GPU busy. A submission costs far more here, and nobody can see the difference: fences, queries and
// write_when_done() send the work themselves. What was uploaded goes too when it is much, or a title that only loads would keep all of it.
void BgfxGpuImpl::flush() { if (draws_ >= 500 || uploaded_ >= 64u << 20) submit(); }
void BgfxGpuImpl::write_when_done(void* where, uint64_t v, uint32_t bytes) {
    submit();
    completion_.add(last_, where, v, bytes);
}

void BgfxGpuImpl::begin_query(QueryId id) { const NativeQuery* q = queries_.get(id.id); if (q && q->query && q->type != QueryType::Timestamp) d3d::beginQuery(work(), q->query); }
void BgfxGpuImpl::end_query(QueryId id) {
    NativeQuery* q = queries_.get(id.id);
    if (!q) return;
    if (q->query) d3d::endQuery(work(), q->query);
    q->epoch = epoch_; recorded_ = true;
}
bool BgfxGpuImpl::query_result(QueryId id, std::span<std::byte> out) {
    const NativeQuery* q = queries_.get(id.id);
    if (!q || !q->epoch) return false;
    if (q->epoch >= epoch_) submit();   // asking is what sends the work, as GetData does
    uint64_t v = 0;
    if (!reached(q->epoch, false) || (q->query && !d3d::getQueryResult(q->query, &v))) return false;
    std::fill(out.begin(), out.end(), std::byte{0});
    const auto put = [&](const auto& x) { std::memcpy(out.data(), &x, std::min(out.size(), sizeof x)); };
    switch (q->type) {
        case QueryType::Event: put(uint32_t(1)); break;
        case QueryType::OcclusionPredicate: put(uint32_t(v != 0)); break;
        case QueryType::TimestampDisjoint: put(uint64_t(1000000000)); break;   // results are nanoseconds; Disjoint stays false
        case QueryType::PipelineStatistics: break;                            // zeros
        default: put(v); break;
    }
    return true;
}

void BgfxGpuImpl::present(ResourceId image, uint32_t interval) {
    recorded_ = true;                   // what the screen shows may have been created without a list
    frames_.push_back(submit());
    if (desc_.present) desc_.present(native(image), interval);
    if (frames_.size() > 2) { reached(frames_.front(), true); frames_.pop_front(); }   // the CPU stays at most two frames ahead
}

}  // namespace nue::d3d11x
