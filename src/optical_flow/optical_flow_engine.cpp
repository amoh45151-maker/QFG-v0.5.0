#include "optical_flow/optical_flow_engine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace qfg {

std::vector<float> OpticalFlowEngine::extract_luma(const FrameRGBA& frame) {
    const size_t n = static_cast<size_t>(frame.width) * frame.height;
    std::vector<float> luma(n, 0.0f);
    const uint8_t* p = frame.pixels.data();
    for (size_t i = 0; i < n; ++i) {
        const float r = static_cast<float>(p[i * 4 + 0]) / 255.0f;
        const float g = static_cast<float>(p[i * 4 + 1]) / 255.0f;
        const float b = static_cast<float>(p[i * 4 + 2]) / 255.0f;
        luma[i] = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    }
    return luma;
}

float OpticalFlowEngine::compute_mean_abs_diff(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.empty() || a.size() != b.size()) return 1.0f;
    double sum = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        sum += std::abs(a[i] - b[i]);
    }
    return static_cast<float>(sum / static_cast<double>(a.size()));
}

std::vector<OpticalFlowEngine::LumaLevel> OpticalFlowEngine::build_pyramid(
    const std::vector<float>& base_luma, uint32_t width, uint32_t height, int levels) {
    std::vector<LumaLevel> pyr;
    levels = std::clamp(levels, 1, 4);
    pyr.push_back(LumaLevel{width, height, base_luma});

    for (int l = 1; l < levels; ++l) {
        const auto& prev = pyr.back();
        if (prev.width < 16 || prev.height < 16) break;
        LumaLevel next;
        next.width  = std::max(1u, prev.width / 2);
        next.height = std::max(1u, prev.height / 2);
        next.data.assign(static_cast<size_t>(next.width) * next.height, 0.0f);

        for (uint32_t y = 0; y < next.height; ++y) {
            const uint32_t sy0 = std::min(y * 2, prev.height - 1);
            const uint32_t sy1 = std::min(y * 2 + 1, prev.height - 1);
            for (uint32_t x = 0; x < next.width; ++x) {
                const uint32_t sx0 = std::min(x * 2, prev.width - 1);
                const uint32_t sx1 = std::min(x * 2 + 1, prev.width - 1);
                next.data[y * next.width + x] = 0.25f * (
                    prev.data[sy0 * prev.width + sx0] +
                    prev.data[sy0 * prev.width + sx1] +
                    prev.data[sy1 * prev.width + sx0] +
                    prev.data[sy1 * prev.width + sx1]
                );
            }
        }
        pyr.push_back(std::move(next));
    }
    return pyr;
}

float OpticalFlowEngine::sample_bilinear(const LumaLevel& lvl, float x, float y) {
    x = std::clamp(x, 0.0f, static_cast<float>(lvl.width - 1));
    y = std::clamp(y, 0.0f, static_cast<float>(lvl.height - 1));
    const uint32_t x0 = static_cast<uint32_t>(std::floor(x));
    const uint32_t y0 = static_cast<uint32_t>(std::floor(y));
    const uint32_t x1 = std::min(x0 + 1, lvl.width - 1);
    const uint32_t y1 = std::min(y0 + 1, lvl.height - 1);
    const float fx = x - static_cast<float>(x0);
    const float fy = y - static_cast<float>(y0);

    const float v00 = lvl.data[y0 * lvl.width + x0];
    const float v10 = lvl.data[y0 * lvl.width + x1];
    const float v01 = lvl.data[y1 * lvl.width + x0];
    const float v11 = lvl.data[y1 * lvl.width + x1];

    const float top = v00 + (v10 - v00) * fx;
    const float bot = v01 + (v11 - v01) * fx;
    return top + (bot - top) * fy;
}

