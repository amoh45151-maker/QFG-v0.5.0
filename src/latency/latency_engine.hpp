#pragma once
#include "core/types.hpp"
#include <deque>
#include <vector>

namespace qfg {
struct PacingSchedule {
    std::vector<double> generated_offsets_ms;
    double native_offset_ms = 0.0;
    std::vector<double> present_offsets_ms;
    bool bypass_generation = false;
    int effective_pyramid_levels = 4;
    int effective_search_radius  = 6;
    int effective_block_radius   = 2;
    bool disable_expensive_enhance = false;
    uint32_t target_queue_depth  = 1;
};
class LatencyEngine {
public:
    void configure(LatencyMode mode, double target_refresh_hz = 120.0);
    LatencyMode mode() const noexcept { return mode_; }
    PacingSchedule plan_frame(double native_frame_interval_ms, GenerationRatio requested_ratio,
                              double last_processing_ms, bool dynamic_overload_guard,
                              double max_processing_budget_ms);
    void record_sample(double capture_ms, double processing_ms, double presentation_ms,
                       uint32_t queue_depth, bool bypassed);
    LatencyMetrics latest_metrics() const noexcept { return latest_; }
    double average_processing_ms() const;
    double average_capture_ms() const;
    double average_presentation_ms() const;
private:
    LatencyMode mode_ = LatencyMode::Balanced;
    double refresh_hz_ = 120.0;
    LatencyMetrics latest_{};
    std::deque<LatencyMetrics> history_;
    static constexpr size_t kHistoryWindow = 120;
};
} // namespace qfg
