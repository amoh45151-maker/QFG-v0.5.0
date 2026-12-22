#include "latency/latency_engine.hpp"
#include <algorithm>

namespace qfg {
void LatencyEngine::configure(LatencyMode mode, double target_refresh_hz) {
    mode_ = mode; refresh_hz_ = std::clamp(target_refresh_hz, 30.0, 540.0);
}
PacingSchedule LatencyEngine::plan_frame(double native_frame_interval_ms, GenerationRatio requested_ratio,
                                         double last_processing_ms, bool dynamic_overload_guard,
                                         double max_processing_budget_ms) {
    PacingSchedule sched;
    const int mult = static_cast<int>(requested_ratio);
    native_frame_interval_ms = std::clamp(native_frame_interval_ms, 1.0, 200.0);
    switch (mode_) {
        case LatencyMode::Competitive:
            sched.target_queue_depth = 1; sched.effective_pyramid_levels = 3; sched.effective_search_radius = 4; sched.effective_block_radius = 1; sched.disable_expensive_enhance = true; break;
        case LatencyMode::Balanced:
            sched.target_queue_depth = 1; sched.effective_pyramid_levels = 4; sched.effective_search_radius = 6; sched.effective_block_radius = 2; sched.disable_expensive_enhance = false; break;
        case LatencyMode::Quality:
            sched.target_queue_depth = 2; sched.effective_pyramid_levels = 4; sched.effective_search_radius = 8; sched.effective_block_radius = 2; sched.disable_expensive_enhance = false; break;
        case LatencyMode::Adaptive: {
            const double avg_proc = history_.empty() ? last_processing_ms : average_processing_ms();
            const double slot_budget = native_frame_interval_ms / static_cast<double>(std::max(1, mult));
            sched.target_queue_depth = 1;
            if (avg_proc > slot_budget * 0.75) { sched.effective_pyramid_levels = 3; sched.effective_search_radius = 4; sched.effective_block_radius = 1; sched.disable_expensive_enhance = true; }
            else if (avg_proc < slot_budget * 0.40) { sched.effective_pyramid_levels = 4; sched.effective_search_radius = 7; sched.effective_block_radius = 2; sched.disable_expensive_enhance = false; }
            else { sched.effective_pyramid_levels = 4; sched.effective_search_radius = 5; sched.effective_block_radius = 2; sched.disable_expensive_enhance = false; }
            break;
        }
    }
    const double strict_budget = (mode_ == LatencyMode::Competitive)
        ? std::min(max_processing_budget_ms, native_frame_interval_ms * 0.45)
        : std::min(max_processing_budget_ms, native_frame_interval_ms * 0.80);

    if (mult <= 1 || (dynamic_overload_guard && last_processing_ms > strict_budget)) {
        sched.bypass_generation = (mult > 1);
        sched.native_offset_ms = 0.0;
        sched.present_offsets_ms.push_back(0.0);
        return sched;
    }
    const double slot = native_frame_interval_ms / static_cast<double>(mult);
    for (int k = 1; k < mult; ++k) {
        const double off = slot * static_cast<double>(k - 1);
        sched.generated_offsets_ms.push_back(off);
        sched.present_offsets_ms.push_back(off);
    }
    sched.native_offset_ms = slot * static_cast<double>(mult - 1);
    sched.present_offsets_ms.push_back(sched.native_offset_ms);
    return sched;
}
void LatencyEngine::record_sample(double cap, double proc, double pres, uint32_t qd, bool bypassed) {
    latest_.capture_ms = std::max(0.0, cap); latest_.processing_ms = std::max(0.0, proc);
    latest_.presentation_ms = std::max(0.0, pres); latest_.queue_depth = qd; latest_.overload_bypassed = bypassed;
    latest_.end_to_end_ms.reset();
    if (history_.size() >= kHistoryWindow) history_.pop_front();
    history_.push_back(latest_);
}
double LatencyEngine::average_processing_ms() const { if (history_.empty()) return 0.0; double s = 0.0; for (const auto& x : history_) s += x.processing_ms; return s / double(history_.size()); }
double LatencyEngine::average_capture_ms() const { if (history_.empty()) return 0.0; double s = 0.0; for (const auto& x : history_) s += x.capture_ms; return s / double(history_.size()); }
double LatencyEngine::average_presentation_ms() const { if (history_.empty()) return 0.0; double s = 0.0; for (const auto& x : history_) s += x.presentation_ms; return s / double(history_.size()); }
} // namespace qfg
