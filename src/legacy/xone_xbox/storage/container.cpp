#include "storage/container.hpp"
#include "nue_legacy/xone/winrt_buffer.hpp"

namespace nue::legacy::xone::xbox::storage {
namespace {
const MapKind& blobs_kind() { static const MapKind k = string_map("{905a0fe0-bc53-11df-8c49-001e4fc686da}", "Windows.Storage.Streams.IBuffer"); return k; }

HResult read_names(X64Context& c, void* names, const std::function<void(std::u16string)>& take) {
    static const Guid iterable = collection("string", "String").iterable;
    return each<HString>(c, names, iterable, [&](HString s) { take(std::u16string(view(s))); drop_string(s); return S_Ok; });
}
}  // namespace

Container::Container(std::u16string name) : name_(std::move(name)) {
    Interface<IContainer>::vtable = vtable_partial<Interface<IContainer>, 20, NUE_XONE_IINSPECTABLE(Container), Unseen{}, Unseen{}, &Container::SubmitUpdatesAsync, Unseen{}, &Container::GetAsync>("IConnectedStorageContainer");
}

// The title's collections and buffers are read here: they are its own, and what it does with them after the call is its business.
HResult Container::SubmitUpdatesAsync(X64Context& c, void* blobs, void* names_to_delete, void** out) {
    if (!out) return E_Pointer;
    *out = nullptr;
    auto updates = std::make_shared<std::vector<Update>>();
    if (names_to_delete) if (const HResult r = read_names(c, names_to_delete, [&](std::u16string n) { updates->push_back({std::move(n), std::nullopt}); }); r < 0) return r;
    if (blobs) {
        const HResult r = each<void*>(c, blobs, blobs_kind().pairs.iterable, [&](void* pair) -> HResult {
            const GuestRef kept = GuestRef::take(pair);
            HString key = nullptr;
            if (const HResult k = call_method<HResult>(c, pair, 6, &key); k < 0) return k;
            Update u{std::u16string(view(key)), Bytes()};
            drop_string(key);
            void* buffer = nullptr;
            if (const HResult v = call_method<HResult>(c, pair, 7, &buffer); v < 0) return v;
            const GuestRef bytes = GuestRef::take(buffer);
            if (const HResult b = read_buffer(c, buffer, *u.bytes); b < 0) return b;
            updates->push_back(std::move(u));
            return S_Ok;
        });
        if (r < 0) return r;
    }
    return start(async_action(), [name = name_, updates](Store& s) { return Outcome{code_of(s.update(name, *updates)), {}}; }, out);
}

HResult Container::GetAsync(X64Context& c, void* names, void** out) {
    if (!out) return E_Pointer;
    *out = nullptr;
    auto wanted = std::make_shared<std::vector<std::u16string>>();
    if (const HResult r = read_names(c, names, [&](std::u16string n) { wanted->push_back(std::move(n)); }); r < 0) return r;
    static const std::string signature = "pinterface({e480ce40-a338-4ada-adcf-272272e48cb9};string;{905a0fe0-bc53-11df-8c49-001e4fc686da})";
    return start(async_operation(signature, blobs_kind().name), [name = name_, wanted](Store& s) -> Outcome {
        MapView::Entries found;
        for (const std::u16string& n : *wanted) {
            if (std::any_of(found.begin(), found.end(), [&](const auto& e) { return e.first == n; })) continue;
            Bytes bytes;
            if (const Result r = s.read(name, n, bytes); r != Result::Ok) return {code_of(r), {}};
            found.emplace_back(n, GuestRef::take(make_buffer(bytes.data(), bytes.size())));
        }
        const GuestRef map = GuestRef::take(make<MapView>(blobs_kind(), std::move(found))->guest());
        return {S_Ok, [map](X64Context&, void* result) { *static_cast<void**>(result) = GuestRef(map).detach(); return S_Ok; }};
    }, out);
}

}  // namespace nue::legacy::xone::xbox::storage
