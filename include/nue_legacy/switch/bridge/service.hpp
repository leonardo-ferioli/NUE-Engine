// Service messages of the Switch: the codec of a request in a thread's buffer, and classes that answer the commands of one interface.
//
//   class ISettings final : public Interface<ISettings> {
//   public:
//       explicit ISettings(Host& h) : Interface(h, "set") { command(0, "GetLanguageCode", &ISettings::language); }
//       Result language(Message& m) { m.out<uint64_t>(code_); return 0; }
//   };
#pragma once
#include "nue_legacy/switch/bridge/host.hpp"

#include <cstring>
#include <map>
#include <span>

namespace nue::legacy::nx {

// One request, decoded, and the answer that is being made. Arguments are read in the order of the interface's description, each at its natural alignment.
class Message {
public:
    template <class T> T in() {
        in_at_ = (in_at_ + alignof(T) - 1) & ~(alignof(T) - 1);
        T v{};
        if (in_at_ + sizeof(T) <= arguments.size()) std::memcpy(&v, arguments.data() + in_at_, sizeof v);
        in_at_ += sizeof(T);
        return v;
    }
    template <class T> void out(const T& v) {
        const size_t at = (results.size() + alignof(T) - 1) & ~(alignof(T) - 1);
        results.resize(at + sizeof(T));
        std::memcpy(results.data() + at, &v, sizeof v);
    }
    void out_object(std::shared_ptr<Service> object) { objects.push_back(std::move(object)); }          // a new session, or an object of the domain
    void out_copy(Handle h) { copies.push_back(h); }                                        // the service keeps its own
    void out_move(Handle h) { moves.push_back(h); }

    Host* host = nullptr;
    uint32_t command = 0, token = 0;
    uint64_t process_id = 0;
    std::span<const uint8_t> arguments;
    std::vector<Handle> in_copies, in_moves;
    std::vector<std::shared_ptr<Service>> in_objects;
    // Buffers of the title, where they are. `to_service`: A and X; `from_service`: B and C, in the order of the interface's description (auto-select ones in both).
    std::vector<std::span<const uint8_t>> to_service;
    std::vector<std::span<uint8_t>> from_service;

    std::vector<uint8_t> results;
    std::vector<Handle> copies, moves;
    std::vector<std::shared_ptr<Service>> objects;
private:
    size_t in_at_ = 0;
};

inline constexpr Result kUnknownCommand = 0x25A0B, kServiceNotRegistered = 0xE15;

class Service : public std::enable_shared_from_this<Service> {
public:
    Service(Host& host, std::string name) : host(host), name_(std::move(name)) {}
    virtual ~Service() = default;
    // An unknown command stops by name in the log once and answers kUnknownCommand: a success that did nothing hides the real problem.
    virtual Result call(Message& m);
    const std::string& name() const { return name_; }
    uint32_t pointer_buffer = 0x8000;           // what the title asks with control command 3
protected:
    using Function = std::function<Result(Message&)>;
    void add(uint32_t command, const char* what, Function f) { commands_[command] = {what, std::move(f)}; }
    void accept(uint32_t command, const char* what) { add(command, what, nullptr); }        // success with no results, nothing done: said once in the log
    Host& host;
private:
    struct Command { const char* what; Function run; };
    std::string name_;
    std::map<uint32_t, Command> commands_;
};
template <class Self> class Interface : public Service {
public:
    using Service::Service;
protected:
    void command(uint32_t id, const char* what, Result (Self::*f)(Message&)) { add(id, what, [this, f](Message& m) { return (static_cast<Self*>(this)->*f)(m); }); }
};

// A session of the title: a service, or a domain with several objects. The kernel keeps one behind each session handle and calls request() for svcSendSyncRequest.
class Session {
public:
    static std::shared_ptr<Session> create(Host& host, std::shared_ptr<Service> service);
    virtual ~Session() = default;
    // `buffer`: the 0x100 bytes at the start of the caller's thread-local region, or a buffer of the title. The answer goes to the same place. `session_handle`: makes a handle
    // in the title's table for a new session. False: the title closed the session.
    virtual bool request(std::span<uint8_t> buffer, const std::function<Handle(std::shared_ptr<Session>)>& session_handle) = 0;
};

}  // namespace nue::legacy::nx
