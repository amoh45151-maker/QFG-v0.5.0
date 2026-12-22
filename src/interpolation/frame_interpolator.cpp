#include "interpolation/frame_interpolator.hpp"
#include "optical_flow/optical_flow_engine.hpp"
#include <algorithm>
#include <cmath>

namespace qfg {
void FrameInterpolator::sample_rgba_bilinear(const FrameRGBA& frame, float x, float y, float out_rgba[4]) {
    x = std::clamp(x, 0.0f, static_cast<float>(frame.width - 1));
    y = std::clamp(y, 0.0f, static_cast<float>(frame.height - 1));
    const uint32_t x0 = static_cast<uint32_t>(std::floor(x)), y0 = static_cast<uint32_t>(std::floor(y));
    const uint32_t x1 = std::min(x0 + 1, frame.width - 1), y1 = std::min(y0 + 1, frame.height - 1);
    const float fx = x - float(x0), fy = y - float(y0);
    const uint8_t* p00 = &frame.pixels[(size_t(y0) * frame.width + x0) * 4];
    const uint8_t* p10 = &frame.pixels[(size_t(y0) * frame.width + x1) * 4];
    const uint8_t* p01 = &frame.pixels[(size_t(y1) * frame.width + x0) * 4];
    const uint8_t* p11 = &frame.pixels[(size_t(y1) * frame.width + x1) * 4];
    for (int c = 0; c < 4; ++c) {
        const float top = p00[c] + (p10[c] - p00[c]) * fx;
        const float bot = p01[c] + (p11[c] - p01[c]) * fx;
        out_rgba[c] = top + (bot - top) * fy;
    }
}
namespace {
MotionVector2D sample_flow_bilinear(const FlowField& flow, float x, float y) {
    x = std::clamp(x, 0.0f, float(flow.width - 1)); y = std::clamp(y, 0.0f, float(flow.height - 1));
    const uint32_t x0 = uint32_t(std::floor(x)), y0 = uint32_t(std::floor(y));
    const uint32_t x1 = std::min(x0 + 1, flow.width - 1), y1 = std::min(y0 + 1, flow.height - 1);
    const float fx = x - float(x0), fy = y - float(y0);
    const auto& v00 = flow.vectors[size_t(y0) * flow.width + x0], &v10 = flow.vectors[size_t(y0) * flow.width + x1];
    const auto& v01 = flow.vectors[size_t(y1) * flow.width + x0], &v11 = flow.vectors[size_t(y1) * flow.width + x1];
    return {(v00.dx + (v10.dx - v00.dx)*fx)*(1.f-fy) + (v01.dx + (v11.dx - v01.dx)*fx)*fy,
            (v00.dy + (v10.dy - v00.dy)*fx)*(1.f-fy) + (v01.dy + (v11.dy - v01.dy)*fx)*fy};
}
} // namespace

FrameRGBA FrameInterpolator::synthesize(const FrameRGBA& prev, const FrameRGBA& curr, const FlowField& flow, const InterpolationParams& params) const {
    if (!prev.valid() || !curr.valid() || prev.width != curr.width || prev.height != curr.height) return {};
    const float t = std::clamp(params.alpha, 0.0f, 1.0f);
    if (!flow.valid() || flow.scene_cut_detected) {
        FrameRGBA out = (t < 0.5f) ? prev : curr; out.origin = FrameOrigin::Generated;
        out.timestamp_us = prev.timestamp_us + int64_t((curr.timestamp_us - prev.timestamp_us) * t); return out;
    }
    const uint32_t w = prev.width, h = prev.height;
    FrameRGBA out = FrameRGBA::create(w, h, curr.frame_index, prev.timestamp_us + int64_t((curr.timestamp_us - prev.timestamp_us) * t));
    out.origin = FrameOrigin::Generated;

    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const size_t idx = size_t(y) * w + x;
            uint8_t* dst = &out.pixels[idx * 4];
            if (params.preserve_static_ui && flow.occlusion_mask[idx] == 3) {
                const uint8_t* src = (t < 0.5f) ? &prev.pixels[idx * 4] : &curr.pixels[idx * 4];
                dst[0] = src[0]; dst[1] = src[1]; dst[2] = src[2]; dst[3] = 255; continue;
            }
            float mx = float(x), my = float(y);
            if (std::abs(t - 0.5f) > 0.02f) {
                const auto v0 = flow.vectors[idx];
                mx = std::clamp(float(x) + (0.5f - t) * v0.dx, 0.0f, float(w - 1));
                my = std::clamp(float(y) + (0.5f - t) * v0.dy, 0.0f, float(h - 1));
                const auto v1 = sample_flow_bilinear(flow, mx, my);
                mx = std::clamp(float(x) + (0.5f - t) * v1.dx, 0.0f, float(w - 1));
                my = std::clamp(float(y) + (0.5f - t) * v1.dy, 0.0f, float(h - 1));
            }
            const auto mv = sample_flow_bilinear(flow, mx, my);
            const size_t mid_idx = size_t(std::lround(my)) * w + size_t(std::lround(mx));
            const float conf = flow.confidence[mid_idx]; const uint8_t occ = flow.occlusion_mask[mid_idx];

            const float px = float(x) - t * mv.dx, py = float(y) - t * mv.dy;
            const float cx = float(x) + (1.0f - t) * mv.dx, cy = float(y) + (1.0f - t) * mv.dy;
            const bool prev_oob = (px < 0.f || px > float(w - 1) || py < 0.f || py > float(h - 1));
            const bool curr_oob = (cx < 0.f || cx > float(w - 1) || cy < 0.f || cy > float(h - 1));

            float c_prev[4], c_curr[4];
            sample_rgba_bilinear(prev, px, py, c_prev);
            sample_rgba_bilinear(curr, cx, cy, c_curr);

            float w_curr = t;
            if (prev_oob && !curr_oob) w_curr = 1.0f;
            else if (curr_oob && !prev_oob) w_curr = 0.0f;
            else if (occ == 1) w_curr = t * 0.15f;
            else if (occ == 2) w_curr = 1.0f - (1.0f - t) * 0.15f;
            const float w_prev = 1.0f - w_curr;

            float warped[3];
            for (int c = 0; c < 3; ++c) warped[c] = w_prev * c_prev[c] + w_curr * c_curr[c];

            const float dr = (c_prev[0] - c_curr[0]) / 255.f, dg = (c_prev[1] - c_curr[1]) / 255.f, db = (c_prev[2] - c_curr[2]) / 255.f;
            const float ghost_conf = std::clamp(std::exp(-std::sqrt(dr*dr + dg*dg + db*db) * 3.8f), 0.f, 1.f);
            const float eff_conf = (prev_oob ^ curr_oob) ? conf : std::min(conf, ghost_conf);

            if (eff_conf < params.confidence_threshold) {
                const float blend = std::clamp(eff_conf / std::max(0.01f, params.confidence_threshold), 0.f, 1.f);
                const uint8_t* ref = (t < 0.5f) ? &prev.pixels[idx * 4] : &curr.pixels[idx * 4];
                for (int c = 0; c < 3; ++c) {
                    const float fb = (occ == 1) ? c_prev[c] : ((occ == 2) ? c_curr[c] : float(ref[c]));
                    dst[c] = uint8_t(std::clamp(std::lround(blend * warped[c] + (1.f - blend) * fb), 0L, 255L));
                }
            } else {
                for (int c = 0; c < 3; ++c) dst[c] = uint8_t(std::clamp(std::lround(warped[c]), 0L, 255L));
            }
            dst[3] = 255;
        }
    }
    return out;
}

