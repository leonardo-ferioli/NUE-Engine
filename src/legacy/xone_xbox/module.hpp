// Each namespace's list of classes, and what the program chose.
#pragma once
#include "nue_legacy/xone_xbox/xbox.hpp"

namespace nue::legacy::xone::xbox {
extern XboxConfig g_config;
namespace system { void add_user(); void set_present(bool present); }
namespace input { void add_controller(); void user_changed(); }
namespace storage { void add_connected_storage(); }
namespace store { void add_product(); }
namespace deployment { void add_downloadable_content(); }
namespace services { void add_configuration(); }
}  // namespace nue::legacy::xone::xbox
