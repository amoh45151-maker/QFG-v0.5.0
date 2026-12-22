#include "latency/frame_pacer.hpp"

#include <algorithm>
#include <thread>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <timeapi.h>
#endif

namespace qfg {

FramePacer::FramePacer() = default;

FramePacer::~FramePacer() {
    end_high_precision();
}

void FramePacer::begin_high_precision() {
    if (high_res_active_) return;
#ifdef _WIN32
    timeBeginPeriod(1);
#endif
    high_res_active_ = true;
}

void FramePacer::end_high_precision() {
    if (!high_res_active_) return;
#ifdef _WIN32
    timeEndPeriod(1);
#endif
    high_res_active_ = false;
}

PacerWaitResult FramePacer::wait_until(std::chrono::steady_clock::time_point target_tp,
                                       const std::atomic<bool>* cancel_flag) const {
    using clock = std::chrono::steady_clock;
    const auto start_tp = clock::now();
    PacerWaitResult res;
    res.requested_ms = std::max(0.0, std::chrono::duration<double, std::milli>(target_tp - start_tp).count());

    if (target_tp <= start_tp) {
        return res;
    }

    // Coarse OS sleep until ~1.5 ms before deadline to keep CPU usage low
    constexpr auto kSpinMargin = std::chrono::microseconds(1500);
    while (true) {
        if (cancel_flag && !cancel_flag->load(std::memory_order_relaxed)) {
            res.cancelled = true;
            break;
        }
        const auto now = clock::now();
        if (now >= target_tp) break;
        const auto remaining = target_tp - now;
        if (remaining > kSpinMargin) {
            const auto sleep_dur = std::min<std::chrono::microseconds>(
                std::chrono::duration_cast<std::chrono::microseconds>(remaining - kSpinMargin),
                std::chrono::microseconds(4000));
            if (sleep_dur.count() > 0) {
                std::this_thread::sleep_for(sleep_dur);
            }
        } else {
            // Sub-millisecond spin-yield finish for tight frame-pacing consistency
            std::this_thread::yield();
        }
    }

    const auto end_tp = clock::now();
    res.actual_ms = std::chrono::duration<double, std::milli>(end_tp - start_tp).count();
    res.error_ms  = res.actual_ms - res.requested_ms;
    return res;
}

PacerWaitResult FramePacer::pace_offset_ms(std::chrono::steady_clock::time_point base_tp,
                                           double offset_ms,
                                           const std::atomic<bool>* cancel_flag) const {
    const auto us = static_cast<int64_t>(std::max(0.0, offset_ms) * 1000.0);
    return wait_until(base_tp + std::chrono::microseconds(us), cancel_flag);
}

} // namespace qfg
