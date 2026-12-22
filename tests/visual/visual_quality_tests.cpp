#include "../unit/test_framework.hpp"
#include "optical_flow/optical_flow_engine.hpp"
#include "interpolation/frame_interpolator.hpp"
#include "frame_generation/frame_generation_engine.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>

namespace qfg::test {
namespace {
FrameRGBA render_textured_scene(uint32_t w, uint32_t h, float shift_x, float shift_y, bool static_hud = false) {
    FrameRGBA f = FrameRGBA::create(w, h);
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            const float sx = float(x) - shift_x, sy = float(y) - shift_y;
            const float r = 0.5f + 0.4f * std::sin(sx * 0.22f) * std::cos(sy * 0.18f);
            const float g = 0.5f + 0.4f * std::sin((sx + sy) * 0.15f);
            const float b = 0.4f + 0.35f * std::cos(sx * 0.12f - sy * 0.20f);
            uint8_t* p = &f.pixels[(size_t(y) * w + x) * 4];
            p[0] = uint8_t(std::clamp(r * 255.f, 0.f, 255.f));
            p[1] = uint8_t(std::clamp(g * 255.f, 0.f, 255.f));
            p[2] = uint8_t(std::clamp(b * 255.f, 0.f, 255.f));
            p[3] = 255;
            if (static_hud && ((x >= 8 && x <= 28 && (y == 10 || y == 11 || y == 18 || y == 19)) ||
                               (y >= 10 && y <= 19 && (x == 8 || x == 9 || x == 27 || x == 28)))) {
                p[0] = p[1] = p[2] = p[3] = 255;
            }
        }
    }
    return f;
}

FrameRGBA render_moving_object(uint32_t w, uint32_t h, float ox, float oy) {
    FrameRGBA f = FrameRGBA::create(w, h);
    for (uint32_t y = 0; y < h; ++y) for (uint32_t x = 0; x < w; ++x) {
        uint8_t* p = &f.pixels[(size_t(y) * w + x) * 4];
        p[0] = uint8_t(30 + ((x * 2) % 40)); p[1] = uint8_t(45 + ((y * 2) % 40)); p[2] = uint8_t(65 + ((x + y) % 35)); p[3] = 255;
        float dx = float(x) - ox, dy = float(y) - oy;
        if (dx * dx + dy * dy <= 196.f) { p[0] = uint8_t(220 - std::abs(dx) * 3.f); p[1] = uint8_t(120 + dy * 4.f); p[2] = 50; }
    }
    return f;
}

std::string fmt(double psnr, double ssim) {
    std::ostringstream o; o << std::fixed << std::setprecision(2) << "PSNR=" << psnr << " dB, SSIM=" << std::setprecision(4) << ssim; return o.str();
}
} // namespace

