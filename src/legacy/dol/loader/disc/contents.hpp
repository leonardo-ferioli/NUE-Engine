// The bytes of a disc, put together from memory and from files of the host. Where nothing is, a disc has zeros.
#pragma once
#include "disc/host_file.hpp"
#include "nue_legacy/dol/loader/disc.hpp"

#include <map>

namespace nue::legacy::dol::loader {

class Contents {
public:
    // What was added first stays: discs have been seen on which two entries of the table are one piece of data. The memory must live as long as this does.
    void add(uint64_t offset, std::span<const uint8_t> memory);
    void add(uint64_t offset, uint64_t size, std::string path);             // a file from its start. No path: it is missing, and reading there fails
    void grow(uint64_t size) { size_ = size > size_ ? size : size_; }       // it goes at least so far
    uint64_t size() const { return size_; }
    bool read(uint64_t offset, std::span<uint8_t> to);                      // from any thread, once everything is added
private:
    struct Piece {
        uint64_t end = 0, skip = 0;                                         // skip: how much of the source lies before it
        const uint8_t* memory = nullptr;
        std::shared_ptr<const std::string> path;
    };
    void insert(uint64_t begin, Piece piece);
    std::map<uint64_t, Piece> pieces_;                                      // by where they begin; none over another
    uint64_t size_ = 0;
    OpenFiles files_;
};

// What both kinds of disc are once they are open. boot_ and the others do not change after `contents` has them.
class AssembledDisc final : public Disc {
public:
    bool read(uint64_t offset, std::span<uint8_t> to) override { return contents.read(offset, to); }
    std::span<const uint8_t> boot() const override { return boot_; }
    std::span<const uint8_t> bi2() const override { return bi2_; }
    std::span<const uint8_t> fst() const override { return fst_; }
    std::span<const uint8_t> dol() const override { return dol_; }

    std::vector<uint8_t> boot_, bi2_, fst_, dol_;
    Contents contents;
};

}  // namespace nue::legacy::dol::loader
