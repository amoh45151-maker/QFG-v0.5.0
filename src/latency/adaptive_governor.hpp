#pragma once
#include "core/types.hpp"
#include <deque>
#include <string>

namespace qfg {
struct GovernorDecision {
    GenerationRatio effective_ratio = GenerationRatio::X2;
    bool downshifted = false, display_capped = false;
    std::string recommendation;
};
class AdaptiveRatioGovernor {
public:
    void configure(GenerationRatio requested_ratio, double display_refresh_hz,
                   double max_processing_budget_ms, bool auto_downshift_enabled = true);
    GovernorDecision update(double native_interval_ms, double total_processing_ms, bool missed_deadline_this_frame);
    GovernorDecision current() const noexcept { return current_; }
    void reset();
private:
    static GenerationRatio step_down(GenerationRatio r) noexcept;
    static GenerationRatio step_up(GenerationRatio r, GenerationRatio cap) noexcept;
    GenerationRatio requested_ratio_ = GenerationRatio::X2, active_ratio_ = GenerationRatio::X2;
    double refresh_hz_ = 180.0, max_budget_ms_ = 14.0;
    bool auto_downshift_ = true;
    int overload_streak_ = 0, headroom_streak_ = 0;
    std::deque<double> proc_window_;
    static constexpr size_t kWindow = 30;
    GovernorDecision current_{};
};
} // namespace qfg