void run_visual_quality_tests() {
    std::cout << "\n=== [2/3] VISUAL QUALITY TESTS (PSNR / SSIM) ===\n";
    OpticalFlowEngine flow_eng; FrameInterpolator interp;
    OpticalFlowParams ofp; ofp.pyramid_levels = 3; ofp.search_radius = 6; ofp.alpha = 0.5f;
    InterpolationParams ip{0.5f, 0.40f, true};
    const uint32_t W = 96, H = 64;

    {
        auto f0 = render_textured_scene(W, H, 0.f, 0.f), gt = render_textured_scene(W, H, 4.f, 0.f), f1 = render_textured_scene(W, H, 8.f, 0.f);
        auto gen = interp.synthesize(f0, f1, flow_eng.estimate(f0, f1, ofp), ip);
        FrameRGBA naive = FrameRGBA::create(W, H);
        for (size_t i = 0; i < naive.pixels.size(); ++i) naive.pixels[i] = uint8_t((int(f0.pixels[i]) + int(f1.pixels[i])) / 2);
        double pg = FrameInterpolator::compute_psnr(gen, gt), sg = FrameInterpolator::compute_ssim(gen, gt), pn = FrameInterpolator::compute_psnr(naive, gt);
        expect_true(pg > pn + 4.0 && sg > 0.90, "Visual::horizontal_motion_8px_beats_blend", fmt(pg, sg) + " vs naive " + std::to_string(pn).substr(0,5) + " dB");
    }
    {
        auto f0 = render_textured_scene(W, H, 0.f, 0.f), gt = render_textured_scene(W, H, 0.f, 3.f), f1 = render_textured_scene(W, H, 0.f, 6.f);
        auto gen = interp.synthesize(f0, f1, flow_eng.estimate(f0, f1, ofp), ip);
        double p = FrameInterpolator::compute_psnr(gen, gt), s = FrameInterpolator::compute_ssim(gen, gt);
        expect_true(p > 26.0 && s > 0.90, "Visual::vertical_motion_6px", fmt(p, s));
    }
    {
        auto f0 = render_moving_object(W, H, 36.f, 32.f), gt = render_moving_object(W, H, 40.f, 32.f), f1 = render_moving_object(W, H, 44.f, 32.f);
        auto gen = interp.synthesize(f0, f1, flow_eng.estimate(f0, f1, ofp), ip);
        double p = FrameInterpolator::compute_psnr(gen, gt), s = FrameInterpolator::compute_ssim(gen, gt);
        expect_true(p > 24.0 && s > 0.88, "Visual::moving_object_occlusion", fmt(p, s));
    }
    {
        auto f0 = FrameRGBA::create(W, H), f1 = FrameRGBA::create(W, H);
        std::fill(f0.pixels.begin(), f0.pixels.end(), 25); std::fill(f1.pixels.begin(), f1.pixels.end(), 230);
        auto flow = flow_eng.estimate(f0, f1, ofp);
        auto gen = interp.synthesize(f0, f1, flow, ip);
        expect_true(flow.scene_cut_detected && FrameInterpolator::compute_psnr(gen, f1) > 90.0, "Visual::scene_cut_clean_rejection", "no ghost blend");
    }
    {
        auto f0 = render_textured_scene(W, H, 0.f, 0.f, true), gt = render_textured_scene(W, H, 3.f, 0.f, true), f1 = render_textured_scene(W, H, 6.f, 0.f, true);
        ofp.detect_static_ui = true; ip.preserve_static_ui = true;
        auto gen = interp.synthesize(f0, f1, flow_eng.estimate(f0, f1, ofp), ip);
        const uint8_t* hud = &gen.pixels[(10 * W + 8) * 4];
        double p = FrameInterpolator::compute_psnr(gen, gt), s = FrameInterpolator::compute_ssim(gen, gt);
        expect_true(hud[0] == 255 && hud[1] == 255 && s > 0.90, "Visual::static_hud_preservation", fmt(p, s));
    }
    {
        FrameGenerationEngine eng; FrameGenConfig fg; fg.enabled = true; fg.ratio = GenerationRatio::X3; fg.dynamic_overload_guard = false;
        eng.set_config(fg, ImageEnhancer::config_from_preset(QualityPreset::Balanced), 144.0);
        auto f0 = render_textured_scene(64, 48, 0.f, 0.f), f1 = render_textured_scene(64, 48, 6.f, 0.f);
        f0.timestamp_us = 0; f1.timestamp_us = 16667;
        auto out = eng.process_pair(f0, f1);
        expect_true(out.generated_frames.size() == 2 && out.generated_frames[0].timestamp_us < out.generated_frames[1].timestamp_us,
                    "Visual::3x_generates_2_ordered_intermediates");
    }

    // 7. Diagonal camera pan (+6 px X, +6 px Y)
    {
        auto f0 = render_textured_scene(W, H, 0.f, 0.f), gt = render_textured_scene(W, H, 3.f, 3.f), f1 = render_textured_scene(W, H, 6.f, 6.f);
        auto gen = interp.synthesize(f0, f1, flow_eng.estimate(f0, f1, ofp), ip);
        double p = FrameInterpolator::compute_psnr(gen, gt), s = FrameInterpolator::compute_ssim(gen, gt);
        expect_true(p > 28.0 && s > 0.95, "Visual::diagonal_motion_6x6px", fmt(p, s));
    }
    // 8. 4X experimental generation produces 3 strictly ordered intermediate frames (t=0.25, 0.50, 0.75)
    {
        FrameGenerationEngine eng; FrameGenConfig fg; fg.enabled = true; fg.ratio = GenerationRatio::X4; fg.dynamic_overload_guard = false;
        eng.set_config(fg, ImageEnhancer::config_from_preset(QualityPreset::Balanced), 240.0);
        auto f0 = render_textured_scene(64, 48, 0.f, 0.f), f1 = render_textured_scene(64, 48, 8.f, 0.f);
        f0.timestamp_us = 0; f1.timestamp_us = 16667;
        auto out = eng.process_pair(f0, f1);
        expect_true(out.generated_frames.size() == 3 &&
                    out.generated_frames[0].timestamp_us < out.generated_frames[1].timestamp_us &&
                    out.generated_frames[1].timestamp_us < out.generated_frames[2].timestamp_us,
                    "Visual::4x_generates_3_ordered_intermediates");
    }

    {
        auto f0  = render_textured_scene(W, H, 0.f, 0.f);
        auto gt1 = render_textured_scene(W, H, 3.f, 0.f);
        auto gt2 = render_textured_scene(W, H, 6.f, 0.f);
        auto f1  = render_textured_scene(W, H, 9.f, 0.f);
        auto flow_mid = flow_eng.estimate(f0, f1, ofp);
        auto gen1 = interp.synthesize(f0, f1, flow_mid, {1.f / 3.f, 0.40f, true});
        auto gen2 = interp.synthesize(f0, f1, flow_mid, {2.f / 3.f, 0.40f, true});
        double p1 = FrameInterpolator::compute_psnr(gen1, gt1), s1 = FrameInterpolator::compute_ssim(gen1, gt1);
        double p2 = FrameInterpolator::compute_psnr(gen2, gt2), s2 = FrameInterpolator::compute_ssim(gen2, gt2);
        expect_true(p1 > 34.0 && s1 > 0.99 && p2 > 34.0 && s2 > 0.99,
                    "Visual::3x_advected_ground_truth_alpha_1_3_and_2_3",
                    "t=1/3(" + fmt(p1, s1) + ") t=2/3(" + fmt(p2, s2) + ")");
    }
    {
        auto f0  = render_textured_scene(W, H, 0.f, 0.f);
        auto gt1 = render_textured_scene(W, H, 2.f, 0.f);
        auto gt2 = render_textured_scene(W, H, 4.f, 0.f);
        auto gt3 = render_textured_scene(W, H, 6.f, 0.f);
        auto f1  = render_textured_scene(W, H, 8.f, 0.f);
        auto flow_mid = flow_eng.estimate(f0, f1, ofp);
        auto g1 = interp.synthesize(f0, f1, flow_mid, {0.25f, 0.40f, true});
        auto g2 = interp.synthesize(f0, f1, flow_mid, {0.50f, 0.40f, true});
        auto g3 = interp.synthesize(f0, f1, flow_mid, {0.75f, 0.40f, true});
        double p1 = FrameInterpolator::compute_psnr(g1, gt1);
        double p2 = FrameInterpolator::compute_psnr(g2, gt2);
        double p3 = FrameInterpolator::compute_psnr(g3, gt3);
        expect_true(p1 > 34.0 && p2 > 40.0 && p3 > 34.0,
                    "Visual::4x_advected_ground_truth_all_3_frames",
                    "PSNR=" + std::to_string(int(p1)) + "/" + std::to_string(int(p2)) + "/" + std::to_string(int(p3)) + " dB");
    }
    {
        auto f0  = render_moving_object(W, H, 32.f, 32.f);
        auto gt1 = render_moving_object(W, H, 34.f, 32.f);
        auto gt3 = render_moving_object(W, H, 38.f, 32.f);
        auto f1  = render_moving_object(W, H, 40.f, 32.f);
        auto flow_mid = flow_eng.estimate(f0, f1, ofp);
        auto g1 = interp.synthesize(f0, f1, flow_mid, {0.25f, 0.40f, true});
        auto g3 = interp.synthesize(f0, f1, flow_mid, {0.75f, 0.40f, true});
        double p1 = FrameInterpolator::compute_psnr(g1, gt1), s1 = FrameInterpolator::compute_ssim(g1, gt1);
        double p3 = FrameInterpolator::compute_psnr(g3, gt3), s3 = FrameInterpolator::compute_ssim(g3, gt3);
        expect_true(p1 > 29.0 && s1 > 0.96 && p3 > 29.0 && s3 > 0.96,
                    "Visual::4x_moving_object_advected_boundaries",
                    "t=0.25(" + fmt(p1, s1) + ") t=0.75(" + fmt(p3, s3) + ")");
    }
    {
        auto f0 = render_textured_scene(W, H, 0.f, 0.f);
        auto f1 = render_textured_scene(W, H, 10.f, 0.f);
        auto flow = flow_eng.estimate(f0, f1, ofp);
        expect_true(!flow.scene_cut_detected && flow.mean_confidence > 0.75f,
                    "Visual::fast_pan_10px_no_false_scene_cut",
                    "mean_conf=" + std::to_string(flow.mean_confidence).substr(0, 4));
    }
}
} // namespace qfg::test
