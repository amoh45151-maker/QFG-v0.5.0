#include "upscaling/image_enhancer.hpp"
#include <algorithm>
#include <cmath>

namespace qfg {

EnhancementConfig ImageEnhancer::config_from_preset(QualityPreset preset) {
    EnhancementConfig c;
    c.preset = preset;
    switch (preset) {
        case QualityPreset::Performance:
            c.enable_sharpening = true; c.sharpening_amount = 0.25f;
            c.enable_denoise = false; c.denoise_strength = 0.0f;
            c.enable_edge_preserve = false; c.enable_spatial_upscale = true; c.render_scale = 0.77f;
            break;
        case QualityPreset::Balanced:
            c.enable_sharpening = true; c.sharpening_amount = 0.35f;
            c.enable_denoise = false; c.denoise_strength = 0.15f;
            c.enable_edge_preserve = true; c.enable_spatial_upscale = false; c.render_scale = 1.0f;
            break;
        case QualityPreset::HighQuality:
            c.enable_sharpening = true; c.sharpening_amount = 0.45f;
            c.enable_denoise = true; c.denoise_strength = 0.20f;
            c.enable_edge_preserve = true; c.enable_spatial_upscale = false; c.render_scale = 1.0f;
            break;
        case QualityPreset::Custom: break;
    }
    return c;
}

namespace {
float cubic_weight(float x) {
    x = std::abs(x);
    if (x <= 1.0f) return (1.5f * x - 2.5f) * x * x + 1.0f;
    if (x < 2.0f)  return ((-0.5f * x + 2.5f) * x - 4.0f) * x + 2.0f;
    return 0.0f;
}
} // namespace

FrameRGBA ImageEnhancer::spatial_upscale_bicubic(const FrameRGBA& src, uint32_t dst_w, uint32_t dst_h) {
    FrameRGBA dst = FrameRGBA::create(dst_w, dst_h, src.frame_index, src.timestamp_us);
    dst.origin = src.origin;
    const float sx_scale = static_cast<float>(src.width) / static_cast<float>(dst_w);
    const float sy_scale = static_cast<float>(src.height) / static_cast<float>(dst_h);

    for (uint32_t y = 0; y < dst_h; ++y) {
        const float sy = (static_cast<float>(y) + 0.5f) * sy_scale - 0.5f;
        const int iy = static_cast<int>(std::floor(sy));
        for (uint32_t x = 0; x < dst_w; ++x) {
            const float sx = (static_cast<float>(x) + 0.5f) * sx_scale - 0.5f;
            const int ix = static_cast<int>(std::floor(sx));
            float acc[3] = {0.0f, 0.0f, 0.0f}, wsum = 0.0f;
            for (int dy = -1; dy <= 2; ++dy) {
                const int py = std::clamp(iy + dy, 0, static_cast<int>(src.height) - 1);
                const float wy = cubic_weight(sy - static_cast<float>(iy + dy));
                for (int dx = -1; dx <= 2; ++dx) {
                    const int px = std::clamp(ix + dx, 0, static_cast<int>(src.width) - 1);
                    const float w = wy * cubic_weight(sx - static_cast<float>(ix + dx));
                    const uint8_t* p = &src.pixels[(static_cast<size_t>(py) * src.width + static_cast<size_t>(px)) * 4];
                    acc[0] += p[0] * w; acc[1] += p[1] * w; acc[2] += p[2] * w; wsum += w;
                }
            }
            uint8_t* out = &dst.pixels[(static_cast<size_t>(y) * dst_w + x) * 4];
            const float inv = (wsum > 1e-6f) ? (1.0f / wsum) : 1.0f;
            for (int c = 0; c < 3; ++c) out[c] = static_cast<uint8_t>(std::clamp(std::lround(acc[c] * inv), 0L, 255L));
            out[3] = 255;
        }
    }
    return dst;
}

void ImageEnhancer::apply_edge_preserving_denoise(FrameRGBA& frame, float strength) {
    strength = std::clamp(strength, 0.0f, 1.0f);
    if (strength <= 0.001f || !frame.valid()) return;
    const FrameRGBA src = frame;
    const uint32_t w = frame.width, h = frame.height;
    const float sigma_r = 12.0f + 30.0f * strength;
    const float inv_2sr2 = 1.0f / (2.0f * sigma_r * sigma_r);
    for (uint32_t y = 1; y + 1 < h; ++y) {
        for (uint32_t x = 1; x + 1 < w; ++x) {
            const uint8_t* c_px = &src.pixels[(static_cast<size_t>(y) * w + x) * 4];
            float sum[3] = {0.f, 0.f, 0.f}, wsum = 0.f;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const uint8_t* n_px = &src.pixels[(static_cast<size_t>(y + dy) * w + (x + dx)) * 4];
                    const float dr = float(n_px[0]) - float(c_px[0]);
                    const float dg = float(n_px[1]) - float(c_px[1]);
                    const float db = float(n_px[2]) - float(c_px[2]);
                    const float wt = std::exp(-(dr * dr + dg * dg + db * db) * inv_2sr2);
                    sum[0] += n_px[0] * wt; sum[1] += n_px[1] * wt; sum[2] += n_px[2] * wt; wsum += wt;
                }
            }
            uint8_t* dst = &frame.pixels[(static_cast<size_t>(y) * w + x) * 4];
            for (int c = 0; c < 3; ++c) {
                const float flt = sum[c] / std::max(1e-5f, wsum);
                dst[c] = static_cast<uint8_t>(std::clamp(std::lround(c_px[c] * (1.f - strength) + flt * strength), 0L, 255L));
            }
        }
    }
}

