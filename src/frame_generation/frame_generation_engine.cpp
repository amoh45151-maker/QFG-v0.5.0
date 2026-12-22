#include "frame_generation/frame_generation_engine.hpp"
#include <chrono>

namespace qfg {
void FrameGenerationEngine::set_config(const FrameGenConfig& fg_cfg, const EnhancementConfig& enh_cfg, double refresh_hz) {
    fg_cfg_ = fg_cfg; enh_cfg_ = enh_cfg; latency_.configure(fg_cfg_.latency_mode, refresh_hz);
}
FrameGenOutput FrameGenerationEngine::process_pair(const FrameRGBA& prev, const FrameRGBA& curr,
                                                   uint32_t output_width, uint32_t output_height, double capture_latency_ms) {
    const auto t0 = std::chrono::steady_clock::now();
    FrameGenOutput result; if (!curr.valid()) return result;
    const uint32_t dst_w = output_width ? output_width : curr.width, dst_h = output_height ? output_height : curr.height;
    const double nat_ms = (prev.valid() && curr.timestamp_us > prev.timestamp_us) ? double(curr.timestamp_us - prev.timestamp_us) / 1000.0 : 16.667;
    const GenerationRatio eff_ratio = fg_cfg_.enabled ? fg_cfg_.ratio : GenerationRatio::Off;
    result.schedule = latency_.plan_frame(nat_ms, eff_ratio, last_processing_ms_, fg_cfg_.dynamic_overload_guard, fg_cfg_.max_processing_budget_ms);
    EnhancementConfig eff_enh = enh_cfg_; if (result.schedule.disable_expensive_enhance) eff_enh.enable_denoise = false;
    result.overload_bypassed = result.schedule.bypass_generation;

    if (fg_cfg_.enabled && eff_ratio != GenerationRatio::Off && prev.valid() && !result.overload_bypassed) {
        OpticalFlowParams ofp;
        ofp.pyramid_levels = result.schedule.effective_pyramid_levels;
        ofp.search_radius  = result.schedule.effective_search_radius;
        ofp.block_radius   = result.schedule.effective_block_radius;
        ofp.alpha = 0.5f; ofp.scene_cut_thresh = fg_cfg_.scene_cut_threshold;
        ofp.detect_static_ui = fg_cfg_.preserve_static_ui;
        ofp.bidirectional_check = (fg_cfg_.latency_mode != LatencyMode::Competitive);
        result.flow = flow_engine_.estimate(prev, curr, ofp);
        result.scene_cut_rejected = result.flow.scene_cut_detected;
        const int mult = static_cast<int>(eff_ratio);
        for (int k = 1; k < mult; ++k) {
            InterpolationParams ip{float(k) / float(mult), fg_cfg_.confidence_threshold, fg_cfg_.preserve_static_ui};
            FrameRGBA mid = interpolator_.synthesize(prev, curr, result.flow, ip);
            if (eff_enh.enable_sharpening || eff_enh.enable_denoise || dst_w != mid.width || dst_h != mid.height)
                mid = enhancer_.process(mid, dst_w, dst_h, eff_enh);
            mid.origin = FrameOrigin::Generated;
            result.generated_frames.push_back(std::move(mid));
        }
    }
    result.enhanced_native = (eff_enh.enable_sharpening || eff_enh.enable_denoise || dst_w != curr.width || dst_h != curr.height)
        ? enhancer_.process(curr, dst_w, dst_h, eff_enh) : curr;
    result.enhanced_native.origin = FrameOrigin::Native;
    result.processing_time_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    last_processing_ms_ = result.processing_time_ms;
    latency_.record_sample(capture_latency_ms, result.processing_time_ms, 0.0, result.schedule.target_queue_depth, result.overload_bypassed);
    return result;
}
} // namespace qfg
