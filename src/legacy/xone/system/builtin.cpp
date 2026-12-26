// The layer's own libraries. Each part has its table; this is the only place that knows them all.
#include "nue_legacy/xone/library.hpp"

#include <mutex>

namespace nue::legacy::xone {
namespace kernel { void add_exports(); }
namespace crt { void add_exports(); }
namespace com { void add_exports(); }
namespace platform { void add_exports(); }
namespace stl { void add_exports(); }
namespace streams { void add_buffer(); }
namespace network { void add_information(); }
namespace app { void add_window(); void add_application(); void add_package(); }

void add_builtin_libraries() {
    static std::once_flag once;
    std::call_once(once, [] {
        kernel::add_exports();
        crt::add_exports();
        com::add_exports();
        platform::add_exports();
        stl::add_exports();
        app::add_window();
        app::add_application();
        app::add_package();
        streams::add_buffer();
        network::add_information();
    });
}

}  // namespace nue::legacy::xone
