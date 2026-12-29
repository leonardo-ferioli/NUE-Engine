// ping(): who may be asked, and the thread that waits for the answer.
#include "nue_legacy/host_sockets/ping.hpp"

#include "ping/echo.hpp"
#include "system/later.hpp"

#include <utility>

namespace nue::legacy::host_sockets {
namespace {
constexpr size_t kMost = 65500;                             // bytes of data that fit into one packet

class Answered final : public Ping {
public:
    explicit Answered(Echo r) : result_(std::move(r)) {}
    bool done() const override { return true; }
    const Echo& result() const override { return result_; }
    bool wait(uint32_t) override { return true; }
private:
    const Echo result_;
};
class Asked final : public Ping {
public:
    explicit Asked(std::shared_ptr<host::Later<Echo>> later) : later_(std::move(later)) {}
    ~Asked() override { later_->forget(); }
    bool done() const override { return later_->done(); }
    const Echo& result() const override { return later_->result(); }
    bool wait(uint32_t milliseconds) override { return later_->wait(milliseconds); }
private:
    const std::shared_ptr<host::Later<Echo>> later_;
};
}  // namespace

std::unique_ptr<Ping> ping(const Address& address, std::span<const uint8_t> data, uint32_t milliseconds, Reach reach, uint8_t hops) {
    Address to = address.unmapped();
    to.port = 0;
    if (!to.v6 && to.is_any()) to = Address::ipv4(0x7F000001);
    Echo now;
    now.from = to;
    if (to.v6) now.error = Error::FamilyNotSupported;
    else if (data.size() > kMost) now.error = Error::MessageSize;
    else if (to.is_loopback()) now.data.assign(data.begin(), data.end());       // it is there, or nobody would be asking
    else if (!reachable(to, reach)) now.error = Error::NetworkUnreachable;
    else if (to.is_multicast() || to.is_broadcast()) now.error = Error::Access;                // as BSD answers without SO_BROADCAST: many would reply
    else {
        auto work = [to, bytes = std::vector<uint8_t>(data.begin(), data.end()), milliseconds, hops] { return host::echo(to, bytes, milliseconds, hops); };
        return std::make_unique<Asked>(host::Later<Echo>::start(std::move(work), {}, {Error::NoBuffers, to, 0, {}}));
    }
    return std::make_unique<Answered>(std::move(now));
}

}  // namespace nue::legacy::host_sockets
