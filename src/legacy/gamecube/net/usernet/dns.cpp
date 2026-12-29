#include "usernet/dns.hpp"
#include "usernet/datagram.hpp"

#include <algorithm>
#include <utility>

namespace nue::legacy::gamecube::usernet {
namespace {
constexpr size_t kHeader = 12, kMostAsked = 32, kMostAddresses = 8;
constexpr uint32_t kSeconds = 60;                            // how long the guest may remember an answer
enum Result : uint8_t { kGood = 0, kFormat = 1, kServerFailed = 2, kNoSuchName = 3, kNotImplemented = 4 };
enum : uint32_t { kA = 1, kAaaa = 28, kAny = 255, kInternet = 1 };

// The name at `at`, as "a.b.c". Returns where it ends; 0: it is none.
size_t read_name(View query, size_t at, std::string& name) {
    while (at < query.size()) {
        const size_t length = query[at++];
        if (!length) return name.empty() || name.size() > 253 ? 0 : at;
        if (length > 63 || length > query.size() - at) return 0;
        if (!name.empty()) name += '.';
        for (const uint8_t c : query.subspan(at, length)) {
            if (c <= ' ' || c >= 0x7F || c == '.') return 0;
            name += char(c);
        }
        at += length;
    }
    return 0;
}
}  // namespace

void Dns::from_guest(uint16_t port, View query) {
    if (query.size() < kHeader || query[2] & 0x80) return;   // not a question
    if (query[2] >> 3 & 0x0F) return answer(port, query.first(kHeader), kNotImplemented, {});
    std::string name;
    const size_t end = get16(&query[4]) == 1 ? read_name(query, kHeader, name) : 0;
    if (!end || query.size() - end < 4) return answer(port, query.first(kHeader), kFormat, {});
    const uint32_t type = get16(&query[end]), kind = get16(&query[end + 2]);
    const View question = query.first(end + 4);
    if (kind != kInternet || (type != kA && type != kAny && type != kAaaa)) {
        if (link_.seen().first(kSeenDns | type)) GAMECUBE_NET_LOG(NUE_LOG_WARN, "network: the game asks the name server for a record of type %u, which it does not have", unsigned(type));
        return answer(port, question, kNotImplemented, {});
    }
    if (type == kAaaa) return answer(port, question, kGood, {});             // the name may well be there, but not with such an address
    for (const Asked& a : asked_) if (a.port == port && std::equal(a.question.begin(), a.question.end(), question.begin(), question.end())) return;      // it is impatient
    if (asked_.size() == kMostAsked) asked_.pop_front();
    Asked a;
    a.port = port;
    a.question.assign(question.begin(), question.end());
    a.lookup = host_sockets::look_up(name, link_.place().reach);
    asked_.push_back(std::move(a));
    pump();
}

void Dns::pump() {
    for (auto a = asked_.begin(); a != asked_.end();) {
        if (a->lookup && !a->lookup->done()) { ++a; continue; }
        answer(*a);
        a = asked_.erase(a);
    }
}

void Dns::answer(const Asked& asked) {
    using host_sockets::Error;
    std::vector<uint32_t> addresses;
    Error e = Error::Unknown;
    if (asked.lookup) {
        const host_sockets::Resolved& r = asked.lookup->result();
        e = r.error;
        for (const Address& a : r.addresses) if (!a.v6 && addresses.size() < kMostAddresses) addresses.push_back(link_.place().inside(a));
    }
    answer(asked.port, asked.question, e == Error::None ? kGood : e == Error::NameNotFound ? kNoSuchName : kServerFailed, addresses);
}

void Dns::answer(uint16_t port, View question, uint8_t result, std::span<const uint32_t> addresses) {
    Bytes m(question.begin(), question.end());
    m[2] = uint8_t(0x80 | (question[2] & 0x79));             // an answer to that kind of question; the wish to be asked further goes back
    m[3] = uint8_t(0x80 | result);
    set16(&m[4], question.size() > kHeader ? 1 : 0);
    set16(&m[6], uint32_t(addresses.size()));
    set32(&m[8], 0);
    for (const uint32_t a : addresses) {
        put16(m, 0xC000 | kHeader);                          // the name: the one of the question
        put16(m, kA);
        put16(m, kInternet);
        put32(m, kSeconds);
        put16(m, 4);
        put32(m, a);
    }
    send_datagram(link_, link_.place().gateway, kDnsPort, link_.guest(), port, m);
}

}  // namespace nue::legacy::gamecube::usernet
