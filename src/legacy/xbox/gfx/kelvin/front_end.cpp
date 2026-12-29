#include "kelvin/front_end.hpp"

#include <atomic>
#include <cstdio>

namespace nue::legacy::xbox::gfx {

void FrontEnd::reset() {
    const auto program = state_.program_version + 1, constants = state_.constants_version + 1;
    state_ = KelvinState();
    state_.program_version = program;                               // whoever kept something for a version must not find that version again
    state_.constants_version = constants;
    batch_ = Batch();
    fill_ = Fill::None;
    open_ = false;
    program_load_ = constant_load_ = 0;
    bound_ = {};
}

// ---- memory objects

KelvinState::Dma& FrontEnd::memory_of(uint32_t slot) {
    switch (kDmaNotify + 4 * slot) {
        case kDmaNotify: return state_.notify;
        case kDmaTextureA: return state_.texture_a;
        case kDmaTextureB: return state_.texture_b;
        case kDmaState: return state_.state;
        case kDmaColor: return state_.color;
        case kDmaZeta: return state_.zeta;
        case kDmaVertexA: return state_.vertex_a;
        case kDmaVertexB: return state_.vertex_b;
        case kDmaSemaphore: return state_.semaphore;
        case kDmaReport: return state_.report;
        default: return unused_;
    }
}

void FrontEnd::bind_memory(uint32_t method, uint32_t handle) {
    const uint32_t slot = (method - kDmaNotify) / 4;
    bound_[slot] = {true, links_.find_object(handle)};
    memory_of(slot) = links_.memory_object(bound_[slot].instance);
}

// The chip looks at the object when it uses it. A game may write the object's words anew without binding it again, so the resolved form follows instance memory.
void FrontEnd::refresh_memory() {
    const uint32_t version = links_.instance_version();
    if (version == seen_version_) return;
    seen_version_ = version;
    for (uint32_t slot = 0; slot < kMemoryObjects; ++slot)
        if (bound_[slot].set && bound_[slot].instance != kNoObject) memory_of(slot) = links_.memory_object(bound_[slot].instance);
}

void FrontEnd::default_memory(KelvinState::Dma all) {
    for (uint32_t slot = 0; slot < kMemoryObjects; ++slot) if (!bound_[slot].set) memory_of(slot) = all;
}

// ---- vertex engine memory

void FrontEnd::set_constant(uint32_t row, uint32_t component, uint32_t bits) {
    if (row >= state_.constants.size()) return links_.say_once("a constant beyond row 191 was written");
    std::memcpy(&state_.constants[row][component], &bits, 4);
    ++state_.constants_version;
    if (const uint32_t method = method_of_constant(row, component)) state_.registers[method / 4] = bits;
}

void FrontEnd::set_program_word(uint32_t slot, uint32_t word, uint32_t value) {
    if (slot >= state_.program.size()) return links_.say_once("a vertex program beyond slot 135 was written");
    state_.program[slot][word] = value;
    ++state_.program_version;
}

// ---- fences and queries

void FrontEnd::release_semaphore(uint32_t value) {
    const uint32_t offset = state_.get(kSemaphoreOffset);
    // The offset of a game that never set one can be anything: a store outside the object is a protection error on the console and goes nowhere.
    if (offset > state_.semaphore.limit) return links_.say_once("a semaphore outside its memory object was released");
    links_.draws().finish();
    std::atomic_thread_fence(std::memory_order_release);            // who sees the value also sees the picture
    links_.memory().write32(state_.semaphore.base + offset, value);
}

void FrontEnd::get_report(uint32_t value) {
    if (value >> 24 != 1) links_.say_once("a report of another type than 1 (passing pixels) was asked for");
    const uint32_t offset = value & 0x00FFFFFF;
    if (offset > state_.report.limit) return links_.say_once("a report outside its memory object was asked for");
    links_.draws().report(state_.report.base + offset);
}

// ---- the methods

void FrontEnd::method(uint32_t method, uint32_t value) {
    if (method >= kMethodEnd) return links_.unknown_method(method);
    state_.registers[method / 4] = value;
    switch (method_kind(method)) {
        case MethodKind::State: return;
        case MethodKind::InlineArray: return inline_word(value);
        case MethodKind::VertexData: return vertex_data(method, value);
        case MethodKind::Elements16: element(value & 0xFFFF); return element(value >> 16);
        case MethodKind::Element32: return element(value);
        case MethodKind::DrawArrays: return draw_arrays(value);
        case MethodKind::BeginEnd: return begin_end(value);
        case MethodKind::ConstantData: {
            // Four words are one row, whichever of the 32 methods they come through; the row advances behind the fourth.
            const uint32_t component = (method - kConstantData) / 4 % 4;
            set_constant(constant_load_, component, value);
            if (component == 3 && constant_load_ < state_.constants.size()) ++constant_load_;
            return;
        }
        case MethodKind::ProgramData: {
            const uint32_t word = (method - kProgramData) / 4 % 4;
            set_program_word(program_load_, word, value);
            if (word == 3 && program_load_ < state_.program.size()) ++program_load_;
            return;
        }
        case MethodKind::ConstantLoad: constant_load_ = value; return;
        case MethodKind::ProgramLoad: program_load_ = value; return;
        case MethodKind::ProgramRun: return run_program(value);
        case MethodKind::Mirrored: {
            const int at = constant_of_method(method);
            std::memcpy(&state_.constants[size_t(at) / 4][size_t(at) % 4], &value, 4);
            ++state_.constants_version;
            return;
        }
        case MethodKind::Dma: return bind_memory(method, value);
        case MethodKind::Clear: refresh_memory(); mark_drawn(); return links_.draws().clear(state_, value);
        case MethodKind::ClearValue: return links_.clear_value(method, value);
        case MethodKind::Nop: if (value) links_.software_interrupt(method, value); return;
        case MethodKind::WaitIdle: return;                          // everything before it has been given to the renderer already: nothing runs beside this
        case MethodKind::FlipCounter: return links_.flip_counter(method, value);
        case MethodKind::FlipIncrement: return links_.flip_increment();
        case MethodKind::FlipStall: return links_.flip_stall();
        case MethodKind::SemaphoreRelease: refresh_memory(); return release_semaphore(value);
        case MethodKind::ReportClear: return links_.draws().reset_pixel_count();
        case MethodKind::ReportGet: refresh_memory(); return get_report(value);
        case MethodKind::Unknown: return links_.unknown_method(method);
    }
}

}  // namespace nue::legacy::xbox::gfx
