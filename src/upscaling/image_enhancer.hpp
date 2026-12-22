#pragma once
#include "core/types.hpp"

namespace qfg {
class ImageEnhancer {
public:
    static EnhancementConfig config_from_preset(QualityPreset preset);
    FrameRGBA process(const FrameRGBA& input, uint32_t target_width, uint32_t target_height,
                      const EnhancementConfig& cfg) const;
private:
    static FrameRGBA spatial_upscale_bicubic(const FrameRGBA& src, uint32_t dst_w, uint32_t dst_h);
    static void apply_edge_preserving_denoise(FrameRGBA& frame, float strength);
    static void apply_cas_sharpen(FrameRGBA& frame, float amount, bool edge_preserve);
};
} // namespace qfg
