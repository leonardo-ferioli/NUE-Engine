// Whom the port gave, if anybody.
#include "nue_legacy/host_sockets/tls.hpp"

#include <atomic>

namespace nue::legacy::host_sockets {

static std::atomic<TlsProvider*> g_provider{nullptr};

void set_tls_provider(TlsProvider* provider) { g_provider = provider; }
TlsProvider* tls_provider() { return g_provider; }

}  // namespace nue::legacy::host_sockets
