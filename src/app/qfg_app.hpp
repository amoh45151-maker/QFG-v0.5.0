#pragma once
#include "core/config.hpp"
#include "core/logger.hpp"
#include "gpu/common/hardware_detector.hpp"
#include "gpu/common/d3d11_backend.hpp"
#include "capture/capture_engine.hpp"
#include "frame_generation/frame_generation_engine.hpp"
#include "latency/frame_pacer.hpp"
#include "latency/adaptive_governor.hpp"
#include "presentation/overlay_presenter.hpp"
#include "presentation/hud_overlay.hpp"
#include "monitoring/telemetry.hpp"
#include "benchmark/benchmark_engine.hpp"
#include "games/game_library.hpp"
#include "diagnostics/diagnostics.hpp"

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace qfg {
struct ParsedHotkey { bool ctrl = false, alt = false, shift = false; uint32_t virtual_key = 0; bool valid = false; };

struct PipelineRuntimeStatus {
    CaptureState capture_state       = CaptureState::Idle;
    bool frame_analysis_active       = false;
    GenerationState generation_state = GenerationState::Idle;
    bool presentation_active         = false;
    bool hud_overlay_visible         = false;
    bool hud_excluded_from_capture   = false;
    std::string target_window_title  = "None Selected";
    uint32_t capture_width = 0, capture_height = 0;
    CaptureApi active_capture_api = CaptureApi::Auto;
    std::string generation_status_detail = "Standby — Select a Target Window and click Start Capture.";
    std::string last_error;
};

class QfgApplication {
public:
    QfgApplication() = default;
    ~QfgApplication();
    bool initialize(const std::string& data_dir, bool safe_mode = false);
    void shutdown();
    bool start_capture_session(const CaptureTarget& target, std::string* error_out = nullptr);
    void stop_capture_session();
    bool toggle_foreground_capture(std::string* status_out = nullptr);
    void toggle_hud_overlay();
    bool is_capturing() const noexcept { return worker_running_.load(); }
    void tick_hud_overlay(bool force = false);
    bool start_live_benchmark(BenchmarkMode mode, BenchmarkDurationPreset duration_preset,
                              double custom_duration_s, double warmup_s, std::string* error_out = nullptr);
    BenchmarkReport stop_live_benchmark();
    static ParsedHotkey parse_hotkey(const std::string& spec);
    void refresh_windows();
    bool save_config(std::string* err = nullptr);
    bool backup_config();
    AppConfig& config() noexcept { return config_; }
    const AppConfig& config() const noexcept { return config_; }
    const SystemHardwareInfo& hardware() const noexcept { return hw_info_; }
    const std::vector<DiagnosticCheck>& diagnostics() const noexcept { return diag_checks_; }
    const std::vector<RunningWindowInfo>& active_windows() const noexcept { return active_windows_; }
    TelemetryMonitor& telemetry() noexcept { return telemetry_; }
    BenchmarkEngine& benchmark() noexcept { return benchmark_; }
    OverlayState overlay_state() const { return overlay_.state(); }
    CaptureStatus capture_status() const { return capture_.status(); }
    PipelineRuntimeStatus pipeline_status() const;
    std::string active_backend_name() const;
    std::string data_dir() const { return data_dir_; }
private:
    void capture_worker_loop(CaptureTarget target);
    void set_pipeline_error(CaptureState cs, GenerationState gs, const std::string& detail);
    std::string data_dir_, config_path_, log_path_;
    AppConfig config_{}; SystemHardwareInfo hw_info_{};
    std::vector<DiagnosticCheck> diag_checks_; std::vector<RunningWindowInfo> active_windows_;
    std::unique_ptr<D3D11ComputeBackend> gpu_backend_;
    CaptureEngine capture_; OverlayPresenter overlay_; PerformanceHudOverlay hud_overlay_;
    FramePacer pacer_; AdaptiveRatioGovernor governor_; FrameGenerationEngine fg_engine_; TelemetryMonitor telemetry_; BenchmarkEngine benchmark_;
    mutable std::mutex state_mutex_; PipelineRuntimeStatus runtime_status_{}; uintptr_t active_target_hwnd_ = 0;
    std::chrono::steady_clock::time_point last_hud_tick_{};
    std::atomic<bool> worker_running_{false}; std::thread worker_thread_;
    bool initialized_ = false;
};
} // namespace qfg
