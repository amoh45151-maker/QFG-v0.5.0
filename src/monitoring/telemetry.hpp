#pragma once
#include "core/types.hpp"
#include "monitoring/gpu_telemetry_win32.hpp"
#include <chrono>
#include <deque>
#include <mutex>
#include <vector>

namespace qfg {
class TelemetryMonitor {
public:
    void record_native_frame(double native_interval_ms, double displayed_interval_ms = 0.0);
    void record_generated_attempt();
    void record_generated_frame(double displayed_interval_ms);
    void record_dropped_frame();
    void record_missed_deadline();
    void record_native_event_at(std::chrono::steady_clock::time_point tp, double native_interval_ms);
    void record_generated_event_at(std::chrono::steady_clock::time_point tp, double displayed_interval_ms);
    void record_scene_cut();
    void record_bypass();
    void update_latency(const LatencyMetrics& metrics);
    void poll_system_metrics(uint32_t active_gpu_index = 0);
    PerformanceSnapshot snapshot() const;
    std::vector<float> recent_frame_times_ms(size_t max_count = 180) const;
    std::vector<float> recent_native_fps(size_t max_count = 120) const;
    std::vector<float> recent_generated_fps(size_t max_count = 120) const;
    std::vector<float> recent_processing_ms(size_t max_count = 120) const;
    void reset();
private:
    void prune_old_events_locked(std::chrono::steady_clock::time_point now) const;
    mutable std::mutex mutex_;
    mutable std::deque<std::chrono::steady_clock::time_point> native_events_, generated_events_;
    std::deque<double> displayed_ft_ms_, native_ft_ms_;
    std::deque<float> native_fps_hist_, generated_fps_hist_, processing_ms_hist_;
    static constexpr size_t kWindow = 1200, kGraphWindow = 120;
    uint64_t total_native_ = 0, total_generated_ = 0, total_attempted_gen_ = 0, total_dropped_ = 0, total_missed_deadlines_ = 0, total_scene_cuts_ = 0, total_bypassed_ = 0;
    LatencyMetrics latency_{};
    std::optional<double> cpu_pct_, gpu_pct_, ram_used_mb_, ram_total_mb_, vram_used_mb_, vram_budget_mb_, gpu_temp_c_;
    uint64_t prev_idle_time_ = 0, prev_kernel_time_ = 0, prev_user_time_ = 0;
    bool has_prev_cpu_sample_ = false;
    Win32GpuTelemetryPoller gpu_poller_;
};
} // namespace qfg
