#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <optional>
#include <chrono>

namespace qfg {

enum class DevelopmentStatus : uint8_t {
    Planned         = 0,
    InDevelopment   = 1,
    Implemented     = 2,
    UnitTested      = 3,
    WindowsTested   = 4,
    GpuValidated    = 5,
    ProductionReady = 6
};

enum class GenerationRatio : uint8_t {
    Off = 1,
    X2  = 2,
    X3  = 3,
    X4  = 4
};

enum class LatencyMode : uint8_t {
    Competitive = 0,
    Balanced    = 1,
    Quality     = 2,
    Adaptive    = 3
};

enum class QualityPreset : uint8_t {
    Performance = 0,
    Balanced    = 1,
    HighQuality = 2,
    Custom      = 3
};

enum class CaptureApi : uint8_t {
    Auto               = 0,
    DesktopDuplication = 1,
    WindowsGraphicsCap = 2
};

enum class GpuVendor : uint8_t {
    Unknown = 0,
    NVIDIA  = 1,
    AMD     = 2,
    Intel   = 3
};

enum class GpuBackendType : uint8_t {
    Auto       = 0,
    Direct3D11 = 1,
    Direct3D12 = 2,
    CpuRef     = 3
};

enum class BenchmarkSourceCategory : uint8_t {
    ActualGameTesting      = 0,
    ControlledSynthetic    = 1,
    RecordedTestSequence   = 2,
    SimulatedEnvironment   = 3
};

enum class BenchmarkMode : uint8_t {
    NativeOff     = 0,
    Gen2X         = 1,
    Gen3X         = 2,
    Gen4X         = 3,
    LowLatency    = 4,
    Balanced      = 5,
    Quality       = 6
};

enum class BenchmarkDurationPreset : uint8_t {
    Quick30s     = 0,
    Standard60s  = 1,
    Extended180s = 2,
    Custom       = 3
};

enum class FrameOrigin : uint8_t {
    Native    = 0,
    Generated = 1
};

enum class CaptureState : uint8_t {
    Idle   = 0,
    Active = 1,
    Paused = 2,
    Failed = 3
};

enum class GenerationState : uint8_t {
    Idle         = 0,
    Initializing = 1,
    Active       = 2,
    Paused       = 3,
    Failed       = 4
};

enum class OverlayPosition : uint8_t {
    TopLeft     = 0,
    TopRight    = 1,
    BottomLeft  = 2,
    BottomRight = 3
};

// Minimal In-Game Overlay (Section 10):
// Hidden by default, Ctrl+Alt+O toggle, displays ONLY Native FPS, Generated FPS, Latency, and Mode.
struct HudOverlayConfig {
    bool enabled              = false;
    OverlayPosition position  = OverlayPosition::TopLeft;
    float opacity             = 0.85f;
    float text_scale          = 1.00f;
    bool show_background      = true;
    std::string toggle_hotkey = "Ctrl+Alt+O";
};

struct FrameRGBA {
    uint32_t width  = 0;
    uint32_t height = 0;
    uint64_t frame_index = 0;
    int64_t  timestamp_us = 0;
    FrameOrigin origin = FrameOrigin::Native;
    std::vector<uint8_t> pixels;

    bool valid() const noexcept {
        return width > 0 && height > 0 && pixels.size() == static_cast<size_t>(width) * height * 4;
    }

    static FrameRGBA create(uint32_t w, uint32_t h, uint64_t idx = 0, int64_t ts_us = 0) {
        FrameRGBA f;
        f.width = w; f.height = h; f.frame_index = idx; f.timestamp_us = ts_us;
        f.pixels.assign(static_cast<size_t>(w) * h * 4, 0);
        return f;
    }
};

struct MotionVector2D {
    float dx = 0.0f;
    float dy = 0.0f;
};

struct FlowField {
    uint32_t width  = 0;
    uint32_t height = 0;
    std::vector<MotionVector2D> vectors;
    std::vector<float> confidence;
    std::vector<uint8_t> occlusion_mask;
    bool scene_cut_detected = false;
    float mean_confidence = 0.0f;
    float scene_diff_score = 0.0f;

