// Media Foundation without anything to play, against the one of this Windows.
#include "dll.hpp"
#include "nue_legacy/xone/com.hpp"
#include "nue_legacy/xone_audio/audio.hpp"
using namespace both;

template <class S> void starts(Log& log) { for (const uint32_t v : {0x20070u, 0x10070u, 0x20000u, 0x70u, 0u, 0x30070u}) Line{log, "start %x: %x", v, S::template call<HResult>("MFStartup", v, 0u)}; }
template <class S> void reads(Log& log) {
    void* reader = nullptr;
    const auto read = [&](const char16_t* a) { return S::template call<HResult>("MFCreateSourceReaderFromURL", a, nullptr, &reader); };
    Line{log, "address %x, file %x, empty %x, null %x", read(u"http://127.0.0.1:9/x.mp3"), read(u"nothing.wav"), read(u""), read(nullptr)};
}
template <class S> void stops(Log& log) { for (int i = 0; i < 7; ++i) Line{log, "stop %x", S::template call<HResult>("MFShutdown")}; }

int main() {
    configure({});
    nue::legacy::xone::audio::add_audio({.silent = true});
    if (!open_library("mfplat.dll")) return 77;             // some editions of Windows do not have it
    COMPARE_DLL(starts);
    if (open_library("mfreadwrite.dll")) COMPARE_DLL(reads);
    open_library("mfplat.dll");
    COMPARE_DLL(stops);
    std::printf("%d checks, %d failures\n", nue_test::checks(), nue_test::failures());
    return nue_test::failures() != 0;
}
