#include "xone/session.hpp"
#include "nue/nue.h"
#include "xone/context.hpp"
#include "xone/device.hpp"
#include "xone/exports.hpp"
#include <memory>

namespace nue::d3d11x::xone {

static std::unique_ptr<Session> g_session;
static thread_local std::string t_reason;

void say(const std::string& text) {
    if (g_session && g_session->host.log) g_session->host.log(text);
    else NUE_LOGI("d3d11x", "%s", text.c_str());
}
static void note(const std::string& text) { t_reason = text; say(text); }

Session::Session(const HostDesc& h) : host(h), gpu(*h.gpu, note), device(gpu, {note}) { gpu.set_hold_memory(h.hold_memory); }
Session::~Session() { delete immediate; delete device_object; }

void Session::pace(uint32_t interval) {
    const int64_t now = nue_time_ns(), due = host.refresh && interval ? last_present_ + int64_t(interval) * 1000000000 / host.refresh : 0;
    if (due > now) nue_sleep_until_ns(due, NUE_SLEEP_PRECISE);
    last_present_ = std::max(now, due);     // a late frame does not make the next one come early
}

Session* session() { return g_session.get(); }
Session& live() { if (!g_session) abi::fatal("legacy_d3d11x: nobody called nue::d3d11x::xone::install()"); return *g_session; }

void refused(const char* method) {
    const std::string why = t_reason.empty() ? "refused" : t_reason;
    t_reason.clear();
    if (!live().host.probe) abi::fatal("legacy_d3d11x: %s: %s", method, why.c_str());
    say(std::string(method) + " failed; the title gets an object that does nothing");
}

bool install(const HostDesc& host) {
    if (!host.gpu || g_session) return false;
    g_session = std::make_unique<Session>(host);
    g_session->device_object = new DeviceObject;
    g_session->immediate = new ContextObject(g_session->device.immediate());
    add_exports();
    return true;
}
void uninstall() { g_session.reset(); }

Stats stats() {
    Stats s;
    if (!g_session) return s;
    const DeviceStats d = g_session->device.stats();
    const PlacedStats p = g_session->gpu.stats();
    s.frames = g_session->frames; s.draws = d.draws; s.dispatches = d.dispatches; s.lists = d.lists; s.rejected = d.rejected;
    s.constant_uploads = p.constant_uploads; s.texture_uploads = p.uploads; s.uploaded_bytes = p.uploaded_bytes; s.checks = p.checks;
    return s;
}

}  // namespace nue::d3d11x::xone
