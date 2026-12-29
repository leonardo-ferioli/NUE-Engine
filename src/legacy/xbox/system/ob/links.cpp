// Symbolic links. The drive letters are links: the SDK's start code makes them when a title begins, with IoCreateSymbolicLink.
#include "io/files.hpp"
#include "ob/ob.hpp"

#include <algorithm>

namespace nue::legacy::xbox::system::ob {
namespace {
NtStatus NtOpenSymbolicLinkObject(X86Context& ctx, Guest<uint32_t> handle, Guest<ObjectAttributes> attributes) {
    return open_by_name(Kernel::of(ctx), attributes, ObjectType::SymbolicLink, handle);
}
// As much as fits. `length`: how much there is.
NtStatus NtQuerySymbolicLinkObject(X86Context& ctx, uint32_t handle, Guest<AnsiString> target, Guest<uint32_t> length) {
    Kernel& k = Kernel::of(ctx);
    uint32_t body = 0;
    if (const NtStatus status = k.objects.find(handle, ObjectType::SymbolicLink, body); status != kStatusSuccess) return status;
    const SymbolicLink* const link = k.objects.host<SymbolicLink>(body);
    const std::string_view text = link ? std::string_view(link->target) : std::string_view();
    AnsiString& to = *k.ptr(target);
    const size_t fits = std::min<size_t>(text.size(), to.MaximumLength);
    if (fits) std::memcpy(k.ptr<char>(to.Buffer), text.data(), fits);
    to.Length = uint16_t(fits);
    if (length) *k.ptr(length) = uint32_t(text.size());
    return fits < text.size() ? kStatusBufferTooSmall : kStatusSuccess;
}

// What a link may lead to: an object with a name, or a directory of a disk that is there. A link on the way does not count.
NtStatus good_target(Kernel& k, std::string_view target) {
    if (target.empty() || target[0] != '\\') return kStatusInvalidParameter;
    Objects::Place place;
    if (k.objects.look_up(target, false, place) != kStatusSuccess) return kStatusInvalidParameter;
    if (place.rest.empty()) return kStatusSuccess;
    if (k.objects.type(place.body) != ObjectType::Device) return kStatusInvalidParameter;
    return io::directory_there(k, place.body, place.rest);
}
NtStatus IoCreateSymbolicLink(X86Context& ctx, Guest<AnsiString> name, Guest<AnsiString> target) {
    Kernel& k = Kernel::of(ctx);
    const std::string to(k.text(target.address));
    if (const NtStatus status = good_target(k, to); status != kStatusSuccess) return status;
    uint32_t body = k.objects.create(ObjectType::SymbolicLink, sizeof(AnsiString) + 4, std::make_shared<SymbolicLink>(SymbolicLink{to})), handle = 0;
    if (!body) return kStatusInsufficientResources;
    const ObjectAttributes attributes{0, name.address, kObjectPermanent};
    const NtStatus status = k.objects.insert(body, &attributes, handle);
    if (status == kStatusSuccess) k.objects.close(handle);
    return status;
}
NtStatus IoDeleteSymbolicLink(X86Context& ctx, Guest<AnsiString> name) {
    Kernel& k = Kernel::of(ctx);
    const std::string_view path = k.text(name.address);
    if (path.empty() || path[0] != '\\') return kStatusObjectNameInvalid;
    uint32_t body = 0;
    if (const NtStatus status = k.objects.find_path(path, ObjectType::SymbolicLink, body); status != kStatusSuccess) return status;
    k.objects.make_temporary(body);
    return kStatusSuccess;
}
}  // namespace

void add_links(Exports& e) {
    NUE_XBOX_EXPORT(e, NtOpenSymbolicLinkObject);
    NUE_XBOX_EXPORT(e, NtQuerySymbolicLinkObject);
    NUE_XBOX_EXPORT(e, IoCreateSymbolicLink);
    NUE_XBOX_EXPORT(e, IoDeleteSymbolicLink);
}

}  // namespace nue::legacy::xbox::system::ob
