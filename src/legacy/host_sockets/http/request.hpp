// What the exchange sends before the body.
#pragma once
#include "nue_legacy/host_sockets/http.hpp"

namespace nue::legacy::host_sockets::http {

bool write_head(const HttpRequest& request, std::string& out);      // false: a request that cannot be written without saying something else

}  // namespace nue::legacy::host_sockets::http
