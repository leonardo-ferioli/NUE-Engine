// A Direct3D 9 device on a worker thread, like DXVK's command-stream thread: the game thread only records its Direct3D 9 calls into a queue, and one
// worker thread replays them on the real device (the layer, the bgfx adapter, and in nue_d3d9_gfx the nue_gfx lifecycle), so that every bgfx call
// comes from one thread and the game thread keeps only the recording. Portable (Windows, Linux, Android, Apple); the 32-bit dll keeps its own copy
// (dll/threaded.cpp, Windows only).
//
// What has to be answered at once is answered on the game thread without waiting, or the queue is drained first ("synchronous"):
//  - ids: resources get an id of the queue (a proxy) at once; the worker maps it to the layer's id when it creates the object. A creation the layer
//    refuses later leaves the proxy pointing at nothing (logged); formats are checked on the game thread so that an unknown format still fails at once.
//  - buffer locks: a lock returns memory of the queue's side (a copy of the buffer kept here, or a fresh block); unlock sends the written range to the
//    worker. A lock that must show what the buffer holds (no DISCARD, the buffer already has data, no copy kept yet) drains the queue once and keeps
//    a copy from then on (up to a memory budget).
//  - texture locks: a level that has no data yet, or a DISCARD lock, gets a fresh block here; a level that has data is read once from the worker
//    (after the queue is drained) into a copy kept here, and later locks are served from that copy; unlock sends the locked part. Over the budget, or
//    for automatic mipmaps, the level is locked on the worker and the game writes into the layer's own staging (the worker does not touch a locked level).
//  - Get* of shader constants, Reset, back buffer and depth surfaces, the audit, read-backs, the texture report and the release of the device.
// Back-pressure: Present waits until the worker has finished the previous frame (the game runs at most one frame ahead).
// Device state: Present answers with the status of the last frame the worker finished; TestCooperativeLevel answers OK without waiting while the
// worker's last answer was OK, and asks the worker (after the queue is drained) otherwise, so that a lost device is followed while the game polls it.
// On Windows the game thread still handles the messages sent to its windows while it waits: DXGI may send them from the worker and wait for the answer.
#pragma once
#include "nue/bgfx_gpu.hpp"
#include "nue/d3d9_layer.hpp"
#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace nue::d3d9 {

// All worker devices of the process: for logs and the timeline.
struct WorkerCounters { std::atomic<uint64_t> busy_us{0}, waits{0}, wait_us{0}, buffer_copies{0}, texture_reads{0}; };
WorkerCounters& worker_counters();

class WorkerLayer final : public Layer {
public:
    // copy_budget_bytes: memory for the copies of buffers and texture levels the game locks again (served without waiting for the worker)
    WorkerLayer(uint64_t copy_budget_bytes, void (*log)(const char*));
    ~WorkerLayer() override;
    // the real device and adapter, made on the worker (inside sync); from then on only the worker touches them. gpu may be null (another Gpu)
    void attach(Layer* layer, gpu::BgfxGpu* gpu) { real_ = layer; gpu_ = gpu; }
    void sync(const std::function<void()>& fn);     // runs fn on the worker once everything queued before it has run, and waits
    void post(std::function<void()> fn);            // runs fn on the worker in order, without waiting
    void stop();                                    // drains the queue and ends the worker
    gpu::BgfxStats gpu_stats() const;               // the adapter's counters as of the last frame the worker finished
    uint64_t worker_busy_us() const { return busy_us_.load(std::memory_order_relaxed); }

    // ---- Layer
    const LayerStats& stats() const override;
    void flush() override;
    void gpu_objects_lost() override;   // on the worker, which owns the adapter
    std::string report() const override;
    std::string audit() const override;
    void request_texture_report() override;
    std::string take_texture_report() override;
    void set_mark_missing_textures(bool on) override;
    bool mark_missing_textures() const override { return mark_missing_; }
    void reset_profile() override;
    std::string profile_report() const override;
    std::string recent_draws() const override;