double FrameInterpolator::compute_psnr(const FrameRGBA& a, const FrameRGBA& b) {
    if (!a.valid() || !b.valid() || a.width != b.width || a.height != b.height) return 0.0;
    const size_t n = size_t(a.width) * a.height; double mse = 0.0;
    for (size_t i = 0; i < n; ++i) for (int c = 0; c < 3; ++c) { double d = double(a.pixels[i*4+c]) - double(b.pixels[i*4+c]); mse += d*d; }
    mse /= double(n * 3);
    return (mse < 1e-12) ? 100.0 : 10.0 * std::log10((255.0 * 255.0) / mse);
}

double FrameInterpolator::compute_ssim(const FrameRGBA& a, const FrameRGBA& b) {
    if (!a.valid() || !b.valid() || a.width != b.width || a.height != b.height) return 0.0;
    const auto la = OpticalFlowEngine::extract_luma(a), lb = OpticalFlowEngine::extract_luma(b);
    const uint32_t w = a.width, h = a.height, step = 8;
    const double c1 = 0.0001, c2 = 0.0009; double sum = 0.0; uint64_t blks = 0;
    for (uint32_t by = 0; by + step <= h; by += step) for (uint32_t bx = 0; bx + step <= w; bx += step) {
        double ma = 0.0, mb = 0.0;
        for (uint32_t y = by; y < by + step; ++y) for (uint32_t x = bx; x < bx + step; ++x) { ma += la[y*w+x]; mb += lb[y*w+x]; }
        ma /= 64.0; mb /= 64.0; double va = 0.0, vb = 0.0, cov = 0.0;
        for (uint32_t y = by; y < by + step; ++y) for (uint32_t x = bx; x < bx + step; ++x) {
            double da = la[y*w+x] - ma, db = lb[y*w+x] - mb; va += da*da; vb += db*db; cov += da*db;
        }
        va /= 64.0; vb /= 64.0; cov /= 64.0;
        double den = (ma*ma + mb*mb + c1) * (va + vb + c2);
        sum += (den > 0.0) ? ((2.0*ma*mb + c1)*(2.0*cov + c2) / den) : 1.0; ++blks;
    }
    return blks ? (sum / double(blks)) : 1.0;
}
} // namespace qfg
