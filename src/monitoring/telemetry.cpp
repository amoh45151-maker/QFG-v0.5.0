#include "monitoring/telemetry.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <dxgi1_4.h>
  #include <wrl/client.h>
#endif

namespace qfg {
void TelemetryMonitor::prune_old_events_locked(std::chrono::steady_clock::time_point now) const {
    const auto cutoff = now - std::chrono::milliseconds(1000);
    while (!native_events_.empty() && native_events_.front() < cutoff) native_events_.pop_front();
    while (!generated_events_.empty() && generated_events_.front() < cutoff) generated_events_.pop_front();
}
void TelemetryMonitor::record_native_frame(double native_interval_ms, double displayed_interval_ms) {
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> lk(mutex_);
    if (native_interval_ms <= 0.0) return;
    ++total_native_;
    native_events_.push_back(now);
    prune_old_events_locked(now);
    if (native_ft_ms_.size() >= kWindow) native_ft_ms_.pop_front();
    native_ft_ms_.push_back(native_interval_ms);
    const double dft = (displayed_interval_ms > 0.0) ? displayed_interval_ms : native_interval_ms;
    if (displayed_ft_ms_.size() >= kWindow) displayed_ft_ms_.pop_front();
    displayed_ft_ms_.push_back(dft);
    if (native_fps_hist_.size() >= kGraphWindow) native_fps_hist_.pop_front();
    native_fps_hist_.push_back(static_cast<float>(native_events_.size()));
    if (generated_fps_hist_.size() >= kGraphWindow) generated_fps_hist_.pop_front();
    generated_fps_hist_.push_back(static_cast<float>(generated_events_.size()));
}
void TelemetryMonitor::record_generated_attempt() { std::lock_guard<std::mutex> lk(mutex_); ++total_attempted_gen_; }
void TelemetryMonitor::record_generated_frame(double d) { record_generated_event_at(std::chrono::steady_clock::now(), d); }
void TelemetryMonitor::record_dropped_frame() { std::lock_guard<std::mutex> lk(mutex_); ++total_dropped_; }
void TelemetryMonitor::record_missed_deadline() { std::lock_guard<std::mutex> lk(mutex_); ++total_missed_deadlines_; }
void TelemetryMonitor::record_native_event_at(std::chrono::steady_clock::time_point tp, double ni) {
    std::lock_guard<std::mutex> lk(mutex_);
    if (ni <= 0.0) return;
    ++total_native_; native_events_.push_back(tp); prune_old_events_locked(tp);
    if (native_ft_ms_.size() >= kWindow) native_ft_ms_.pop_front();
    native_ft_ms_.push_back(ni);
    if (displayed_ft_ms_.size() >= kWindow) displayed_ft_ms_.pop_front();
    displayed_ft_ms_.push_back(ni);
}
void TelemetryMonitor::record_generated_event_at(std::chrono::steady_clock::time_point tp, double di) {
    std::lock_guard<std::mutex> lk(mutex_);
    if (di <= 0.0) return;
    ++total_generated_; generated_events_.push_back(tp); prune_old_events_locked(tp);
    if (displayed_ft_ms_.size() >= kWindow) displayed_ft_ms_.pop_front();
    displayed_ft_ms_.push_back(di);
}
void TelemetryMonitor::record_scene_cut() { std::lock_guard<std::mutex> lk(mutex_); ++total_scene_cuts_; }
void TelemetryMonitor::record_bypass()    { std::lock_guard<std::mutex> lk(mutex_); ++total_bypassed_; }
void TelemetryMonitor::update_latency(const LatencyMetrics& m) {
    std::lock_guard<std::mutex> lk(mutex_);
    latency_ = m;
    if (processing_ms_hist_.size() >= kGraphWindow) processing_ms_hist_.pop_front();
    processing_ms_hist_.push_back(static_cast<float>(m.processing_ms));
}
void TelemetryMonitor::poll_system_metrics(uint32_t active_gpu_index) {
    std::lock_guard<std::mutex> lk(mutex_);
#ifdef _WIN32
    FILETIME idl{}, krn{}, usr{};
    if (GetSystemTimes(&idl, &krn, &usr)) {
        auto u64 = [](const FILETIME& f) { return (uint64_t(f.dwHighDateTime) << 32) | f.dwLowDateTime; };
        uint64_t i = u64(idl), k = u64(krn), u = u64(usr);
        if (has_prev_cpu_sample_) {
            uint64_t dt = (k - prev_kernel_time_) + (u - prev_user_time_);
            if (dt > 0) cpu_pct_ = std::clamp(100.0 * (1.0 - double(i - prev_idle_time_) / double(dt)), 0.0, 100.0);
        }
        prev_idle_time_ = i; prev_kernel_time_ = k; prev_user_time_ = u; has_prev_cpu_sample_ = true;
    }
    MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) {
        ram_total_mb_ = double(ms.ullTotalPhys) / (1024.0 * 1024.0);
        ram_used_mb_  = double(ms.ullTotalPhys - ms.ullAvailPhys) / (1024.0 * 1024.0);
    }
    Microsoft::WRL::ComPtr<IDXGIFactory4> f;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f)))) {
        Microsoft::WRL::ComPtr<IDXGIAdapter1> a1; Microsoft::WRL::ComPtr<IDXGIAdapter3> a3;
        if (SUCCEEDED(f->EnumAdapters1(active_gpu_index, &a1)) && SUCCEEDED(a1.As(&a3))) {
            DXGI_QUERY_VIDEO_MEMORY_INFO vmi{};
            if (SUCCEEDED(a3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &vmi))) {
                vram_used_mb_   = double(vmi.CurrentUsage) / (1024.0 * 1024.0);
                vram_budget_mb_ = double(vmi.Budget) / (1024.0 * 1024.0);
            }
        }
    }
    gpu_pct_ = gpu_poller_.poll_gpu_utilization_pct();
    gpu_temp_c_.reset();
