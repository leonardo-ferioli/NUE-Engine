// What a server sends, read as it comes and in whatever pieces: the head, and the body however it is framed (RFC 9112). Knows nothing of sockets.
#pragma once
#include "nue_legacy/host_sockets/http.hpp"

namespace nue::legacy::host_sockets::http {

class Answer {
public:
    static constexpr size_t kMaxHead = 65536;               // of all lines before the body, of a chunk's line, and of the trailers
    explicit Answer(bool only_head = false) : only_head_(only_head) {}       // the answer to HEAD tells of a body that does not come

    // Takes all of `data` and adds what belongs to the body. false: this is not HTTP, and nothing after it can be read.
    bool feed(std::span<const uint8_t> data, std::vector<uint8_t>& body);
    bool ended();                                           // the server closed. true: that was the end of the answer; false: something is missing
    bool has_head() const { return stage_ > Stage::Headers; }
    bool complete() const { return stage_ == Stage::Complete; }

    int status = 0;                                         // all four: once has_head()
    std::string status_line;
    HttpHeaders headers;
    int64_t length = -1;
private:
    enum class Stage : uint8_t { StatusLine, Headers, Sized, UntilClose, ChunkSize, ChunkData, ChunkEnd, Trailers, Complete };
    bool take_line();
    bool take_status();
    bool take_header();
    bool end_of_head();
    bool take_chunk_size();
    Stage stage_ = Stage::StatusLine;
    bool only_head_;
    std::string line_;
    size_t taken_ = 0;                                      // of kMaxHead
    uint64_t left_ = 0;                                     // of the body or the chunk
};

}  // namespace nue::legacy::host_sockets::http
