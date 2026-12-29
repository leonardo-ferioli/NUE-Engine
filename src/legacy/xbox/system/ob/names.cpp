// The names of objects: one tree with '\' between its parts. Directories are objects themselves; a symbolic link stands for the path it names; behind a device begins the
// path of a file, which io/ follows.
#include "ob/ob.hpp"

#include <algorithm>

namespace nue::legacy::xbox::system {
namespace {
constexpr int kMostLinks = 16;                                                  // a link that leads to itself ends somewhere
}  // namespace

std::string Objects::key(std::string_view path) {
    std::string r(path);
    for (char& c : r) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    while (r.size() > 1 && r.back() == '\\') r.pop_back();
    return r;
}

NtStatus Objects::look_up(std::string_view given, bool through_last_link, Place& place) {
    std::string path(given);
    for (int links = 0; links <= kMostLinks; ++links) {
        place = {};
        if (path.empty() || path[0] != '\\') return kStatusObjectNameInvalid;
        const auto root = names_.find("\\");
        if (root == names_.end()) return kStatusObjectPathNotFound;
        place = {root->second, "\\", {}};
        std::string there;                                                      // the path of the directory we are in; the root's is ""
        bool followed = false;
        for (size_t begin = 1; begin < path.size() && !followed;) {
            const size_t end = std::min(path.find('\\', begin), path.size());
            if (end == begin) return kStatusObjectNameInvalid;                  // two '\' in a row
            const std::string name = there + '\\' + path.substr(begin, end - begin);
            std::string rest = path.substr(end);
            const auto n = names_.find(key(name));
            if (n == names_.end()) {
                place = {0, name, rest};
                return rest.size() <= 1 ? kStatusObjectNameNotFound : kStatusObjectPathNotFound;
            }
            const ObjectType found = type(n->second);
            const SymbolicLink* const link = found == ObjectType::SymbolicLink && (!rest.empty() || through_last_link) ? host<SymbolicLink>(n->second) : nullptr;
            if (link) {
                path = link->target;
                if (!rest.empty() && !path.empty() && path.back() == '\\') path.pop_back();
                path += rest;
                followed = true;
                break;
            }
            place = {n->second, name, {}};
            if (found != ObjectType::Directory) {
                place.rest = std::move(rest);
                return kStatusSuccess;
            }
            there = name;
            begin = end + 1;
        }
        if (!followed) return kStatusSuccess;
    }
    return kStatusObjectNameNotFound;
}

NtStatus Objects::find_path(std::string_view path, ObjectType type, uint32_t& body, std::string* rest) {
    Place place;
    if (const NtStatus status = look_up(path, type != ObjectType::SymbolicLink, place); status != kStatusSuccess) return status;
    const ObjectType found = this->type(place.body);
    if (!place.rest.empty()) {
        if (found != ObjectType::Device) return kStatusObjectPathNotFound;
        if (!rest) return kStatusObjectTypeMismatch;                            // a file is there, if anything: only who opens files can say
    }
    if (type != ObjectType::Any && found != type) return kStatusObjectTypeMismatch;
    body = place.body;
    if (rest) *rest = std::move(place.rest);
    return kStatusSuccess;
}

NtStatus Objects::path_of(const ObjectAttributes& a, std::string& path, uint32_t& file) {
    file = 0;
    const std::string_view name = kernel_.text(a.ObjectName);
    if (!a.RootDirectory) {
        path = name;
        return name.empty() || name[0] != '\\' ? kStatusObjectNameInvalid : kStatusSuccess;
    }
    std::string root;
    if (a.RootDirectory == 0xFFFFFFFD) root = ob::kDosDevices;
    else if (a.RootDirectory == 0xFFFFFFFC) root = ob::kNamedObjects;
    else {
        uint32_t body = 0;
        if (const NtStatus status = find(a.RootDirectory, ObjectType::Any, body); status != kStatusSuccess) return status;
        const ObjectType found = type(body);
        if (found == ObjectType::File) file = body;
        else if (found == ObjectType::Directory) root = name_of(body);
        else return kStatusObjectTypeMismatch;
    }
    if (!name.empty() && name[0] == '\\') return kStatusObjectNameInvalid;
    if (root == "\\") root.clear();
    path = root;
    if (!name.empty()) { path += '\\'; path += name; }
    else if (!file && path.empty()) path = "\\";
    return kStatusSuccess;
}
std::string Objects::full_path(const ObjectAttributes& a) {
    std::string path;
    uint32_t file = 0;
    return path_of(a, path, file) == kStatusSuccess ? path : std::string();
}
std::string Objects::name_of(uint32_t body) const { const auto o = objects_.find(body); return o == objects_.end() ? std::string() : o->second.path; }

void Objects::attach(uint32_t body, const std::string& path, bool permanent) {
    names_[key(path)] = body;
    Object& o = objects_.at(body);
    o.path = path;
    o.permanent = permanent;
    reference(body);
}
void Objects::detach(uint32_t body) {
    Object& o = objects_.at(body);
    if (o.path.empty()) return;
    const std::string mine = key(o.path), inside = mine + '\\';
    o.path.clear();
    o.permanent = false;
    names_.erase(mine);
    if (o.type == ObjectType::Directory) {                                      // what is in it cannot be found any more
        for (auto n = names_.lower_bound(inside); n != names_.end() && n->first.starts_with(inside); n = names_.lower_bound(inside)) detach(n->second);
    }
    dereference(body);
}
void Objects::make_temporary(uint32_t body) {
    const auto o = objects_.find(body);
    if (o == objects_.end()) return;
    o->second.permanent = false;
    show(body, o->second);
    if (!o->second.handles) detach(body);
}

NtStatus Objects::insert_path(uint32_t body, std::string_view path) {
    if (path == "\\" && names_.empty()) {                                       // the tree begins
        attach(body, "\\", true);
        return kStatusSuccess;
    }
    Place place;
    const NtStatus status = look_up(path, false, place);
    if (status == kStatusSuccess) return place.rest.empty() ? kStatusObjectNameCollision : kStatusObjectPathNotFound;
    if (status == kStatusObjectNameNotFound) attach(body, place.path, true);
    return status == kStatusObjectNameNotFound ? kStatusSuccess : status;
}
NtStatus Objects::remove_path(std::string_view path) {
    Place place;
    if (const NtStatus status = look_up(path, false, place); status != kStatusSuccess) return status;
    if (!place.rest.empty()) return kStatusObjectPathNotFound;
    detach(place.body);
    return kStatusSuccess;
}

NtStatus Objects::insert(uint32_t& body, const ObjectAttributes* attributes, uint32_t& handle, uint32_t references) {
    handle = 0;
    const uint32_t ours = body;
    NtStatus status = kStatusSuccess;
    if (attributes && attributes->ObjectName) {
        std::string path;
        uint32_t file = 0;
        status = kernel_.text(attributes->ObjectName).empty() ? kStatusObjectNameInvalid : path_of(*attributes, path, file);
        if (status == kStatusSuccess && file) status = kStatusObjectTypeMismatch;
        const bool open_if = attributes->Attributes & kObjectOpenIf;
        Place place;
        if (status == kStatusSuccess) {
            status = look_up(path, open_if && type(body) != ObjectType::SymbolicLink, place);
            if (status == kStatusSuccess) status = !place.rest.empty() ? kStatusObjectPathNotFound : !open_if ? kStatusObjectNameCollision : type(place.body) == type(body) ? kStatusObjectNameExists
                                                                                                                                                                        : kStatusObjectTypeMismatch;
            else if (status == kStatusObjectNameNotFound) {
                attach(body, place.path, attributes->Attributes & kObjectPermanent);
                status = kStatusSuccess;
            }
        }
        if (status == kStatusObjectNameExists) body = place.body;
        else if (status != kStatusSuccess) { dereference(ours); return status; }
    }
    handle = open(body);
    for (; references; --references) reference(body);
    dereference(ours);
    return status;
}

}  // namespace nue::legacy::xbox::system
