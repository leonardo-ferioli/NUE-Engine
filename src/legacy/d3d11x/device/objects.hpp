// Object tables of the device: ids are reused, but only after the renderer has let the object go.
#pragma once
#include "nue_legacy/d3d11x/device.hpp"
#include <atomic>
#include <deque>
#include <map>
#include <mutex>
#include <shared_mutex>

namespace nue::d3d11x {

template <class T> class Table {   // guarded by the mutex of Objects. Elements never move: a pointer stays good while the object lives.
public:
    uint32_t add(T v) {
        uint32_t id;
        if (!free_.empty()) { id = free_.back(); free_.pop_back(); }
        else { items_.emplace_back(); id = uint32_t(items_.size()); }
        Item& i = items_[id - 1];
        i.value = std::move(v); i.used = true; i.condemned = false;
        ++alive_;
        return id;
    }
    T* get(uint32_t id) { return id && id <= items_.size() && items_[id - 1].used ? &items_[id - 1].value : nullptr; }
    bool condemn(uint32_t id) { if (!get(id) || items_[id - 1].condemned) return false; return items_[id - 1].condemned = true; }
    void remove(uint32_t id) { Item& i = items_[id - 1]; i.value = T{}; i.used = i.condemned = false; free_.push_back(id); --alive_; }
    uint32_t alive() const { return alive_; }

private:
    struct Item { T value{}; bool used = false, condemned = false; };
    std::deque<Item> items_;
    std::vector<uint32_t> free_;
    uint32_t alive_ = 0;
};

struct View { ResourceId resource; ViewDesc desc; };
struct List { std::shared_ptr<const CommandStream> stream; };

struct Objects {
    mutable std::shared_mutex mutex;
    mutable Table<ResourceDesc> resources;
    mutable Table<View> views;
    mutable Table<TranslatedShader> shaders;
    Table<char> samplers, blends, depths, rasters, layouts;
    Table<QueryType> queries;
    Table<List> lists;
    struct Condemned { ObjectKind::Value kind; uint32_t id; uint64_t serial; };
    std::vector<Condemned> condemned;
    std::map<uint32_t, uint32_t> view_counts;                               // resource -> views of it
    std::map<uint32_t, uint64_t> list_serials;                              // list -> when its recording began
    std::vector<std::weak_ptr<std::atomic<uint64_t>>> recordings;           // the same for each deferred context
    uint64_t serial = 1;
};

}  // namespace nue::d3d11x