void OpticalFlowEngine::median_filter_3x3(std::vector<MotionVector2D>& flow, uint32_t w, uint32_t h) {
    if (w < 3 || h < 3) return;
    const auto copy = flow;
    std::array<float, 9> xs{}, ys{};
    for (uint32_t y = 1; y + 1 < h; ++y) {
        for (uint32_t x = 1; x + 1 < w; ++x) {
            int k = 0;
            for (int dy = -1; dy <= 1; ++dy) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const auto& mv = copy[(y + dy) * w + (x + dx)];
                    xs[k] = mv.dx;
                    ys[k] = mv.dy;
                    ++k;
                }
            }
            std::nth_element(xs.begin(), xs.begin() + 4, xs.end());
            std::nth_element(ys.begin(), ys.begin() + 4, ys.end());
            flow[y * w + x] = {xs[4], ys[4]};
        }
    }
}

std::vector<MotionVector2D> OpticalFlowEngine::estimate_bilateral_midpoint(
    const std::vector<LumaLevel>& pyr_a,
    const std::vector<LumaLevel>& pyr_b,
    float alpha,
    int search_radius,
    int block_radius) {

    const int num_levels = static_cast<int>(pyr_a.size());
    const float t = std::clamp(alpha, 0.05f, 0.95f);
    std::vector<MotionVector2D> flow;

    for (int lvl_idx = num_levels - 1; lvl_idx >= 0; --lvl_idx) {
        const auto& a = pyr_a[lvl_idx];
        const auto& b = pyr_b[lvl_idx];
        const size_t n = static_cast<size_t>(a.width) * a.height;

        std::vector<MotionVector2D> init_flow(n, {0.0f, 0.0f});
        if (lvl_idx < num_levels - 1 && !flow.empty()) {
            const auto& coarse = pyr_a[lvl_idx + 1];
            const float sx = static_cast<float>(coarse.width)  / static_cast<float>(a.width);
            const float sy = static_cast<float>(coarse.height) / static_cast<float>(a.height);
            for (uint32_t y = 0; y < a.height; ++y) {
                const float fy_full = std::clamp((static_cast<float>(y) + 0.5f) * sy - 0.5f, 0.0f, static_cast<float>(coarse.height - 1));
                const uint32_t y0 = static_cast<uint32_t>(std::floor(fy_full));
                const uint32_t y1 = std::min(y0 + 1, coarse.height - 1);
                const float wy = fy_full - static_cast<float>(y0);
                for (uint32_t x = 0; x < a.width; ++x) {
                    const float fx_full = std::clamp((static_cast<float>(x) + 0.5f) * sx - 0.5f, 0.0f, static_cast<float>(coarse.width - 1));
                    const uint32_t x0 = static_cast<uint32_t>(std::floor(fx_full));
                    const uint32_t x1 = std::min(x0 + 1, coarse.width - 1);
                    const float wx = fx_full - static_cast<float>(x0);
                    const auto& m00 = flow[y0 * coarse.width + x0];
                    const auto& m10 = flow[y0 * coarse.width + x1];
                    const auto& m01 = flow[y1 * coarse.width + x0];
                    const auto& m11 = flow[y1 * coarse.width + x1];
                    const float dx = ((m00.dx + (m10.dx - m00.dx) * wx) * (1.0f - wy) +
                                      (m01.dx + (m11.dx - m01.dx) * wx) * wy) * 2.0f;
                    const float dy = ((m00.dy + (m10.dy - m00.dy) * wx) * (1.0f - wy) +
                                      (m01.dy + (m11.dy - m01.dy) * wx) * wy) * 2.0f;
                    init_flow[y * a.width + x] = {dx, dy};
                }
            }
        }

        const int scale_div = 1 << lvl_idx;
        const int radius = (lvl_idx == num_levels - 1) ? std::max(2, (search_radius + scale_div - 1) / scale_div + 1) : 2;
        const int br = std::max(1, block_radius);
        std::vector<MotionVector2D> refined(n, {0.0f, 0.0f});

        for (uint32_t y = 0; y < a.height; ++y) {
            for (uint32_t x = 0; x < a.width; ++x) {
                const auto base_mv = init_flow[y * a.width + x];
                float best_dx = base_mv.dx;
                float best_dy = base_mv.dy;
                float best_cost = std::numeric_limits<float>::max();

                // Bilateral midpoint search: compare patch in prev around (x - t*v)
                // against patch in curr around (x + (1-t)*v)
                const bool coarse_half = (lvl_idx == num_levels - 1);
                const int steps_per_px = coarse_half ? 2 : 1;
                const float step_sz    = coarse_half ? 0.5f : 1.0f;
                const int r_steps      = radius * steps_per_px;
                for (int ody = -r_steps; ody <= r_steps; ++ody) {
                    for (int odx = -r_steps; odx <= r_steps; ++odx) {
                        const float cand_dx = base_mv.dx + static_cast<float>(odx) * step_sz;
                        const float cand_dy = base_mv.dy + static_cast<float>(ody) * step_sz;

                        float sad = 0.0f;
                        int valid_cnt = 0;
                        int oob_cnt = 0;

                        for (int py = -br; py <= br; ++py) {
                            const float y_mid = static_cast<float>(y) + static_cast<float>(py);
                            const float ay = y_mid - t * cand_dy;
                            const float by = y_mid + (1.0f - t) * cand_dy;
                            for (int px = -br; px <= br; ++px) {
                                const float x_mid = static_cast<float>(x) + static_cast<float>(px);
                                const float ax = x_mid - t * cand_dx;
                                const float bx = x_mid + (1.0f - t) * cand_dx;

                                const bool a_in = (ax >= 0.0f && ax <= static_cast<float>(a.width - 1) &&
                                                   ay >= 0.0f && ay <= static_cast<float>(a.height - 1));
                                const bool b_in = (bx >= 0.0f && bx <= static_cast<float>(b.width - 1) &&
                                                   by >= 0.0f && by <= static_cast<float>(b.height - 1));
                                if (a_in && b_in) {
                                    const float va = sample_bilinear(a, ax, ay);
                                    const float vb = sample_bilinear(b, bx, by);
                                    sad += std::abs(va - vb);
                                    ++valid_cnt;
                                } else {
                                    ++oob_cnt;
                                }
                            }
                        }

                        if (valid_cnt == 0) continue;
                        // Slight penalty for partial out-of-bounds patches prevents false border clamping matches
                        const float mean_sad = sad / static_cast<float>(valid_cnt);
                        const float oob_pen  = 0.004f * static_cast<float>(oob_cnt) / static_cast<float>(valid_cnt + oob_cnt);
                        const float reg_w    = (lvl_idx == num_levels - 1) ? 0.0018f : 0.0002f;
                        const float reg      = reg_w * (std::abs(cand_dx) + std::abs(cand_dy));
                        const float cost     = mean_sad + oob_pen + reg;

                        if (cost < best_cost) {
                            best_cost = cost;
                            best_dx = cand_dx;
                            best_dy = cand_dy;
                        }
                    }
                }

                // Sub-pixel bilateral Lucas-Kanade refinement at EVERY pyramid level
                for (int lk_iter = 0; lk_iter < (lvl_idx == 0 ? 2 : 1); ++lk_iter) {
                    float s_ix2 = 0.0f, s_iy2 = 0.0f, s_ixiy = 0.0f;
                    float s_ixit = 0.0f, s_iyit = 0.0f;
                    for (int py = -1; py <= 1; ++py) {
                        for (int px = -1; px <= 1; ++px) {
                            const float xm = static_cast<float>(x + px);
                            const float ym = static_cast<float>(y + py);
                            const float ax = xm - t * best_dx;
                            const float ay = ym - t * best_dy;
                            const float bx = xm + (1.0f - t) * best_dx;
                            const float by = ym + (1.0f - t) * best_dy;
                            if (ax < 1.0f || ax > a.width - 2.0f || ay < 1.0f || ay > a.height - 2.0f ||
                                bx < 1.0f || bx > b.width - 2.0f || by < 1.0f || by > b.height - 2.0f) {
                                continue;
                            }
                            const float va = sample_bilinear(a, ax, ay);
                            const float vb = sample_bilinear(b, bx, by);
                            const float ix = 0.25f * ((sample_bilinear(a, ax + 1.0f, ay) - sample_bilinear(a, ax - 1.0f, ay)) +
                                                      (sample_bilinear(b, bx + 1.0f, by) - sample_bilinear(b, bx - 1.0f, by)));
                            const float iy = 0.25f * ((sample_bilinear(a, ax, ay + 1.0f) - sample_bilinear(a, ax, ay - 1.0f)) +
                                                      (sample_bilinear(b, bx, by + 1.0f) - sample_bilinear(b, bx, by - 1.0f)));
                            const float it = vb - va;
                            s_ix2  += ix * ix;
                            s_iy2  += iy * iy;
                            s_ixiy += ix * iy;
                            s_ixit += ix * it;
                            s_iyit += iy * it;
                        }
                    }
                    const float det = s_ix2 * s_iy2 - s_ixiy * s_ixiy;
                    if (det > 1e-4f) {
                        const float sub_dx = (-s_iy2 * s_ixit + s_ixiy * s_iyit) / det;
                        const float sub_dy = ( s_ixiy * s_ixit - s_ix2 * s_iyit) / det;
                        best_dx += std::clamp(sub_dx, -0.5f, 0.5f);
                        best_dy += std::clamp(sub_dy, -0.5f, 0.5f);
                    }
                }

                refined[y * a.width + x] = {best_dx, best_dy};
            }
        }

        // Edge-preserving 3x3 median filter removes outlier vectors without smearing object boundaries
        median_filter_3x3(refined, a.width, a.height);
        if (lvl_idx == num_levels - 1) median_filter_3x3(refined, a.width, a.height);
        flow = std::move(refined);
    }

    return flow;
}

