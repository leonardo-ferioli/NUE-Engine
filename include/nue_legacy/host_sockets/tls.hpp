// The place where a port plugs in TLS. NUE brings none: without a provider a console's secure connection ends as one whose handshake failed, and the log says why once.
#pragma once
#include "nue_legacy/host_sockets/socket.hpp"

#include <memory>

namespace nue::legacy::host_sockets {

struct TlsOptions { std::string server_name; bool verify = true; std::vector<std::vector<uint8_t>> authorities; /* DER, added to the provider's own */ std::vector<uint8_t> certificate, key; /* of the client, DER */ };
class TlsSession {                                   // over a connected socket that outlives it. Like the socket it never waits: WouldBlock
public:
    virtual ~TlsSession() = default;
    virtual Error handshake() = 0;                   // InProgress until it is None. TlsFailed: no agreement, or a certificate that options.verify does not let pass
    virtual Error send(std::span<const uint8_t> data, size_t& sent) = 0;
    virtual Error receive(std::span<uint8_t> data, size_t& received) = 0;       // 0 bytes: the other side ended it
    virtual uint32_t verify_result() const = 0;      // 0: the certificate is good. Bits: 1 not trusted, 2 another name, 4 expired
    virtual void close() = 0;
};
class TlsProvider {
public:
    virtual ~TlsProvider() = default;
    virtual std::unique_ptr<TlsSession> connect(Socket& socket, const TlsOptions& options) = 0;      // null: these options are impossible
};
void set_tls_provider(TlsProvider* provider);        // outlives every session. null: none
TlsProvider* tls_provider();

}  // namespace nue::legacy::host_sockets
