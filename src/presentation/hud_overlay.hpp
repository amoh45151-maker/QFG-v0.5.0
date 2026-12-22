#pragma once

#include "core/geometry.hpp"
#include "core/types.hpp"
#include <string>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
#endif

namespace qfg {

struct HudOverlayData {
    double native_fps         = 0.0;
    double generated_fps      = 0.0;
    double processing_ms      = 0.0;
    GenerationRatio ratio     = GenerationRatio::X2;
    LatencyMode latency_mode  = LatencyMode::Balanced;
    GenerationState gen_state = GenerationState::Idle;
};

class PerformanceHudOverlay {
public:
    PerformanceHudOverlay() = default;
    ~PerformanceHudOverlay() { shutdown(); }

    bool initialize(std::string* error_out = nullptr);
    void shutdown();

    bool is_initialized() const noexcept { return initialized_; }
    bool is_visible() const noexcept { return visible_; }
    bool is_excluded_from_capture() const noexcept { return excluded_from_capture_; }

    void update(const HudOverlayConfig& cfg,
                const HudOverlayData& data,
                uintptr_t target_window_handle = 0);

    static std::string format_with_commas(uint64_t value);
    static std::string format_mode_label(const HudOverlayData& data);
    static RectI compute_hud_bounds(const RectI& anchor_rect,
                                    OverlayPosition pos,
                                    int32_t hud_width,
                                    int32_t hud_height,
                                    int32_t margin = 16) noexcept;

private:
    bool initialized_           = false;
    bool visible_               = false;
    bool excluded_from_capture_ = false;

#ifdef _WIN32
    void render_layered_gdiplus(const HudOverlayConfig& cfg,
                                const HudOverlayData& data,
                                const RectI& bounds);

    HWND hwnd_ = nullptr;
    ULONG_PTR gdip_token_ = 0;
    bool gdip_started_ = false;
#endif
};

} // namespace qfg
