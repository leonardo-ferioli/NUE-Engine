// Shared native state of the Android backend: snapshots pushed by Java, the event queue, the JVM handle.
#pragma once
#include <android/log.h>
#include <jni.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <limits>
#include <mutex>
#include <string>
#include <vector>

#include "audio_policy.hpp"
#include "event_queue.hpp"
#include "gpu_caps.hpp"
#include "import_engine.hpp"
#include "input_classify.hpp"
#include "keyboard_registry.hpp"
#include "lifecycle_model.hpp"
#include "memory_budget.hpp"
#include "nue_android.h"
#include "thermal_policy.hpp"

#define NUE_LOG_TAG "NUE"
#define NLOGI(...) __android_log_print(ANDROID_LOG_INFO, NUE_LOG_TAG, __VA_ARGS__)
#define NLOGW(...) __android_log_print(ANDROID_LOG_WARN, NUE_LOG_TAG, __VA_ARGS__)
#define NLOGE(...) __android_log_print(ANDROID_LOG_ERROR, NUE_LOG_TAG, __VA_ARGS__)

namespace nue::android::native {

inline int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Java methods of org.nue.engine.NueBridge that native code calls (all static).
struct BridgeMethods {
    jmethodID getSurface = nullptr;           // ()Landroid/view/Surface;
    jmethodID setFrameRate = nullptr;         // (F)V
    jmethodID setKeepScreenOn = nullptr;      // (Z)V
    jmethodID setImmersive = nullptr;         // (Z)V
    jmethodID setPreferredRefresh = nullptr;  // (F)V
    jmethodID setGameState = nullptr;         // (ZI)V
    jmethodID setSustained = nullptr;         // (Z)V
    jmethodID audioFocus = nullptr;           // (I)V
    jmethodID vibrate = nullptr;              // (II)V
    jmethodID hasVibrator = nullptr;          // ()Z
    jmethodID pickFolder = nullptr;           // ()V
    jmethodID importStart = nullptr;          // (Ljava/lang/String;Z)Z
    jmethodID importCancel = nullptr;         // ()V
    jmethodID openImportFd = nullptr;         // (I)I
    jmethodID enableRotation = nullptr;       // (Z)V
    jmethodID rotationAvailable = nullptr;    // ()Z
    jmethodID treeOpen = nullptr;             // (Ljava/lang/String;)I   enumerate a document tree, returns the file count
    jmethodID treePath = nullptr;             // (I)Ljava/lang/String;
    jmethodID treeSize = nullptr;             // (I)J
    jmethodID treeFd = nullptr;               // (I)I   detached fd of entry i
    jmethodID treeClose = nullptr;            // ()V
};

struct State {
    JavaVM* vm = nullptr;
    jclass bridge = nullptr; // global reference to org.nue.engine.NueBridge
    BridgeMethods m;

    EventQueue events;

    // Surface release handshake: the UI thread waits (bounded) until the engine destroyed its swapchain.
    std::mutex ack_mu;
    std::condition_variable ack_cv;
    bool ack_pending = false;
    std::atomic<int64_t> last_poll_ms{-1000000}; // engine liveness: last nue_android_poll_event call

    std::mutex mu; // guards everything below
    NueAndroidDeviceInfo device{};
    NueAndroidDisplayInfo display{};
    NueAndroidStoragePaths storage{};
    AudioProps audio_props;
    int audio_device_type = 0;
    AudioRoute audio_route = AudioRoute::Unknown;
    bool audio_route_slow = false;
    SystemMemory mem;
    MemPressure pressure = MemPressure::None;
    BudgetConfig budget_cfg;
    uint64_t memory_cap = 0; // 0 = BudgetConfig default

    ThermalGovernor thermal;
    int thermal_status = -1;
    float thermal_headroom = std::numeric_limits<float>::quiet_NaN();
    int power_save = 0;
    int game_mode = 0;
    int sustained_supported = 0;
    int battery_percent = -1;
    int charging = 0;

    LifecycleModel life;
    LastInputTracker last_input;
    KeyboardRegistry keyboards; // physical alphabetic keyboards attached (SDL3 knows none on Android)
    AudioFocusModel audio_focus;
    int target_fps = 60;

    // GPU probe result (written by the probe thread under mu)
    NueAndroidGpuInfo gpu{};
    std::atomic<bool> gpu_started{false};

    // game rotation vector (written by the sensor callback thread)
    float rotation[4] = {0, 0, 0, 1};
    int64_t rotation_ts = 0;

    // native window cache (see nue_android_get_native_window)
    void* native_window = nullptr;

    // import
    std::atomic<bool> import_cancel{false};
    std::atomic<bool> import_running{false};
    std::string picked_uri;      // last folder returned by the document picker (guarded by mu)
    int import_last_code = 0;
    char import_last_text[200] = "";
};

State& state();

// Attaches the calling thread to the JVM for the lifetime of the object when it is not already attached.
class JniEnv {
public:
    JniEnv();
    ~JniEnv();
    JNIEnv* get() const { return env_; }
    explicit operator bool() const { return env_ != nullptr; }
    JNIEnv* operator->() const { return env_; }

private:
    JNIEnv* env_ = nullptr;
    bool attached_ = false;
};

// Pushes the events a lifecycle transition produced.
void push_life_actions(const std::vector<LifeAction>& actions);

// JNI registration, called from JNI_OnLoad.
bool register_natives(JNIEnv* env);

// Implemented in android_adpf.cpp / android_gpu_probe.cpp / android_import.cpp / android_crash.cpp.
void adpf_shutdown();
void ensure_bridge(JNIEnv* env, jclass cls);
int adpf_available();
void run_gpu_probe(); // blocking, called on the probe thread
int import_run_from_java(JNIEnv* env, jstring dest_root, jstring manifest_text, jobjectArray paths, jlongArray sizes, jboolean fsync_files);
int import_run_from_directory(const std::string& dir, const std::string& dest_root, const std::string& manifest_text, bool fsync_files);

// Crash handler (android_crash.cpp). The hooks run inside the signal handler: async-signal-safe code only.
struct CrashHooks {
    const char* (*begin)(int sig, uint64_t fault_addr, uint64_t fault_pc, void* user) = nullptr; // returns the report directory or null
    bool (*end)(int sig, uint64_t fault_addr, uint64_t fault_pc, const char* dir, void* user) = nullptr;
    void* user = nullptr;
};
bool crash_install(const CrashHooks& hooks, const char* app_version);
void crash_uninstall();
bool crash_convert_dir(const std::string& dir);
void crash_convert_tree(const std::string& root);
bool crash_write_stack_text(const std::string& directory);

// ADPF sessions (android_adpf.cpp)
struct HintSession;
HintSession* adpf_create(const int32_t* tids, size_t count, int64_t target_ns);
void adpf_update(HintSession* s, int64_t target_ns);
void adpf_report(HintSession* s, int64_t actual_ns);
void adpf_destroy(HintSession* s);

} // namespace nue::android::native
