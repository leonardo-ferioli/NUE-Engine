// Handles, named objects and waits.
#include "kernel/kernel.hpp"

#include <algorithm>
#include <shared_mutex>
#include <unordered_map>

namespace nue::legacy::xone::kernel {
namespace {

struct Slot { Ref<Object> object; uint32_t generation = 1; uint32_t next_free = 0; };
std::shared_mutex g_handles_mutex;
std::vector<Slot> g_slots;
uint32_t g_free = 0, g_open = 0;                            // g_free: index + 1 of a free slot
constexpr uint32_t kIndexBits = 18, kGenerations = 4096;    // handle = (generation << 20) | (index + 1) << 2: below 2^32, positive as an int32_t is not needed

Slot* slot_of(Handle handle) {
    if (handle & 3 || handle >> 32) return nullptr;
    const uint32_t index = (uint32_t(handle) >> 2) & ((1u << kIndexBits) - 1);
    if (!index || index > g_slots.size()) return nullptr;
    Slot& slot = g_slots[index - 1];
    return slot.object && slot.generation == uint32_t(handle) >> 20 ? &slot : nullptr;
}

std::mutex g_names_mutex;
std::unordered_map<std::u16string, Object*>& names() { static auto* map = new std::unordered_map<std::u16string, Object*>; return *map; }

}  // namespace

Handle open_handle(Ref<Object> object) {
    std::unique_lock lock(g_handles_mutex);
    uint32_t index = g_free;
    if (index) g_free = g_slots[index - 1].next_free;
    else {
        if (g_slots.size() + 1 >= (1u << kIndexBits)) return 0;
        g_slots.emplace_back();
        index = uint32_t(g_slots.size());
    }
    Slot& slot = g_slots[index - 1];
    object->handles.fetch_add(1);
    slot.object = std::move(object);
    ++g_open;
    return uint64_t(slot.generation) << 20 | index << 2;
}

Ref<Object> find_object(Handle handle) {
    std::shared_lock lock(g_handles_mutex);
    Slot* slot = slot_of(handle);
    return slot ? slot->object : Ref<Object>();
}

bool close_handle(Handle handle) {
    Ref<Object> object;
    {
        std::unique_lock lock(g_handles_mutex);
        Slot* slot = slot_of(handle);
        if (!slot) return false;
        object = std::exchange(slot->object, {});
        slot->generation = slot->generation + 1 == kGenerations ? 1 : slot->generation + 1;
        slot->next_free = g_free;
        g_free = (uint32_t(handle) >> 2) & ((1u << kIndexBits) - 1);
        --g_open;
    }
    if (object->handles.fetch_sub(1) == 1) object->closed();
    return true;
}

Ref<Waitable> find_waitable(Handle handle) {
    if (handle == kCurrentThread) return Ref<Waitable>(&self());
    Ref<Object> object = find_object(handle);
    if (!object || object->kind == Kind::Find || object->kind == Kind::CompletionPort) { set_last_error(ERROR_INVALID_HANDLE_); return {}; }
    return Ref<Waitable>(static_cast<Waitable*>(object.get()));
}

uint32_t handle_count() { std::shared_lock lock(g_handles_mutex); return g_open; }

std::mutex& names_mutex() { return g_names_mutex; }
Object* find_name(const std::u16string& name) {
    const auto it = names().find(name);
    if (it == names().end()) return nullptr;
    // An object on its way out (no reference left, waiting for this lock in its destructor) no longer exists.
    uint32_t n = it->second->references.load();
    while (n && !it->second->references.compare_exchange_weak(n, n + 1)) {}
    return n ? it->second : nullptr;                        // with one reference more, for the caller
}
void add_name(Object* object) { names()[object->name] = object; }
void forget_name(Object* object) {
    if (object->name.empty()) return;
    std::lock_guard lock(g_names_mutex);
    const auto it = names().find(object->name);
    if (it != names().end() && it->second == object) names().erase(it);
}

// ---------------------------------------------------------------------------------------------------- waits
std::mutex& dispatcher() { static auto* mutex = new std::mutex; return *mutex; }

namespace {

void unlink(Waiter& waiter) {
    for (uint32_t i = 0; i < waiter.count; ++i) {
        WaitBlock& block = waiter.blocks[i];
        Waitable& object = *waiter.objects[i];
        (block.previous ? block.previous->next : object.first) = block.next;
        (block.next ? block.next->previous : object.last) = block.previous;
    }
}

bool all_ready(const Waiter& waiter) {
    for (uint32_t i = 0; i < waiter.count; ++i) if (!waiter.objects[i]->ready(waiter.thread)) return false;
    return true;
}
uint32_t take_all(Waiter& waiter) {
    bool abandoned = false;
    for (uint32_t i = 0; i < waiter.count; ++i) abandoned |= waiter.objects[i]->take(waiter.thread);
    return abandoned ? kWaitAbandoned : 0;
}

}  // namespace

void wake(Waitable& object) {
    WaitBlock* block = object.first;
    while (block) {
        Waiter& waiter = *block->waiter;
        if (!object.ready(waiter.thread)) {
            if (object.kind != Kind::Mutex) return;         // whether a mutex is free depends on who asks
            block = block->next;
            continue;
        }
        if (waiter.all && !all_ready(waiter)) { block = block->next; continue; }
        waiter.result = waiter.all ? take_all(waiter) : block->index + (object.take(waiter.thread) ? kWaitAbandoned : 0);
        waiter.done = true;
        unlink(waiter);
        nue_semaphore_post(waiter.thread->park);
        block = object.first;                               // the list changed
    }
}

uint32_t wait(Waitable* const* objects, uint32_t count, bool all, uint32_t milliseconds) {
    Thread& thread = self();
    checkpoint(thread);
    Waiter waiter;
    WaitBlock blocks[64];
    waiter.thread = &thread;
    waiter.objects = objects;
    waiter.blocks = blocks;
    waiter.count = count;
    waiter.all = all;
    {
        std::lock_guard lock(dispatcher());
        if (all) { if (all_ready(waiter)) return take_all(waiter); }
        else for (uint32_t i = 0; i < count; ++i) if (objects[i]->ready(&thread)) return i + (objects[i]->take(&thread) ? kWaitAbandoned : 0);
        if (milliseconds == 0) return kWaitTimeout;
        for (uint32_t i = 0; i < count; ++i) {
            WaitBlock& block = blocks[i];
            Waitable& object = *objects[i];
            block = {&waiter, object.last, nullptr, i};
            (object.last ? object.last->next : object.first) = &block;
            object.last = &block;
        }
    }
    const nue_result parked = nue_semaphore_wait(thread.park, milliseconds == kInfinite ? -1 : int64_t(milliseconds) * 1'000'000);
    if (parked != NUE_OK) {
        bool done;
        {
            std::lock_guard lock(dispatcher());
            done = waiter.done;
            if (!done) unlink(waiter);
        }
        if (!done) { checkpoint(thread); return kWaitTimeout; }
        nue_semaphore_wait(thread.park, -1);                // it was satisfied at the last moment: take the token
    }
    checkpoint(thread);
    return waiter.result;
}

void set_event(Event& event) { std::lock_guard lock(dispatcher()); event.set = true; wake(event); }
void reset_event(Event& event) { std::lock_guard lock(dispatcher()); event.set = false; }

}  // namespace nue::legacy::xone::kernel