#else
    (void)active_gpu_index;
    cpu_pct_.reset(); gpu_pct_.reset(); ram_used_mb_.reset(); ram_total_mb_.reset();
    vram_used_mb_.reset(); vram_budget_mb_.reset(); gpu_temp_c_.reset();
#endif
}
PerformanceSnapshot TelemetryMonitor::snapshot() const {
    std::lock_guard<std::mutex> lk(mutex_);
    PerformanceSnapshot s;
    s.latency = latency_; s.cpu_utilization_pct = cpu_pct_; s.gpu_utilization_pct = gpu_pct_;
    s.ram_used_mb = ram_used_mb_; s.ram_total_mb = ram_total_mb_;
    s.vram_used_mb = vram_used_mb_; s.vram_budget_mb = vram_budget_mb_; s.gpu_temperature_c = gpu_temp_c_;
    s.total_native_frames = total_native_; s.total_generated_frames = total_generated_;
    s.total_attempted_gen = total_attempted_gen_; s.total_dropped_frames = total_dropped_;
    s.total_missed_deadlines = total_missed_deadlines_; s.total_scene_cuts = total_scene_cuts_; s.total_bypassed_frames = total_bypassed_;
    if (total_attempted_gen_ > 0)
        s.generation_success_rate_pct = std::clamp(100.0 * double(total_generated_) / double(total_attempted_gen_), 0.0, 100.0);

    const auto now = std::chrono::steady_clock::now();
    prune_old_events_locked(now);
    auto calc_fps = [](const std::deque<std::chrono::steady_clock::time_point>& evs) -> double {
        if (evs.empty()) return 0.0;
        if (evs.size() == 1) return 1.0;
        const double span = std::chrono::duration<double>(evs.back() - evs.front()).count();
        if (span < 0.05) return double(evs.size());
        return (span >= 0.85) ? double(evs.size()) : double(evs.size() - 1) / std::max(span, 0.25);
    };
    s.native_fps = calc_fps(native_events_);
    s.generated_fps = calc_fps(generated_events_);
    s.displayed_fps = s.native_fps + s.generated_fps;

    if (!displayed_ft_ms_.empty()) {
        const double avg = std::accumulate(displayed_ft_ms_.begin(), displayed_ft_ms_.end(), 0.0) / double(displayed_ft_ms_.size());
        s.frame_time_ms = avg;
        double var = 0.0; for (double ft : displayed_ft_ms_) var += (ft - avg) * (ft - avg);
        s.pacing_stddev_ms = std::sqrt(var / double(displayed_ft_ms_.size()));
        std::vector<double> sorted(displayed_ft_ms_.begin(), displayed_ft_ms_.end());
        std::sort(sorted.begin(), sorted.end(), std::greater<double>());
        if (sorted.size() >= 50) {
            const size_t n1 = std::max<size_t>(1, sorted.size() / 100);
            double w = 0.0; for (size_t i = 0; i < n1; ++i) w += sorted[i];
            if (w > 0.0) s.one_percent_low_fps = 1000.0 / (w / double(n1));
        }
        if (sorted.size() >= 200) {
            const size_t n01 = std::max<size_t>(1, sorted.size() / 1000);
            double w = 0.0; for (size_t i = 0; i < n01; ++i) w += sorted[i];
            if (w > 0.0) s.zero_point_one_percent_low_fps = 1000.0 / (w / double(n01));
        }
    }
    return s;
}
std::vector<float> TelemetryMonitor::recent_frame_times_ms(size_t m) const {
    std::lock_guard<std::mutex> lk(mutex_);
    if (displayed_ft_ms_.empty()) return {};
    size_t n = std::min(m, displayed_ft_ms_.size());
    std::vector<float> out; out.reserve(n);
    for (auto it = displayed_ft_ms_.end() - std::ptrdiff_t(n); it != displayed_ft_ms_.end(); ++it) out.push_back(float(*it));
    return out;
}
std::vector<float> TelemetryMonitor::recent_native_fps(size_t m) const {
    std::lock_guard<std::mutex> lk(mutex_);
    if (native_fps_hist_.empty()) return {};
    size_t n = std::min(m, native_fps_hist_.size());
    return std::vector<float>(native_fps_hist_.end() - std::ptrdiff_t(n), native_fps_hist_.end());
}
std::vector<float> TelemetryMonitor::recent_generated_fps(size_t m) const {
    std::lock_guard<std::mutex> lk(mutex_);
    if (generated_fps_hist_.empty()) return {};
    size_t n = std::min(m, generated_fps_hist_.size());
    return std::vector<float>(generated_fps_hist_.end() - std::ptrdiff_t(n), generated_fps_hist_.end());
}
std::vector<float> TelemetryMonitor::recent_processing_ms(size_t m) const {
    std::lock_guard<std::mutex> lk(mutex_);
    if (processing_ms_hist_.empty()) return {};
    size_t n = std::min(m, processing_ms_hist_.size());
    return std::vector<float>(processing_ms_hist_.end() - std::ptrdiff_t(n), processing_ms_hist_.end());
}
void TelemetryMonitor::reset() {
    std::lock_guard<std::mutex> lk(mutex_);
    native_events_.clear(); generated_events_.clear(); displayed_ft_ms_.clear(); native_ft_ms_.clear();
    native_fps_hist_.clear(); generated_fps_hist_.clear(); processing_ms_hist_.clear();
    total_native_ = total_generated_ = total_attempted_gen_ = total_dropped_ = total_missed_deadlines_ = total_scene_cuts_ = total_bypassed_ = 0;
}
} // namespace qfg
