#pragma once
#include "core/types.hpp"
#include "gpu/common/gpu_hal.hpp"
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace qfg {
enum class BenchmarkPhase : uint8_t { Idle = 0, Warmup = 1, Recording = 2, Completed = 3 };

struct BenchmarkSessionConfig {
    BenchmarkSourceCategory source_category = BenchmarkSourceCategory::ActualGameTesting;
    BenchmarkMode mode                      = BenchmarkMode::NativeOff;
    BenchmarkDurationPreset duration_preset = BenchmarkDurationPreset::Quick30s;
    double duration_seconds                 = 30.0;
    double warmup_seconds                   = 5.0;
    std::string target_name                 = "Active Game";
    CaptureApi capture_api                  = CaptureApi::Auto;
    std::string backend_name                = "Unavailable";
    uint32_t width = 0, height = 0;
    double display_refresh_hz = 0.0;
    GenerationRatio ratio = GenerationRatio::Off;
    LatencyMode latency_mode = LatencyMode::Balanced;
    QualityPreset quality = QualityPreset::Balanced;
    SystemHardwareInfo hardware_snapshot;
};

struct BenchmarkReport {
    std::string id, timestamp, target_name;
    BenchmarkSourceCategory source_category = BenchmarkSourceCategory::ActualGameTesting;
    BenchmarkMode mode = BenchmarkMode::NativeOff;
    std::string gpu_name = "N/A", gpu_driver = "N/A", cpu_model = "N/A", os_version = "N/A", capture_api = "N/A", backend_name = "N/A";
    uint64_t total_ram_mb = 0;
    uint32_t width = 0, height = 0;
    double display_refresh_hz = 0.0;
    GenerationRatio ratio = GenerationRatio::Off;
    LatencyMode latency_mode = LatencyMode::Balanced;
    QualityPreset quality = QualityPreset::Balanced;
    double configured_duration_s = 0.0, recorded_duration_s = 0.0, warmup_duration_s = 0.0;
    double native_fps = 0.0, generated_fps = 0.0, displayed_fps = 0.0, avg_frame_time_ms = 0.0;
    std::optional<double> one_percent_low_fps, zero_point_one_percent_low_fps;
    double avg_capture_ms = 0.0, avg_processing_ms = 0.0, avg_presentation_ms = 0.0;
    double pacing_stddev_ms = 0.0, pacing_p99_p50_jitter_ms = 0.0;
    uint64_t native_frame_count = 0, generated_frame_count = 0, attempted_gen_count = 0;
    uint64_t dropped_frames = 0, missed_deadlines = 0, scene_cuts_detected = 0, bypassed_frames = 0;
    double generation_success_rate_pct = 0.0;
    std::string stability_verdict = "Insufficient Samples";
    std::optional<double> avg_gpu_util_pct, avg_cpu_util_pct, avg_vram_used_mb, reference_psnr_db, reference_ssim;
};

struct BenchmarkComparison {
    std::string baseline_id, candidate_id;
    double displayed_fps_delta = 0.0, displayed_fps_gain_pct = 0.0, native_fps_delta = 0.0;
    double avg_frame_time_delta_ms = 0.0, processing_latency_delta_ms = 0.0, pacing_stddev_delta_ms = 0.0;
    int64_t missed_deadlines_delta = 0, dropped_frames_delta = 0;
    std::optional<double> one_pct_low_delta;
};

struct BenchmarkProgress {
    BenchmarkPhase phase = BenchmarkPhase::Idle;
    double elapsed_seconds = 0.0, total_seconds = 0.0, warmup_seconds = 0.0;
    float progress_01 = 0.0f;
    uint64_t recorded_native = 0, recorded_gen = 0;
};

class BenchmarkEngine {
public:
    static double preset_duration_seconds(BenchmarkDurationPreset p, double custom_sec = 60.0) noexcept;
    void start_session(const BenchmarkSessionConfig& cfg, std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
    bool record_runtime_event(std::chrono::steady_clock::time_point tp, double displayed_ft_ms, double native_ft_ms,
                              double capture_ms, double processing_ms, double presentation_ms,
                              bool is_generated, bool attempted_generation, bool dropped_frame,
                              bool missed_deadline, bool scene_cut, bool bypassed,
                              std::optional<double> cpu_pct = std::nullopt, std::optional<double> gpu_pct = std::nullopt,
                              std::optional<double> vram_mb = std::nullopt);
    void attach_reference_quality(double psnr_db, double ssim);
    BenchmarkReport stop_and_finalize(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now());
    bool is_running() const;
    BenchmarkProgress progress(std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) const;
    std::vector<BenchmarkReport> history() const;
    static BenchmarkComparison compare(const BenchmarkReport& baseline, const BenchmarkReport& candidate);
    static bool export_csv(const std::string& path, const std::vector<BenchmarkReport>& reports);
    static bool export_json(const std::string& path, const std::vector<BenchmarkReport>& reports);
private:
    BenchmarkReport finalize_locked(std::chrono::steady_clock::time_point end_tp);
    mutable std::mutex mutex_;
    BenchmarkPhase phase_ = BenchmarkPhase::Idle;
    BenchmarkSessionConfig cfg_{}; BenchmarkReport current_{};
    std::chrono::steady_clock::time_point start_tp_{}, record_start_tp_{};
    std::vector<double> displayed_fts_, native_fts_, cap_ms_, proc_ms_, pres_ms_, cpu_samples_, gpu_samples_, vram_samples_;
    std::vector<BenchmarkReport> history_;
};
} // namespace qfg
