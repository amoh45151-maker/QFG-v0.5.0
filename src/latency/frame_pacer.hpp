#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace qfg {

struct PacerWaitResult {
    double requested_ms = 0.0;
    double actual_ms    = 0.0;
    double error_ms     = 0.0; // actual - requested
    bool cancelled      = false;
};

class FramePacer {
public:
    FramePacer();
    ~FramePacer();

    // Enables 1ms OS timer resolution on Windows (RAII-safe paired with end_high_precision).
    void begin_high_precision();
    void end_high_precision();

    // Waits until steady_clock reaches target_tp using OS sleep for coarse portion
    // followed by a brief sub-millisecond spin-finish for accurate frame presentation pacing.
    PacerWaitResult wait_until(std::chrono::steady_clock::time_point target_tp,
                               const std::atomic<bool>* cancel_flag = nullptr) const;

    // Convenience helper to pace a sub-frame offset in milliseconds from a reference timestamp.
    PacerWaitResult pace_offset_ms(std::chrono::steady_clock::time_point base_tp,
                                   double offset_ms,
                                   const std::atomic<bool>* cancel_flag = nullptr) const;

private:
    bool high_res_active_ = false;
};

} // namespace qfg
