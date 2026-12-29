// A request on an open file, from the call to its end: what it holds, whom it tells, and in which order. The end of one that takes time comes back to the processor's thread
// (Processor::post), so nothing here needs a lock.
//
//   std::shared_ptr<Request> r;
//   if (const NtStatus status = begin(k, handle, event, apc, context, status_block, kReadBit, r); status != kStatusSuccess) return status;
//   ...
//   return answer(*r, status, information);                         // over within the call
//   return later(r, nanoseconds);                                   // or not: r->status and r->information say how it ends
#pragma once
#include "io/volume.hpp"

#include <functional>
#include <set>

namespace nue::legacy::xbox::system::io {

struct Piece { uint32_t address, bytes; };                          // of the title's memory, by the address that it gave: it may be in the second view of RAM

struct Request : std::enable_shared_from_this<Request> {
    explicit Request(Kernel& kernel) : k(kernel) {}
    Kernel& k;
    uint32_t file = 0, event = 0, thread = 0;                       // objects, each held until the end
    uint32_t apc = 0, context = 0, status_block = 0;
    OpenFile* open = nullptr;                                       // of `file`
    std::shared_ptr<Node> node;
    bool synchronous = false, done = false;
    NtStatus status = kStatusSuccess;
    uint32_t information = 0;

    // A read that the host works on
    std::vector<Piece> pieces;
    std::vector<uint8_t> bytes;                                     // not the title's memory: it may be gone when a disk is slow
    nue_io_request io = 0;
    nue_result io_result = NUE_OK;
    size_t io_bytes = 0;
    bool reading = false;
};

NtStatus begin(Kernel& k, uint32_t handle, uint32_t event, uint32_t apc, uint32_t context, uint32_t status_block, uint8_t access, std::shared_ptr<Request>& r);
NtStatus answer(Request& r, NtStatus status, uint32_t information);                         // an error is only returned; everything else is also told to whoever waits
NtStatus later(const std::shared_ptr<Request>& r, uint64_t nanoseconds);                    // kStatusPending, or how it ended when the file is a synchronous one
NtStatus read_later(const std::shared_ptr<Request>& r, uint64_t offset, uint32_t bytes);    // from r->node into r->pieces, by the host's I/O threads

void settle(Kernel& k, const Node& node);                           // the host has no read on it any more
void add_requests(Kernel& k);

// What the title says it has: every byte must be there.
bool there(Kernel& k, const std::vector<Piece>& pieces);

}  // namespace nue::legacy::xbox::system::io
