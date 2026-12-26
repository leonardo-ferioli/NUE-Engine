// Service messages of the Nintendo 3DS: a command buffer of 64 words, and classes that answer the commands of one service.
//
//   class NdmU final : public Service<NdmU> {
//   public:
//       explicit NdmU(KernelServices& k) : Service(k, "ndm:u") { command(0x0006, "SuspendDaemons", &NdmU::suspend); accept(0x0008, "GetDaemonStatus", {0}); }
//       void suspend(Request& r) { daemons_ &= ~r.word(); r.done(); }
//   };
#pragma once
#include "kernel/kernel.hpp"

#include <initializer_list>
#include <map>

namespace nue::legacy::n3ds::kernel {

// One message. Parameters are read in their order, normal words first, then the descriptors; results are written in theirs.
class Request {
public:
    Request(KernelServices& kernel, Thread& caller, uint32_t* buffer) : kernel(kernel), caller(caller), buffer_(buffer), in_(1), header_(buffer[0]) {}
    uint32_t command() const { return header_ >> 16; }
    uint32_t normal_words() const { return header_ >> 6 & 63; }
    uint32_t translate_words() const { return header_ & 63; }

    // ---- parameters
    uint32_t word() { return buffer_[in_++]; }
    uint64_t wide() { const uint64_t low = word(); return low | uint64_t(word()) << 32; }
    void skip(uint32_t words) { in_ += words; }
    Handle handle(uint32_t* count = nullptr);                                               // of a handle descriptor: the first; more with word()
    uint32_t process_id();
    struct Buffer { uint32_t address = 0, bytes = 0; uint8_t* data = nullptr; };            // data null: the game gave a place that is not mapped
    Buffer static_buffer();                                                                 // what the caller sends in a static buffer descriptor
    Buffer mapped_buffer();                                                                 // a mapped buffer, to read or to write
    Buffer static_out(uint32_t id, uint32_t bytes);                                         // where the caller wants static buffer `id` of the answer

    // ---- the answer: exactly one of these, after the parameters are read
    void done(std::initializer_list<uint32_t> words = {}) { answer(kOk, words); }
    void fail(Result result) { answer(result, {}); }
    void answer(Result result, std::initializer_list<uint32_t> words);
    // `words`, then handles: moved to the title (`copy` false) or copies of ones that the service keeps.
    void answer_handles(Result result, std::initializer_list<uint32_t> words, std::initializer_list<Handle> handles, bool copy = true);
    void answer_static(Result result, std::initializer_list<uint32_t> words, uint32_t id, uint32_t address, uint32_t bytes);
    bool answered() const { return answered_; }

    KernelServices& kernel;
    Thread& caller;
private:
    uint32_t* buffer_;
    uint32_t in_, header_;
    bool answered_ = false;
};

class ServiceBase : public SessionHandler {
public:
    ServiceBase(KernelServices& kernel, std::string name) : kernel(kernel), name_(std::move(name)) {}
    void request(Thread& caller, uint32_t* command_buffer) override;                        // an unknown command: named in the log once, answered with not_implemented()
    const std::string& name() const { return name_; }
protected:
    using Function = std::function<void(Request&)>;
    void add(uint32_t command, const char* what, Function f) { commands_[command] = {what, std::move(f)}; }
    void accept(uint32_t command, const char* what, std::initializer_list<uint32_t> answer = {});                       // answered like this and nothing done: said once in the log
    void refuse(uint32_t command, const char* what, Result result);
    KernelServices& kernel;
private:
    struct Command { const char* what; Function run; };
    std::string name_;
    std::map<uint32_t, Command> commands_;
};
template <class Self> class Service : public ServiceBase {
public:
    using ServiceBase::ServiceBase;
protected:
    void command(uint32_t id, const char* what, void (Self::*f)(Request&)) { add(id, what, [this, f](Request& r) { (static_cast<Self*>(this)->*f)(r); }); }
};
inline constexpr Result kNotImplemented = 0xD900182F;                                       // what srv: services answer to a command that they do not have

// The names that srv: hands out. One maker for each; it is called for every session (a service with one state gives the same object each time).
class ServiceManager {
public:
    using Maker = std::function<std::shared_ptr<SessionHandler>()>;
    void add(std::initializer_list<const char*> names, Maker maker) { for (const char* n : names) makers_[n] = maker; }
    std::shared_ptr<SessionHandler> connect(const std::string& name) const { const auto it = makers_.find(name); return it == makers_.end() ? nullptr : it->second(); }
    bool has(const std::string& name) const { return makers_.count(name) != 0; }
private:
    std::map<std::string, Maker> makers_;
};

// Every group of services has one of these, called once before the title starts. services/all.cpp calls them all.
void add_core_services(KernelServices& kernel, ServiceManager& services);                  // services/core/: srv:, err:f, APT, cfg, ptm, ndm and those that answer "not connected"
void add_file_services(KernelServices& kernel, ServiceManager& services);                  // services/files/: fs:USER
void add_device_services(KernelServices& kernel, ServiceManager& services);                // services/devices/: gsp::Gpu, hid:USER, ir, dsp::DSP, y2r, mic, cam, nfc
void add_network_services(KernelServices& kernel, ServiceManager& services);               // services/network/: soc:U, ac:u, http, ssl, frd, nwm
void add_module_services(KernelServices& kernel, ServiceManager& services, const std::vector<const arm::A32Module*>& modules);            // ro/: ldr:ro

}  // namespace nue::legacy::n3ds::kernel