    // ---- Device
    Status reset(const DeviceParams&) override;
    Status test_cooperative_level() override;
    Status present() override;
    Result<TextureId> create_texture(uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool) override;
    Result<TextureId> create_cube_texture(uint32_t edge, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool) override;
    Result<BufferId> create_vertex_buffer(uint32_t bytes, uint32_t usage, uint32_t fvf, uint32_t pool) override;
    Result<BufferId> create_index_buffer(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool) override;
    Result<SurfaceId> create_render_target(uint32_t width, uint32_t height, uint32_t format, uint32_t multisample, bool lockable) override;
    Result<SurfaceId> create_depth_stencil(uint32_t width, uint32_t height, uint32_t format, uint32_t multisample) override;
    Result<DeclarationId> create_vertex_declaration(std::span<const uint8_t> elements) override;
    Result<ShaderId> create_vertex_shader(std::span<const uint32_t> bytecode) override;
    Result<ShaderId> create_pixel_shader(std::span<const uint32_t> bytecode) override;
    void destroy(TextureId) override;
    void destroy(BufferId) override;
    void destroy(SurfaceId) override;
    void destroy(DeclarationId) override;
    void destroy(ShaderId) override;
    void destroy(StateBlockId) override;
    Result<LockedRegion> lock_buffer(BufferId, uint32_t offset, uint32_t bytes, uint32_t flags) override;
    Status unlock_buffer(BufferId) override;
    Result<LockedRegion> lock_texture(TextureId, uint32_t level, uint32_t face, const int32_t* rect4, uint32_t flags) override;
    Status unlock_texture(TextureId, uint32_t level, uint32_t face) override;
    Result<SurfaceId> texture_surface(TextureId, uint32_t level, uint32_t face) override;
    Result<SurfaceId> back_buffer(uint32_t swap_chain, uint32_t index) override;
    SurfaceId auto_depth_stencil() override;
    Status stretch_rect(SurfaceId from, const int32_t* from_rect4, SurfaceId to, const int32_t* to_rect4, uint32_t filter) override;
    Status update_texture(TextureId source, TextureId destination) override;
    void set_render_state(uint32_t state, uint32_t value) override;
    void set_sampler_state(uint32_t sampler, uint32_t type, uint32_t value) override;
    void set_texture_stage_state(uint32_t stage, uint32_t type, uint32_t value) override;
    void set_transform(uint32_t type, const float* matrix16) override;
    void light_enable(uint32_t index, bool enable) override;
    void set_light(uint32_t index, const LightDesc&) override;
    void set_material(const MaterialDesc&) override;
    bool get_shader_constants_f(bool pixel, uint32_t start, Float4* out, uint32_t count) const override;
    bool get_shader_constants_i(bool pixel, uint32_t start, Int4* out, uint32_t count) const override;
    bool get_shader_constants_b(bool pixel, uint32_t start, uint32_t* out, uint32_t count) const override;
    void set_viewport(const uint32_t* x_y_w_h, float min_z, float max_z) override;
    void set_texture(uint32_t sampler, TextureId) override;
    void set_render_target(uint32_t index, SurfaceId) override;
    void set_depth_stencil(SurfaceId) override;
    void set_vertex_declaration(DeclarationId) override;
    void set_fvf(uint32_t) override;
    void set_vertex_shader(ShaderId) override;
    void set_pixel_shader(ShaderId) override;
    void set_vertex_shader_constants_f(uint32_t start, std::span<const Float4>) override;
    void set_pixel_shader_constants_f(uint32_t start, std::span<const Float4>) override;
    void set_vertex_shader_constants_i(uint32_t start, std::span<const Int4>) override;
    void set_pixel_shader_constants_i(uint32_t start, std::span<const Int4>) override;
    void set_vertex_shader_constants_b(uint32_t start, std::span<const uint32_t>) override;
    void set_pixel_shader_constants_b(uint32_t start, std::span<const uint32_t>) override;
    void set_stream_source(uint32_t stream, BufferId, uint32_t offset, uint32_t stride) override;
    void set_indices(BufferId) override;
    StateBlockId begin_state_block() override;
    void end_state_block(StateBlockId) override;
    void apply(StateBlockId) override;
    void begin_scene() override {}
    void end_scene() override {}
    void clear(std::span<const int32_t> rects4, uint32_t flags, uint32_t argb, float z, uint32_t stencil) override;
    void draw_indexed(uint32_t primitive, int32_t base_vertex, uint32_t min_vertex, uint32_t vertex_count, uint32_t start_index, uint32_t primitive_count) override;
    void draw_up(uint32_t primitive, uint32_t primitive_count, Bytes vertices, uint32_t stride) override;

    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
    Layer* real_ = nullptr;
    gpu::BgfxGpu* gpu_ = nullptr;
    bool mark_missing_ = false;
    std::atomic<uint64_t> busy_us_{0};
    mutable LayerStats stats_view_;
    void (*log_)(const char*) = nullptr;
    friend struct Impl;
};

}  // namespace nue::d3d9
