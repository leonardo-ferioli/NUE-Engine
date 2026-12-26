// The saves on disk: containers of named blobs, in the folder of a profile. No title nor Windows Runtime here. Not thread safe: one queue does all the work.
//
//   <root>/<container>/index                "nue connected storage 1", the container's name, and a line per blob: its file, its size, its name
//   <root>/<container>/<number>             the bytes of a blob
//
// An update writes the new blobs in files of their own, then the index (which NUE replaces in one step), then takes away the files that no blob uses: a program that
// ends in the middle leaves the container as it was before or as it is after, never in between.
#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace nue::legacy::xone::xbox::storage {

using Bytes = std::vector<uint8_t>;
struct Update { std::u16string name; std::optional<Bytes> bytes; };           // without bytes: the blob is taken away
struct ContainerSize { std::u16string name; uint64_t bytes; };
enum class Result { Ok, NotFound, NoRoom, Failed };

class Store {
public:
    Store(std::string root, uint64_t quota) : root_(std::move(root)), quota_(quota) {}
    Result update(const std::u16string& container, const std::vector<Update>& updates);          // all of them or none
    Result read(const std::u16string& container, const std::u16string& blob, Bytes& out) const;
    Result remove(const std::u16string& container);                                              // one that is not there is Ok
    std::vector<ContainerSize> list(const std::u16string& prefix) const;                         // in order of name
    uint64_t room() const;                                                                       // bytes that are left
private:
    struct Blob { std::string file; uint64_t bytes; };
    struct Index { std::u16string name; std::map<std::u16string, Blob> blobs; uint64_t bytes() const; };
    std::string folder(const std::u16string& container) const;
    static std::optional<Index> load(const std::string& folder);
    std::vector<Index> all() const;
    const std::string root_;
    const uint64_t quota_;
};

}  // namespace nue::legacy::xone::xbox::storage
