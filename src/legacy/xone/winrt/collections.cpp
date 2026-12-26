// The parts of winrt_collections.hpp and winrt_partial.hpp that are not templates.
#include "nue_legacy/xone/winrt_collections.hpp"
#include "nue_legacy/xone/winrt_partial.hpp"

#include "nue/core.h"

#include <set>

namespace nue::legacy::xone {
static std::string generic(std::string_view iid, std::string_view arguments) { return "pinterface({" + std::string(iid) + "};" + std::string(arguments) + ")"; }
static constexpr const char* kIterable = "faa585ea-6214-4217-afda-7f46de5869b3";
static constexpr const char* kIterator = "6a79e863-4300-459a-9966-cbb660963ee1";
static constexpr const char* kVectorView = "bbe1fa4c-b0e3-4583-baef-1f1b2e483e56";
static constexpr const char* kPair = "02b51929-c1c4-4a7e-8940-0312b5c18500";
static constexpr const char* kMapView = "e480ce40-a338-4ada-adcf-272272e48cb9";

CollectionKind collection(std::string_view signature, std::string_view name) {
    return {std::string(name.empty() ? signature : name), generic_iid(generic(kVectorView, signature)), generic_iid(generic(kIterable, signature)), generic_iid(generic(kIterator, signature))};
}
MapKind string_map(std::string_view signature, std::string_view name) {
    const std::string both = "string;" + std::string(signature), names = "<String, " + std::string(name.empty() ? signature : name) + ">", pair = generic(kPair, both);
    return {"Windows.Foundation.Collections.IMapView`2" + names, generic_iid(generic(kMapView, both)), generic_iid(pair), collection(pair, "Windows.Foundation.Collections.IKeyValuePair`2" + names)};
}

KeyValuePair::KeyValuePair(const MapKind& kind, std::u16string key, GuestRef value) : iid_(kind.pair), name_(kind.pairs.name), key_(std::move(key)), value_(std::move(value)) {
    Interface<IKeyValuePair_>::vtable = vtable_named<Interface<IKeyValuePair_>, NUE_XONE_IINSPECTABLE(KeyValuePair), &KeyValuePair::get_Key, &KeyValuePair::get_Value>("IKeyValuePair");
}
void* KeyValuePair::query(const Guid& iid) {
    if (iid == kIidUnknown || iid == kIidInspectable || iid == kIidAgileObject || iid == iid_) return static_cast<Interface<IKeyValuePair_>*>(this);
    return iid == kIidWeakReferenceSource ? static_cast<Interface<IWeakReferenceSource>*>(this) : nullptr;
}

MapView::MapView(MapKind kind, Entries entries) : kind_(std::move(kind)), entries_(std::move(entries)) {
    Interface<IMapView_>::vtable = vtable_named<Interface<IMapView_>, NUE_XONE_IINSPECTABLE(MapView), &MapView::Lookup, &MapView::get_Size, &MapView::HasKey, &MapView::Split>("IMapView");
    Interface<IIterable_>::vtable = vtable_named<Interface<IIterable_>, NUE_XONE_IINSPECTABLE(MapView), &MapView::First>("IIterable");
}
void* MapView::query(const Guid& iid) {
    if (iid == kIidUnknown || iid == kIidInspectable || iid == kIidAgileObject || iid == kind_.view) return static_cast<Interface<IMapView_>*>(this);
    if (iid == kind_.pairs.iterable) return static_cast<Interface<IIterable_>*>(this);
    return iid == kIidWeakReferenceSource ? static_cast<Interface<IWeakReferenceSource>*>(this) : nullptr;
}
const GuestRef* MapView::find(HString key) const {
    const std::u16string_view wanted = view(key);
    for (const auto& e : entries_) if (e.first == wanted) return &e.second;
    return nullptr;
}
HResult MapView::Lookup(HString key, void** out) {
    if (!out) return E_Pointer;
    const GuestRef* value = find(key);
    *out = value ? ObjectItem::give(*value) : nullptr;
    return value ? S_Ok : E_Bounds;
}
HResult MapView::First(void** out) {
    if (!out) return E_Pointer;
    auto pairs = std::make_shared<std::vector<GuestRef>>();
    for (const auto& e : entries_) pairs->push_back(GuestRef::take(make<KeyValuePair>(kind_, e.first, e.second)->guest()));
    *out = make<Iterator<ObjectItem>>(kind_.pairs, std::move(pairs))->guest();
    return S_Ok;
}

void report_unseen(X64Context& c, const char* interface_name, unsigned place) {
    uint64_t caller;
    std::memcpy(&caller, reinterpret_cast<const void*>(c.r[RSP]), 8);
    static std::mutex mutex;
    static std::set<std::pair<std::pair<const char*, unsigned>, uint64_t>> told;
    { std::lock_guard lock(mutex); if (!told.insert({{interface_name, place}, caller}).second) return; }
    uint64_t base = 0;
    for (uint32_t i = 0; i < bridge::tables.image_count.load(std::memory_order_acquire); ++i)
        if (caller - bridge::tables.images[i].base < bridge::tables.images[i].size) base = bridge::tables.images[i].base;
    NUE_LOGW("xone", "%s: the title calls its place %u from +%llx, which nobody has seen used (rdx %llx r8 %llx r9 %llx)", interface_name, place, static_cast<unsigned long long>(caller - base),
             static_cast<unsigned long long>(c.r[RDX]), static_cast<unsigned long long>(c.r[R8]), static_cast<unsigned long long>(c.r[R9]));
}
}  // namespace nue::legacy::xone
