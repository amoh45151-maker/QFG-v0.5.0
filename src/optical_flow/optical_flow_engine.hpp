#pragma once

#include "core/types.hpp"
#include <vector>

namespace qfg {

struct OpticalFlowParams {
    int pyramid_levels       = 3;
    int search_radius        = 6;
    int block_radius         = 2;    // 5x5 patch
    float alpha              = 0.5f; // Fractional timestamp for midpoint-centered bilateral matching
    float scene_cut_thresh   = 0.22f;
    bool detect_static_ui    = true;
    bool bidirectional_check = true;
};

class OpticalFlowEngine {
public:
    OpticalFlowEngine() = default;

    // Computes dense midpoint-indexed motion vectors (dx, dy from prev -> curr),
    // confidence map, occlusion/disocclusion mask, and scene-cut flag on RGBA8 frames.
    FlowField estimate(const FrameRGBA& prev, const FrameRGBA& curr, const OpticalFlowParams& params) const;

    static std::vector<float> extract_luma(const FrameRGBA& frame);
    static float compute_mean_abs_diff(const std::vector<float>& a, const std::vector<float>& b);

private:
    struct LumaLevel {
        uint32_t width  = 0;
        uint32_t height = 0;
        std::vector<float> data;
    };

    static std::vector<LumaLevel> build_pyramid(const std::vector<float>& base_luma,
                                                uint32_t width, uint32_t height, int levels);

    static std::vector<MotionVector2D> estimate_bilateral_midpoint(
        const std::vector<LumaLevel>& pyr_a,
        const std::vector<LumaLevel>& pyr_b,
        float alpha,
        int search_radius,
        int block_radius);

    static void median_filter_3x3(std::vector<MotionVector2D>& flow, uint32_t w, uint32_t h);
    static float sample_bilinear(const LumaLevel& lvl, float x, float y);
};

} // namespace qfg
