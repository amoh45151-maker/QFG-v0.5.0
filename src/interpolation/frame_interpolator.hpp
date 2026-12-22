#pragma once

#include "core/types.hpp"

namespace qfg {

struct InterpolationParams {
    float alpha                = 0.5f;
    float confidence_threshold = 0.45f;
    bool preserve_static_ui    = true;
};

class FrameInterpolator {
public:
    FrameInterpolator() = default;

    FrameRGBA synthesize(const FrameRGBA& prev,
                         const FrameRGBA& curr,
                         const FlowField& flow,
                         const InterpolationParams& params) const;

    static double compute_psnr(const FrameRGBA& a, const FrameRGBA& b);
    static double compute_ssim(const FrameRGBA& a, const FrameRGBA& b);

private:
    static void sample_rgba_bilinear(const FrameRGBA& frame, float x, float y, float out_rgba[4]);
};

} // namespace qfg