void ImageEnhancer::apply_cas_sharpen(FrameRGBA& frame, float amount, bool edge_preserve) {
    amount = std::clamp(amount, 0.0f, 1.0f);
    if (amount <= 0.001f || !frame.valid()) return;
    const FrameRGBA src = frame;
    const uint32_t w = frame.width, h = frame.height;
    const float peak = -1.0f / (8.0f - 3.0f * amount);
    for (uint32_t y = 1; y + 1 < h; ++y) {
        for (uint32_t x = 1; x + 1 < w; ++x) {
            const uint8_t* e  = &src.pixels[(static_cast<size_t>(y) * w + x) * 4];
            const uint8_t* b  = &src.pixels[(static_cast<size_t>(y - 1) * w + x) * 4];
            const uint8_t* d  = &src.pixels[(static_cast<size_t>(y) * w + (x - 1)) * 4];
            const uint8_t* f  = &src.pixels[(static_cast<size_t>(y) * w + (x + 1)) * 4];
            const uint8_t* hh = &src.pixels[(static_cast<size_t>(y + 1) * w + x) * 4];
            uint8_t* dst = &frame.pixels[(static_cast<size_t>(y) * w + x) * 4];
            for (int c = 0; c < 3; ++c) {
                const float fe = e[c]/255.f, fb = b[c]/255.f, fd = d[c]/255.f, ff = f[c]/255.f, fh = hh[c]/255.f;
                const float mn = std::min({fe, fb, fd, ff, fh}), mx = std::max({fe, fb, fd, ff, fh});
                const float amp = std::sqrt(std::clamp(std::min(mn, 1.f - mx) / std::max(mx, 1e-4f), 0.f, 1.f));
                const float wt = (edge_preserve ? amp : 1.f) * peak;
                const float sharp = ((fb + fd + ff + fh) * wt + fe) / (1.f + 4.f * wt);
                const float out = edge_preserve ? std::clamp(sharp, std::max(0.f, mn - 0.03f), std::min(1.f, mx + 0.03f))
                                                : std::clamp(sharp, 0.f, 1.f);
                dst[c] = static_cast<uint8_t>(std::clamp(std::lround(out * 255.f), 0L, 255L));
            }
        }
    }
}

FrameRGBA ImageEnhancer::process(const FrameRGBA& input, uint32_t tw, uint32_t th, const EnhancementConfig& cfg) const {
    if (!input.valid()) return {};
    FrameRGBA out = (tw > 0 && th > 0 && (tw != input.width || th != input.height))
                        ? spatial_upscale_bicubic(input, tw, th) : input;
    if (cfg.enable_denoise && cfg.denoise_strength > 0.f) apply_edge_preserving_denoise(out, cfg.denoise_strength);
    if (cfg.enable_sharpening && cfg.sharpening_amount > 0.f) apply_cas_sharpen(out, cfg.sharpening_amount, cfg.enable_edge_preserve);
    return out;
}

} // namespace qfg
