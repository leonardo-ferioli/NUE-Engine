// The drives, and the exports of this folder. Nothing here asks the host for a file: that waits until the title does, so a console without NUE's storage runs as long as it opens none.
#include "io/files.hpp"
#include "io/irps.hpp"
#include "io/requests.hpp"

namespace nue::legacy::xbox::system {

void add_io(Kernel& k) {
    using namespace io;
    Exports& e = k.bridge.exports();
    add_requests(k);
    add_cleanup(k);
    mount_drives(k);

    add_creation(e);
    add_sharing(e);
    add_read_write(e);
    add_scatter(e);
    add_information(e);
    add_set_information(e);
    add_listing(e);
    add_volume_information(e);
    add_control(e);
    add_cache(e);

    add_devices(e);
    add_irps(e);
    add_irp_completion(k);
    add_irp_building(e);
    add_packets(e);
}

}  // namespace nue::legacy::xbox::system
