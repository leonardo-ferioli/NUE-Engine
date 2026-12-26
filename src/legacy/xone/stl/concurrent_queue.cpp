// Concurrency::concurrent_queue. The program's class derives from this base (public header concurrent_queue.h): it makes and frees the pages and copies the
// items; here is the order. Pushing takes a place at once and copies afterwards, so copies run in parallel; popping takes the oldest place and waits for its copy.
#include "kernel/api.hpp"
#include "stl/stl.hpp"

#include <deque>
#include <iterator>
#include <memory>
#include <mutex>

namespace nue::legacy::xone::stl {
namespace {
struct Page { Page* next; uint64_t mask; };                     // the items follow
enum Function : unsigned { kMoveItem, kCopyItem, kTakeItem, kDestroy, kAllocatePage, kFreePage };

struct Block {
    Page* page;
    std::atomic<uint32_t> ready{0}, broken{0}, left;            // a bit per item: copied; its copy threw. Items not popped yet
    Block(Page* p, uint32_t items) : page(p), left(items) {}
};
struct Order {
    std::mutex mutex;
    std::deque<std::shared_ptr<Block>> blocks;
    uint64_t head = 0, tail = 0, first = 0;                     // places taken by pop and push; the place of blocks[0]'s first item
};
struct Queue { const uint64_t* vtable; Order* order; uint64_t per_page, item_size; };
static_assert(sizeof(Queue) == 32);

Queue* construct(Queue* q, uint64_t item_size);
void finish_clear(X64Context& c, Queue* q) {
    std::deque<std::shared_ptr<Block>> all;
    {
        std::lock_guard lock(q->order->mutex);
        all.swap(q->order->blocks);
        q->order->head = q->order->tail = q->order->first = 0;
    }
    for (const auto& b : all) if (b->page) call_method<void>(c, q, kFreePage, b->page);
}
void destroy(Queue* q) { delete std::exchange(q->order, nullptr); }          // the program's destructor called finish_clear: its functions are gone now
Queue* remove(Queue* q, uint32_t flags) { destroy(q); if (flags & 1) crt::release(q); return q; }

void push(X64Context& c, Queue* q, const void* item, Function how) {
    Order& o = *q->order;
    std::shared_ptr<Block> block;
    uint64_t index;
    {
        std::unique_lock lock(o.mutex);
        if ((o.tail - o.first) / q->per_page >= o.blocks.size()) {
            lock.unlock();                                      // the program's code runs without the lock; two threads may both bring a page
            Page* page = call_method<Page*>(c, q, kAllocatePage);
            if (!page) cxx::raise(c, cxx::Std::bad_alloc, "bad allocation");
            *page = {};
            lock.lock();
            o.blocks.push_back(std::make_shared<Block>(page, uint32_t(q->per_page)));
        }
        const uint64_t place = o.tail++ - o.first;
        block = o.blocks[size_t(place / q->per_page)];
        index = place % q->per_page;
    }
    struct Finish {                                             // also when the copy throws: whoever pops must not wait for ever
        Block& b; uint32_t bit; bool copied = false;
        ~Finish() { if (!copied) b.broken.fetch_or(bit, std::memory_order_relaxed); b.ready.fetch_or(bit, std::memory_order_release); b.ready.notify_all(); }
    } finish{*block, 1u << index};
    call_method<void>(c, q, how, block->page, index, item);
    finish.copied = true;
}
void push_copy(X64Context& c, Queue* q, const void* item) { push(c, q, item, kCopyItem); }
void push_move(X64Context& c, Queue* q, void* item) { push(c, q, item, kMoveItem); }

bool pop(X64Context& c, Queue* q, void* out) {
    Order& o = *q->order;
    for (;;) {
        std::shared_ptr<Block> block;
        uint64_t index;
        {
            std::lock_guard lock(o.mutex);
            if (o.head == o.tail) return false;
            const uint64_t place = o.head++ - o.first;
            block = o.blocks[size_t(place / q->per_page)];
            index = place % q->per_page;
        }
        const uint32_t bit = 1u << index;
        for (uint32_t r = block->ready.load(std::memory_order_acquire); !(r & bit); r = block->ready.load(std::memory_order_acquire)) block->ready.wait(r, std::memory_order_acquire);
        struct Finish {
            X64Context& c; Queue* q; Order& o; Block& b;
            ~Finish() noexcept(false) {
                if (b.left.fetch_sub(1, std::memory_order_acq_rel) != 1) return;
                Page* page = std::exchange(b.page, nullptr);
                {
                    std::lock_guard lock(o.mutex);              // pages may end out of order; their place goes when the ones before went
                    while (!o.blocks.empty() && !o.blocks.front()->left.load(std::memory_order_acquire) && !o.blocks.front()->page) { o.blocks.pop_front(); o.first += q->per_page; }
                }
                call_method<void>(c, q, kFreePage, page);
            }
        } finish{c, q, o, *block};
        if (block->broken.load(std::memory_order_relaxed) & bit) continue;
        call_method<void>(c, q, kTakeItem, out, block->page, index);
        return true;
    }
}
bool empty(const Queue* q) { std::lock_guard lock(q->order->mutex); return q->order->head == q->order->tail; }
uint64_t size(const Queue* q) { std::lock_guard lock(q->order->mutex); return q->order->tail - q->order->head; }
void swap(Queue* a, Queue* b) { std::swap(a->order, b->order); }
void throw_exception(X64Context& c, const Queue*) { cxx::raise(c, cxx::Std::bad_alloc, "bad allocation"); }
void pure(X64Context&) { fatal("xone: a virtual function of concurrent_queue was called while the queue was being made or destroyed"); }

Queue* construct(Queue* q, uint64_t item_size) {
    static const uint64_t* table = [] {
        const uint64_t none = bridge::add_host(&pure, "concurrent_queue");
        return cxx::functions(cxx::locator({{".?AV_Concurrent_queue_base_v4@details@Concurrency@@", 0}}), {none, none, none, host<&remove>("~_Concurrent_queue_base_v4"), none, none});
    }();
    q->vtable = table;
    q->order = new Order;
    q->item_size = item_size;
    q->per_page = item_size <= 8 ? 32 : item_size <= 16 ? 16 : item_size <= 32 ? 8 : item_size <= 64 ? 4 : item_size <= 128 ? 2 : 1;
    return q;
}
#define Q(name) "@_Concurrent_queue_base_v4@details@Concurrency@@" name
const Export kExports[] = {
    NUE_STL("??0_Concurrent_queue_base_v4@details@Concurrency@@IEAA@_K@Z", construct), NUE_STL("??1_Concurrent_queue_base_v4@details@Concurrency@@MEAA@XZ", destroy), NUE_STL("?_Internal_push" Q("IEAAXPEBX@Z"), push_copy),
    NUE_STL("?_Internal_move_push" Q("IEAAXPEAX@Z"), push_move), NUE_STL("?_Internal_pop_if_present" Q("IEAA_NPEAX@Z"), pop), NUE_STL("?_Internal_empty" Q("IEBA_NXZ"), empty), NUE_STL("?_Internal_size" Q("IEBA_KXZ"), size),
    NUE_STL("?_Internal_swap" Q("IEAAXAEAV123@@Z"), swap), NUE_STL("?_Internal_finish_clear" Q("IEAAXXZ"), finish_clear), NUE_STL("?_Internal_throw_exception" Q("IEBAXXZ"), throw_exception),
};
}  // namespace
void add_queue() { add_library(kLibrary, kExports, std::size(kExports)); }
}  // namespace nue::legacy::xone::stl
