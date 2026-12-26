// The collections of the Windows Runtime that the layer gives (IVectorView, IMapView of texts, IIterable), and reading those of the title.
//
//   using Users = VectorView<ObjectItem>;
//   *out = make<Users>(collection("rc(Windows.Example.User;{...})", "Windows.Example.User"), std::vector<GuestRef>{...})->guest();
//
// What is in one never changes. `Item` says how an element is kept (Stored) and how the title gets it (Abi):
#pragma once
#include "nue_legacy/xone/winrt.hpp"

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

namespace nue::legacy::xone {

struct ObjectItem {
    using Stored = GuestRef; using Abi = void*;
    static Abi give(const Stored& s) { return GuestRef(s).detach(); }
    static bool same(const Stored& s, Abi a) { return s.get() == a; }
};
struct StringItem {
    using Stored = std::u16string; using Abi = HString;
    static Abi give(const Stored& s) { return make_string(std::u16string_view(s)); }
    static bool same(const Stored& s, Abi a) { return view(a) == s; }
};
template <class T> struct ValueItem {
    using Stored = T; using Abi = T;
    static Abi give(const Stored& s) { return s; }
    static bool same(const Stored& s, Abi a) { return s == a; }
};

struct CollectionKind { std::string name; Guid view, iterable, iterator; };
CollectionKind collection(std::string_view signature, std::string_view name = {});            // of an element, as generic_iid wants it; `name` for GetRuntimeClassName

struct IIterator_; struct IIterable_; struct IVectorView_;
template <class Item> class Iterator final : public RuntimeObject<Iterator<Item>, Interface<IIterator_>> {
public:
    using Items = std::shared_ptr<const std::vector<typename Item::Stored>>;
    using Abi = typename Item::Abi;
    Iterator(const CollectionKind& kind, Items items) : kind_(kind), items_(std::move(items)) {
        Interface<IIterator_>::vtable = vtable_named<Interface<IIterator_>, NUE_XONE_IINSPECTABLE(Iterator), &Iterator::get_Current, &Iterator::get_HasCurrent, &Iterator::MoveNext, &Iterator::GetMany>("IIterator");
    }
    void* query(const Guid& iid) {
        if (iid == kIidUnknown || iid == kIidInspectable || iid == kIidAgileObject || iid == kind_.iterator) return static_cast<Interface<IIterator_>*>(this);
        return iid == kIidWeakReferenceSource ? static_cast<Interface<IWeakReferenceSource>*>(this) : nullptr;
    }
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(&kind_.iterator, 1, count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string("Windows.Foundation.Collections.IIterator`1<" + kind_.name + ">"); return S_Ok; }
    HResult get_Current(Abi* out) { if (!out) return E_Pointer; if (at_ >= items_->size()) { *out = {}; return E_Bounds; } *out = Item::give((*items_)[at_]); return S_Ok; }
    HResult get_HasCurrent(bool* out) { if (!out) return E_Pointer; *out = at_ < items_->size(); return S_Ok; }
    HResult MoveNext(bool* out) {
        if (!out) return E_Pointer;
        if (at_ >= items_->size()) { *out = false; return E_Bounds; }
        *out = ++at_ < items_->size();
        return S_Ok;
    }
    HResult GetMany(uint32_t capacity, Abi* items, uint32_t* actual) {
        if (!actual || (capacity && !items)) return E_Pointer;
        uint32_t n = 0;
        while (n < capacity && at_ < items_->size()) items[n++] = Item::give((*items_)[at_++]);
        *actual = n;
        return S_Ok;
    }
private:
    const CollectionKind kind_;
    const Items items_;
    size_t at_ = 0;
};

template <class Item> class VectorView final : public RuntimeObject<VectorView<Item>, Interface<IVectorView_>, Interface<IIterable_>> {
public:
    using Abi = typename Item::Abi;
    VectorView(CollectionKind kind, std::vector<typename Item::Stored> items) : kind_(std::move(kind)), items_(std::make_shared<const std::vector<typename Item::Stored>>(std::move(items))) {
        Interface<IVectorView_>::vtable = vtable_named<Interface<IVectorView_>, NUE_XONE_IINSPECTABLE(VectorView), &VectorView::GetAt, &VectorView::get_Size, &VectorView::IndexOf, &VectorView::GetMany>("IVectorView");
        Interface<IIterable_>::vtable = vtable_named<Interface<IIterable_>, NUE_XONE_IINSPECTABLE(VectorView), &VectorView::First>("IIterable");
    }
    void* query(const Guid& iid) {
        if (iid == kIidUnknown || iid == kIidInspectable || iid == kIidAgileObject || iid == kind_.view) return static_cast<Interface<IVectorView_>*>(this);
        if (iid == kind_.iterable) return static_cast<Interface<IIterable_>*>(this);
        return iid == kIidWeakReferenceSource ? static_cast<Interface<IWeakReferenceSource>*>(this) : nullptr;
    }
    HResult GetIids(uint32_t* count, Guid** out) { const Guid all[] = {kind_.view, kind_.iterable}; return give_iids(all, 2, count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string("Windows.Foundation.Collections.IVectorView`1<" + kind_.name + ">"); return S_Ok; }
    HResult GetAt(uint32_t index, Abi* out) { if (!out) return E_Pointer; if (index >= items_->size()) { *out = {}; return E_Bounds; } *out = Item::give((*items_)[index]); return S_Ok; }
    HResult get_Size(uint32_t* out) { if (!out) return E_Pointer; *out = uint32_t(items_->size()); return S_Ok; }
    HResult IndexOf(Abi value, uint32_t* index, bool* found) {
        if (!index || !found) return E_Pointer;
        const auto it = std::find_if(items_->begin(), items_->end(), [&](const auto& s) { return Item::same(s, value); });
        *found = it != items_->end();
        *index = *found ? uint32_t(it - items_->begin()) : 0;
        return S_Ok;
    }
    HResult GetMany(uint32_t start, uint32_t capacity, Abi* items, uint32_t* actual) {
        if (!actual || (capacity && !items)) return E_Pointer;
        *actual = 0;
        if (start > items_->size()) return E_Bounds;
        while (*actual < capacity && start + *actual < items_->size()) { items[*actual] = Item::give((*items_)[start + *actual]); ++*actual; }
        return S_Ok;
    }
    HResult First(void** out) { if (!out) return E_Pointer; *out = make<Iterator<Item>>(kind_, items_)->guest(); return S_Ok; }
private:
    const CollectionKind kind_;
    const typename Iterator<Item>::Items items_;
};

// IMapView<String, V> of objects, with IIterable<IKeyValuePair<String, V>>.
struct IMapView_; struct IKeyValuePair_;
struct MapKind { std::string name; Guid view, pair; CollectionKind pairs; };
MapKind string_map(std::string_view signature, std::string_view name = {});                    // of V
class KeyValuePair final : public RuntimeObject<KeyValuePair, Interface<IKeyValuePair_>> {
public:
    KeyValuePair(const MapKind& kind, std::u16string key, GuestRef value);
    void* query(const Guid& iid);
    HResult GetIids(uint32_t* count, Guid** out) { return give_iids(&iid_, 1, count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view(name_)); return S_Ok; }
    HResult get_Key(HString* out) { if (!out) return E_Pointer; *out = StringItem::give(key_); return S_Ok; }
    HResult get_Value(void** out) { if (!out) return E_Pointer; *out = ObjectItem::give(value_); return S_Ok; }
private:
    const Guid iid_;
    const std::string name_;
    const std::u16string key_;
    const GuestRef value_;
};
class MapView final : public RuntimeObject<MapView, Interface<IMapView_>, Interface<IIterable_>> {
public:
    using Entries = std::vector<std::pair<std::u16string, GuestRef>>;                          // no key twice
    MapView(MapKind kind, Entries entries);
    void* query(const Guid& iid);
    HResult GetIids(uint32_t* count, Guid** out) { const Guid all[] = {kind_.view, kind_.pairs.iterable}; return give_iids(all, 2, count, out); }
    HResult GetRuntimeClassName(HString* out) { if (!out) return E_Pointer; *out = make_string(std::string_view(kind_.name)); return S_Ok; }
    HResult Lookup(HString key, void** out);
    HResult get_Size(uint32_t* out) { if (!out) return E_Pointer; *out = uint32_t(entries_.size()); return S_Ok; }
    HResult HasKey(HString key, bool* out) { if (!out) return E_Pointer; *out = find(key) != nullptr; return S_Ok; }
    HResult Split(void** first, void** second) { if (!first || !second) return E_Pointer; *first = *second = nullptr; return S_Ok; }       // null: too small to be worth it
    HResult First(void** out);
private:
    const GuestRef* find(HString key) const;
    const MapKind kind_;
    const Entries entries_;
};

// Each element of a collection of the title. `iid`: its IIterable<T>, which the object may have next to others. The visitor gets the element and its reference.
template <class T> HResult each(X64Context& c, void* object, const Guid& iid, const std::function<HResult(T)>& visit) {
    void *iterable = nullptr, *first = nullptr;
    if (!object) return E_Pointer;
    if (const HResult r = query_interface(c, object, iid, &iterable); r < 0) return r;
    const GuestRef kept = GuestRef::take(iterable);
    if (const HResult r = call_method<HResult>(c, iterable, 6, &first); r < 0) return r;
    const GuestRef iterator = GuestRef::take(first);
    bool more = false;
    if (const HResult r = call_method<HResult>(c, first, 7, &more); r < 0) return r;
    while (more) {
        T item{};
        if (const HResult r = call_method<HResult>(c, first, 6, &item); r < 0) return r;
        if (const HResult r = visit(item); r < 0) return r;
        if (const HResult r = call_method<HResult>(c, first, 8, &more); r < 0) return r;
    }
    return S_Ok;
}

}  // namespace nue::legacy::xone