FlowField OpticalFlowEngine::estimate(const FrameRGBA& prev, const FrameRGBA& curr, const OpticalFlowParams& params) const {
    FlowField result;
    if (!prev.valid() || !curr.valid() || prev.width != curr.width || prev.height != curr.height) {
        return result;
    }

    const uint32_t w = prev.width;
    const uint32_t h = prev.height;
    const size_t n = static_cast<size_t>(w) * h;

    result.width  = w;
    result.height = h;
    result.vectors.assign(n, {0.0f, 0.0f});
    result.confidence.assign(n, 0.0f);
    result.occlusion_mask.assign(n, 0);

    const auto luma_prev = extract_luma(prev);
    const auto luma_curr = extract_luma(curr);
    const float raw_mad  = compute_mean_abs_diff(luma_prev, luma_curr);

    // 16-bin normalized luma histogram L1 distance (motion-invariant scene cut detector)
    float hist_a[16] = {0.0f};
    float hist_b[16] = {0.0f};
    const float inv_n = 1.0f / static_cast<float>(n);
    for (size_t i = 0; i < n; ++i) {
        hist_a[std::clamp(static_cast<int>(luma_prev[i] * 15.999f), 0, 15)] += inv_n;
        hist_b[std::clamp(static_cast<int>(luma_curr[i] * 15.999f), 0, 15)] += inv_n;
    }
    float hist_l1 = 0.0f;
    for (int b = 0; b < 16; ++b) hist_l1 += std::abs(hist_a[b] - hist_b[b]);
    hist_l1 *= 0.5f;

    result.scene_diff_score = std::min(raw_mad, hist_l1);
    if (hist_l1 >= std::max(params.scene_cut_thresh, 0.35f) && raw_mad >= params.scene_cut_thresh) {
        result.scene_cut_detected = true;
        result.mean_confidence = 0.0f;
        return result;
    }

    const float t = std::clamp(params.alpha, 0.05f, 0.95f);
    const auto pyr_prev = build_pyramid(luma_prev, w, h, params.pyramid_levels);
    const auto pyr_curr = build_pyramid(luma_curr, w, h, params.pyramid_levels);

    result.vectors = estimate_bilateral_midpoint(pyr_prev, pyr_curr, t, params.search_radius, params.block_radius);

    // First pass: evaluate photometric match confidence and detect static UI / disocclusions
    std::vector<uint8_t> reliable(n, 0);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;

            // Static crisp UI / HUD / crosshair protection
            if (params.detect_static_ui && x > 0 && x + 1 < w && y > 0 && y + 1 < h) {
                const float direct_diff = std::abs(luma_prev[idx] - luma_curr[idx]);
                const float gx = std::abs(luma_prev[idx + 1] - luma_prev[idx - 1]);
                const float gy = std::abs(luma_prev[idx + w] - luma_prev[idx - w]);
                if (direct_diff < 0.015f && (gx + gy) > 0.25f) {
                    result.vectors[idx] = {0.0f, 0.0f};
                    result.confidence[idx] = 1.0f;
                    result.occlusion_mask[idx] = 3; // static_ui
                    reliable[idx] = 1;
                    continue;
                }
            }

            const auto& mv = result.vectors[idx];
            const float ax = static_cast<float>(x) - t * mv.dx;
            const float ay = static_cast<float>(y) - t * mv.dy;
            const float bx = static_cast<float>(x) + (1.0f - t) * mv.dx;
            const float by = static_cast<float>(y) + (1.0f - t) * mv.dy;

            const bool a_in = (ax >= 0.0f && ax <= static_cast<float>(w - 1) &&
                               ay >= 0.0f && ay <= static_cast<float>(h - 1));
            const bool b_in = (bx >= 0.0f && bx <= static_cast<float>(w - 1) &&
                               by >= 0.0f && by <= static_cast<float>(h - 1));

            if (a_in && b_in) {
                const float va = sample_bilinear(pyr_prev[0], ax, ay);
                const float vb = sample_bilinear(pyr_curr[0], bx, by);
                const float err = std::abs(va - vb);
                const float conf = std::clamp(std::exp(-err * 7.5f), 0.0f, 1.0f);
                result.confidence[idx] = conf;
                if (conf >= 0.70f) {
                    reliable[idx] = 1;
                } else {
                    // Occlusion / disocclusion classification via residual comparison
                    const float diff_to_prev = std::abs(va - luma_prev[idx]);
                    const float diff_to_curr = std::abs(vb - luma_curr[idx]);
                    result.occlusion_mask[idx] = (diff_to_prev < diff_to_curr) ? 1 : 2;
                }
            } else {
                // Border pixel whose counterpart left/entered the frame
                result.confidence[idx] = 0.0f;
                result.occlusion_mask[idx] = (!a_in && b_in) ? 2 : 1;
            }
        }
    }

    // Second pass: propagate nearest high-confidence interior motion vector to border
    // disocclusion bands so camera pans entering/leaving screen edges reconstruct cleanly
    const int margin = std::min<int>(12, std::min<int>(w, h) / 4);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const size_t idx = static_cast<size_t>(y) * w + x;
            if (reliable[idx] || result.occlusion_mask[idx] == 3) continue;

            const bool near_border = (static_cast<int>(x) < margin || static_cast<int>(x) >= static_cast<int>(w) - margin ||
                                      static_cast<int>(y) < margin || static_cast<int>(y) >= static_cast<int>(h) - margin);
            if (!near_border) continue;

            // Step inward toward center to borrow the true border flow
            const int sx = (static_cast<int>(x) < margin) ? 1 : ((static_cast<int>(x) >= static_cast<int>(w) - margin) ? -1 : 0);
            const int sy = (static_cast<int>(y) < margin) ? 1 : ((static_cast<int>(y) >= static_cast<int>(h) - margin) ? -1 : 0);
            for (int step = 1; step <= margin + 2; ++step) {
                const int nx = std::clamp(static_cast<int>(x) + sx * step, 0, static_cast<int>(w) - 1);
                const int ny = std::clamp(static_cast<int>(y) + sy * step, 0, static_cast<int>(h) - 1);
                const size_t nidx = static_cast<size_t>(ny) * w + static_cast<size_t>(nx);
                if (reliable[nidx] && result.occlusion_mask[nidx] != 3) {
                    result.vectors[idx] = result.vectors[nidx];
                    result.confidence[idx] = 0.85f;
                    break;
                }
            }
        }
    }

    double conf_sum = 0.0;
    size_t low_conf_pixels = 0;
    for (size_t i = 0; i < n; ++i) {
        conf_sum += result.confidence[i];
        if (result.confidence[i] < 0.35f) ++low_conf_pixels;
    }
    result.mean_confidence = static_cast<float>(conf_sum / static_cast<double>(n));

    if (static_cast<double>(low_conf_pixels) / static_cast<double>(n) > 0.75 && hist_l1 > 0.20f) {
        result.scene_cut_detected = true;
    }

    return result;
}

} // namespace qfg