    bool valid() const noexcept {
        const size_t n = static_cast<size_t>(width) * height;
        return width > 0 && height > 0 && vectors.size() == n && confidence.size() == n && occlusion_mask.size() == n;
    }
};

struct LatencyMetrics {
    double capture_ms      = 0.0;
    double processing_ms   = 0.0;
    double presentation_ms = 0.0;
    std::optional<double> end_to_end_ms;
    uint32_t queue_depth   = 0;
    bool overload_bypassed = false;
};

struct PerformanceSnapshot {
    double native_fps       = 0.0;
    double generated_fps    = 0.0;
    double displayed_fps    = 0.0;
    double frame_time_ms    = 0.0;
    double pacing_stddev_ms = 0.0;
    std::optional<double> one_percent_low_fps;
    std::optional<double> zero_point_one_percent_low_fps;
    std::optional<double> cpu_utilization_pct;
    std::optional<double> gpu_utilization_pct;
    std::optional<double> ram_used_mb;
    std::optional<double> ram_total_mb;
    std::optional<double> vram_used_mb;
    std::optional<double> vram_budget_mb;
    std::optional<double> gpu_temperature_c;
    LatencyMetrics latency;
    uint64_t total_native_frames      = 0;
    uint64_t total_generated_frames   = 0;
    uint64_t total_attempted_gen      = 0;
    uint64_t total_dropped_frames     = 0;
    uint64_t total_missed_deadlines   = 0;
    uint64_t total_scene_cuts         = 0;
    uint64_t total_bypassed_frames    = 0;
    double generation_success_rate_pct = 0.0;
};

struct EnhancementConfig {
    QualityPreset preset        = QualityPreset::Balanced;
    bool enable_sharpening      = true;
    float sharpening_amount     = 0.35f;
    bool enable_denoise         = false;
    float denoise_strength      = 0.15f;
    bool enable_edge_preserve   = true;
    bool enable_spatial_upscale = false;
    float render_scale          = 1.0f;
};

struct FrameGenConfig {
    bool enabled                    = true;
    GenerationRatio ratio           = GenerationRatio::X2;
    LatencyMode latency_mode        = LatencyMode::Balanced;
    float confidence_threshold      = 0.45f;
    float scene_cut_threshold       = 0.25f;
    bool preserve_static_ui         = true;
    bool dynamic_overload_guard     = true;
    double max_processing_budget_ms = 14.0;
    int pyramid_levels              = 4;
    int search_radius               = 6;
};

inline const char* to_string(DevelopmentStatus s) noexcept {
    switch (s) {
        case DevelopmentStatus::Planned:         return "Planned";
        case DevelopmentStatus::InDevelopment:   return "In Development";
        case DevelopmentStatus::Implemented:     return "Implemented";
        case DevelopmentStatus::UnitTested:      return "Unit Tested";
        case DevelopmentStatus::WindowsTested:   return "Windows Tested";
        case DevelopmentStatus::GpuValidated:    return "GPU Validated";
        case DevelopmentStatus::ProductionReady: return "Production Ready";
    }
    return "Unknown";
}
inline const char* to_string(GenerationRatio r) noexcept {
    switch (r) { case GenerationRatio::Off: return "Off"; case GenerationRatio::X2: return "2X"; case GenerationRatio::X3: return "3X"; case GenerationRatio::X4: return "4X"; }
    return "Unknown";
}
inline const char* to_string(LatencyMode m) noexcept {
    switch (m) { case LatencyMode::Competitive: return "Competitive"; case LatencyMode::Balanced: return "Balanced"; case LatencyMode::Quality: return "Quality"; case LatencyMode::Adaptive: return "Adaptive"; }
    return "Unknown";
}
inline const char* to_string(QualityPreset p) noexcept {
    switch (p) { case QualityPreset::Performance: return "Performance"; case QualityPreset::Balanced: return "Balanced"; case QualityPreset::HighQuality: return "High Quality"; case QualityPreset::Custom: return "Custom"; }
    return "Unknown";
}
inline const char* to_string(GpuVendor v) noexcept {
    switch (v) { case GpuVendor::NVIDIA: return "NVIDIA"; case GpuVendor::AMD: return "AMD"; case GpuVendor::Intel: return "Intel"; case GpuVendor::Unknown: return "Unknown"; }
    return "Unknown";
}
inline const char* to_string(CaptureApi c) noexcept {
    switch (c) { case CaptureApi::Auto: return "Auto"; case CaptureApi::DesktopDuplication: return "DXGI Desktop Duplication"; case CaptureApi::WindowsGraphicsCap: return "Windows Graphics Capture"; }
    return "Unknown";
}
inline const char* to_string(GpuBackendType b) noexcept {
    switch (b) { case GpuBackendType::Auto: return "Auto"; case GpuBackendType::Direct3D11: return "Direct3D 11 Compute"; case GpuBackendType::Direct3D12: return "Direct3D 12 Compute"; case GpuBackendType::CpuRef: return "CPU Reference"; }
    return "Unknown";
}
inline const char* to_string(CaptureState s) noexcept {
    switch (s) { case CaptureState::Idle: return "Idle"; case CaptureState::Active: return "Capture Active"; case CaptureState::Paused: return "Capture Paused"; case CaptureState::Failed: return "Capture Failed"; }
    return "Unknown";
}
inline const char* to_string(GenerationState s) noexcept {
    switch (s) { case GenerationState::Idle: return "Standby"; case GenerationState::Initializing: return "Initializing"; case GenerationState::Active: return "ACTIVE"; case GenerationState::Paused: return "PAUSED"; case GenerationState::Failed: return "FAILED"; }
    return "Unknown";
}
inline const char* to_string(OverlayPosition p) noexcept {
    switch (p) { case OverlayPosition::TopLeft: return "Top Left"; case OverlayPosition::TopRight: return "Top Right"; case OverlayPosition::BottomLeft: return "Bottom Left"; case OverlayPosition::BottomRight: return "Bottom Right"; }
    return "Top Left";
}
inline const char* to_string(BenchmarkSourceCategory c) noexcept {
    switch (c) { case BenchmarkSourceCategory::ActualGameTesting: return "Actual Game Testing"; case BenchmarkSourceCategory::ControlledSynthetic: return "Controlled Synthetic Test"; case BenchmarkSourceCategory::RecordedTestSequence: return "Recorded Test Sequence"; case BenchmarkSourceCategory::SimulatedEnvironment: return "Simulated Environment"; }
    return "Unknown";
}
inline const char* to_string(BenchmarkMode m) noexcept {
    switch (m) {
        case BenchmarkMode::NativeOff:  return "Native Performance (OFF)";
        case BenchmarkMode::Gen2X:      return "Frame Generation 2X";
        case BenchmarkMode::Gen3X:      return "Frame Generation 3X";
        case BenchmarkMode::Gen4X:      return "Frame Generation 4X";
        case BenchmarkMode::LowLatency: return "Low Latency Mode";
        case BenchmarkMode::Balanced:   return "Balanced Mode";
        case BenchmarkMode::Quality:    return "Quality Mode";
    }
    return "Unknown";
}

} // namespace qfg
