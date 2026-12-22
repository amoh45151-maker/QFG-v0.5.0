#pragma once
#include "core/types.hpp"
#include "optical_flow/optical_flow_engine.hpp"
#include "interpolation/frame_interpolator.hpp"
#include "upscaling/image_enhancer.hpp"
#include "latency/latency_engine.hpp"
#include <vector>

namespace qfg {
struct FrameGenOutput {
    std::vector<FrameRGBA> generated_frames;
    FrameRGBA enhanced_native;
    FlowField flow;
    PacingSchedule schedule;
    double processing_time_ms = 0.0;
    bool scene_cut_rejected   = false;
    bool overload_bypassed    = false;
};

class FrameGenerationEngine {
public:
    void set_config(const FrameGenConfig& fg_cfg, const EnhancementConfig& enh_cfg, double refresh_hz = 120.0);
    const FrameGenConfig& fg_config() const noexcept { return fg_cfg_; }
    const EnhancementConfig& enhancement_config() const noexcept { return enh_cfg_; }
    LatencyEngine& latency_engine() noexcept { return latency_; }

    FrameGenOutput process_pair(const FrameRGBA& prev, const FrameRGBA& curr,
                                uint32_t output_width = 0, uint32_t output_height = 0,
                                double capture_latency_ms = 0.0);
private:
    FrameGenConfig fg_cfg_{};
    EnhancementConfig enh_cfg_{};
    OpticalFlowEngine flow_engine_{};
    FrameInterpolator interpolator_{};
    ImageEnhancer enhancer_{};
    LatencyEngine latency_{};
    double last_processing_ms_ = 0.0;
};
} // namespace qfg
