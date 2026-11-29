#pragma once

#include "guest_thread.hpp"

#include <cstdint>

namespace switchruntime {

// Runtime-visible reasons for leaving guest execution. These are records only;
// this layer does not install signal handlers or execute guest instructions.
enum class GuestExitKind : std::uint8_t {
    None,
    Yield,
    GuestExit,
    ServiceCall,
    SynchronousFault,
    AsynchronousSignal,
    InvalidState
};

enum class GuestExecutionPhase : std::uint8_t {
    Idle,
    Prepared,
    Running,
    Suspended,
    Exited,
    Faulted
};

struct GuestExitRecord final {
    GuestExitKind kind = GuestExitKind::None;
    std::uint32_t signal_number = 0;
    std::uint32_t signal_code = 0;
    std::uint64_t guest_pc = 0;
    std::uint64_t fault_address = 0;
    std::uint64_t service_number = 0;
    std::int64_t result = 0;
};

// Small, deterministic lifecycle protocol for a future native backend.
// It deliberately separates "prepared" from "running": changing this state
// never transfers control or changes TPIDR_EL0.
class GuestExecutionState final {
public:
    GuestExecutionPhase phase() const noexcept { return phase_; }
    const GuestExitRecord& exit_record() const noexcept { return exit_; }

    bool prepare(const GuestThread& thread) noexcept {
        if (phase_ != GuestExecutionPhase::Idle ||
            !thread.initialized() ||
            thread.context().state != GuestThreadState::Runnable ||
            thread.context().pc == 0 || (thread.context().pc & 3U) != 0 ||
            thread.context().sp == 0 || (thread.context().sp & 15U) != 0 ||
            thread.context().guest_tp == 0)
            return false;
        exit_ = {};
        phase_ = GuestExecutionPhase::Prepared;
        return true;
    }

    bool enter() noexcept {
        if (phase_ != GuestExecutionPhase::Prepared) return false;
        phase_ = GuestExecutionPhase::Running;
        return true;
    }

    bool suspend(const GuestExitRecord& record) noexcept {
        if (phase_ != GuestExecutionPhase::Running ||
            (record.kind != GuestExitKind::Yield &&
             record.kind != GuestExitKind::ServiceCall &&
             record.kind != GuestExitKind::AsynchronousSignal))
            return false;
        exit_ = record;
        phase_ = GuestExecutionPhase::Suspended;
        return true;
    }

    bool resume() noexcept {
        if (phase_ != GuestExecutionPhase::Suspended) return false;
        exit_ = {};
        phase_ = GuestExecutionPhase::Prepared;
        return true;
    }

    bool finish(const GuestExitRecord& record) noexcept {
        if ((phase_ != GuestExecutionPhase::Running &&
             phase_ != GuestExecutionPhase::Suspended) ||
            record.kind != GuestExitKind::GuestExit)
            return false;
        exit_ = record;
        phase_ = GuestExecutionPhase::Exited;
        return true;
    }

    bool fault(const GuestExitRecord& record) noexcept {
        if (phase_ != GuestExecutionPhase::Running ||
            (record.kind != GuestExitKind::SynchronousFault &&
             record.kind != GuestExitKind::InvalidState))
            return false;
        exit_ = record;
        phase_ = GuestExecutionPhase::Faulted;
        return true;
    }

    bool reset() noexcept {
        if (phase_ != GuestExecutionPhase::Exited &&
            phase_ != GuestExecutionPhase::Faulted)
            return false;
        exit_ = {};
        phase_ = GuestExecutionPhase::Idle;
        return true;
    }

private:
    GuestExecutionPhase phase_ = GuestExecutionPhase::Idle;
    GuestExitRecord exit_{};
};

} // namespace switchruntime
