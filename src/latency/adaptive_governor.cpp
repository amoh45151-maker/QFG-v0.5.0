#include "latency/adaptive_governor.hpp"
#include <algorithm>
#include <numeric>

namespace qfg {
GenerationRatio AdaptiveRatioGovernor::step_down(GenerationRatio r) noexcept {
    switch (r) { case GenerationRatio::X4: return GenerationRatio::X3; case GenerationRatio::X3: return GenerationRatio::X2; default: return GenerationRatio::Off; }
}
GenerationRatio AdaptiveRatioGovernor::step_up(GenerationRatio r, GenerationRatio cap) noexcept {
    GenerationRatio n = r;
    switch (r) { case GenerationRatio::Off: n = GenerationRatio::X2; break; case GenerationRatio::X2: n = GenerationRatio::X3; break; default: n = GenerationRatio::X4; break; }
    return (int(n) <= int(cap)) ? n : cap;
}
void AdaptiveRatioGovernor::configure(GenerationRatio req, double hz, double budget, bool auto_dn) {
    bool ch = (req != requested_ratio_);
    requested_ratio_ = req; refresh_hz_ = std::clamp(hz, 30.0, 540.0); max_budget_ms_ = std::clamp(budget, 2.0, 33.0); auto_downshift_ = auto_dn;
    if (ch || int(active_ratio_) > int(requested_ratio_)) { active_ratio_ = requested_ratio_; overload_streak_ = 0; headroom_streak_ = 0; }
    current_.effective_ratio = active_ratio_;
}
void AdaptiveRatioGovernor::reset() {
    active_ratio_ = requested_ratio_; overload_streak_ = 0; headroom_streak_ = 0; proc_window_.clear();
    current_ = GovernorDecision{}; current_.effective_ratio = active_ratio_;
}
GovernorDecision AdaptiveRatioGovernor::update(double nat_ms, double proc_ms, bool missed) {
    nat_ms = std::clamp(nat_ms, 1.0, 200.0); proc_ms = std::max(0.0, proc_ms);
    if (proc_window_.size() >= kWindow) proc_window_.pop_front();
    proc_window_.push_back(proc_ms);
    const double avg_proc = std::accumulate(proc_window_.begin(), proc_window_.end(), 0.0) / double(proc_window_.size());
    current_ = GovernorDecision{}; current_.effective_ratio = active_ratio_;
    if (requested_ratio_ == GenerationRatio::Off) { active_ratio_ = GenerationRatio::Off; current_.effective_ratio = GenerationRatio::Off; return current_; }

    const double target_fps = (1000.0 / nat_ms) * double(int(active_ratio_));
    if (target_fps > refresh_hz_ * 1.12) current_.display_capped = true;
    if (!auto_downshift_) {
        active_ratio_ = requested_ratio_; current_.effective_ratio = active_ratio_;
        if (current_.display_capped) current_.recommendation = "Target exceeds monitor refresh (" + std::to_string(int(refresh_hz_)) + " Hz); lower ratio recommended.";
        return current_;
    }

    const int mult = std::max(1, int(active_ratio_));
    const double safe_limit = std::min(max_budget_ms_, nat_ms * 0.72);
    const bool overloaded = (proc_ms > safe_limit) || (avg_proc > safe_limit * 0.90) || (missed && mult >= 3);
    if (overloaded) {
        ++overload_streak_; headroom_streak_ = 0;
        if (overload_streak_ >= 8 && active_ratio_ != GenerationRatio::Off) {
            active_ratio_ = step_down(active_ratio_); overload_streak_ = 0; proc_window_.clear();
        }
    } else if (active_ratio_ != requested_ratio_) {
        overload_streak_ = 0;
        if (avg_proc < safe_limit * 0.65 && !missed) {
            if (++headroom_streak_ >= 60) { active_ratio_ = step_up(active_ratio_, requested_ratio_); headroom_streak_ = 0; }
        } else { headroom_streak_ = 0; }
    } else { overload_streak_ = std::max(0, overload_streak_ - 1); }

    current_.effective_ratio = active_ratio_; current_.downshifted = (active_ratio_ != requested_ratio_);
    if (current_.downshifted)
        current_.recommendation = std::string("Auto-downshifted ") + to_string(requested_ratio_) + " -> " + to_string(active_ratio_) + " to protect frame pacing and latency.";
    else if (current_.display_capped)
        current_.recommendation = std::string("Target ") + to_string(active_ratio_) + " exceeds monitor refresh (" + std::to_string(int(refresh_hz_)) + " Hz); consider lowering ratio.";
    return current_;
}
} // namespace qfg
