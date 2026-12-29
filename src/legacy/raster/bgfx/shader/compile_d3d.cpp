#include "compile_d3d.hpp"

#ifdef _WIN32
#include <windows.h>
#include <d3dcompiler.h>
#endif

namespace nue::legacy::raster::shader {

#ifdef _WIN32

namespace {

pD3DCompile compiler() {
    static const pD3DCompile found = [] {
        const HMODULE library = LoadLibraryA("d3dcompiler_47.dll");
        return library ? reinterpret_cast<pD3DCompile>(reinterpret_cast<void*>(GetProcAddress(library, "D3DCompile"))) : nullptr;
    }();
    return found;
}

struct Job {
    const std::string& text;
    const bool pixel;
    std::vector<uint8_t>& code;
    std::string& error;
    bool done = false;

    void run() {
        const pD3DCompile compile = compiler();
        if (!compile) return void(error = "there is no d3dcompiler_47.dll");
        ID3DBlob *made = nullptr, *messages = nullptr;
        // Strict about IEEE 754: without it the compiler takes every number for one, and `min` of a number and none is no longer the number.
        const HRESULT result = compile(text.data(), text.size(), "raster", nullptr, nullptr, "main", pixel ? "ps_5_0" : "vs_5_0", D3DCOMPILE_IEEE_STRICTNESS, 0, &made, &messages);
        if (SUCCEEDED(result) && made) {
            const auto* bytes = static_cast<const uint8_t*>(made->GetBufferPointer());
            code.assign(bytes, bytes + made->GetBufferSize());
            done = true;
        } else {
            error = "HLSL: " + (messages ? std::string(static_cast<const char*>(messages->GetBufferPointer()), messages->GetBufferSize()) : std::string("error ") + std::to_string(uint32_t(result)));
        }
        if (made) made->Release();
        if (messages) messages->Release();
    }
};

}  // namespace

// The compiler can need more stack than a guest's thread has, so it gets a thread with 16 MB.
bool compile_d3d(const std::string& hlsl, bool pixel, std::vector<uint8_t>& code, std::string& error) {
    Job job{hlsl, pixel, code, error};
    const HANDLE thread = CreateThread(nullptr, size_t(16) << 20, [](void* p) -> DWORD { static_cast<Job*>(p)->run(); return 0; }, &job, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!thread) {
        job.run();
        return job.done;
    }
    WaitForSingleObject(thread, INFINITE);
    CloseHandle(thread);
    return job.done;
}

#else

bool compile_d3d(const std::string&, bool, std::vector<uint8_t>&, std::string& error) {
    error = "Direct3D's byte code is made on Windows only";
    return false;
}

#endif

}  // namespace nue::legacy::raster::shader
