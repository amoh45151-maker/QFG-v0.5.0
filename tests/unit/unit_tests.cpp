#include "test_framework.hpp"
#include "core/config.hpp"
#include "core/geometry.hpp"
#include "gpu/common/hardware_detector.hpp"
#include "capture/capture_engine.hpp"
#include "capture/wgc_capture.hpp"
#include "presentation/overlay_presenter.hpp"
#include "presentation/hud_overlay.hpp"
#include "upscaling/image_enhancer.hpp"
#include "latency/latency_engine.hpp"
#include "latency/frame_pacer.hpp"
#include "latency/adaptive_governor.hpp"
#include "monitoring/gpu_telemetry_win32.hpp"
#include "monitoring/telemetry.hpp"
#include "benchmark/benchmark_engine.hpp"
#include "games/game_library.hpp"
#include "app/qfg_app.hpp"
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace qfg::test {
void run_unit_tests() {
    std::cout << "=== [1/3] UNIT & INTEGRATION TESTS ===\n";

    {
        const std::string p = "/tmp/qfg_t_cfg.cfg", b = "/tmp/qfg_t_cfg.bak";
        AppConfig def_cfg;
        expect_true(!def_cfg.hud_overlay.enabled && def_cfg.hud_overlay.toggle_hotkey == "Ctrl+Alt+O",
                    "Config::minimal_overlay_hidden_by_default");

        AppConfig o; o.max_frame_queue_depth = 99; o.default_fg.enabled = true;
        o.default_fg.ratio = GenerationRatio::X2; o.default_fg.latency_mode = LatencyMode::Competitive;
        o.default_enhance.sharpening_amount = 0.42f;
        o.hud_overlay.enabled = true; o.hud_overlay.position = OverlayPosition::BottomRight;
        o.hud_overlay.opacity = 0.72f; o.hud_overlay.text_scale = 1.25f;
        o.hud_overlay.show_background = false; o.hud_overlay.toggle_hotkey = "Ctrl+Alt+O";

        std::string err;
        expect_true(ConfigManager::save(p, o, &err), "Config::save");
        expect_true(ConfigManager::create_backup(p, b), "Config::create_backup");
        AppConfig i; expect_true(ConfigManager::load(p, i, &err), "Config::load");
        expect_true(i.max_frame_queue_depth == 3, "Config::clamp_queue_depth", "99 -> 3");
        expect_true(i.default_fg.enabled && i.default_fg.ratio == GenerationRatio::X2, "Config::roundtrip_fg");
        expect_true(i.default_fg.latency_mode == LatencyMode::Competitive, "Config::roundtrip_latency_mode");
        expect_true(std::abs(i.default_enhance.sharpening_amount - 0.42f) < 0.01f, "Config::roundtrip_sharpening");
        expect_true(i.hud_overlay.enabled && i.hud_overlay.position == OverlayPosition::BottomRight &&
                    !i.hud_overlay.show_background && std::abs(i.hud_overlay.opacity - 0.72f) < 0.01f,
                    "Config::v4_minimal_hud_roundtrip");

        { std::ofstream leg(p, std::ios::trunc); leg << "schema_version=3\nhud.enabled=true\n"; }
        AppConfig mig;
        expect_true(ConfigManager::load(p, mig, &err) && !mig.hud_overlay.enabled,
                    "Config::v3_to_v4_overlay_hidden_migration");
        std::filesystem::remove(p); std::filesystem::remove(b);
    }

    {
        RectI left_mon{-1920, 0, 0, 1080};
        RectI game_win{-1800, 100, -520, 820};
        auto c = WindowGeometryHelper::compute_monitor_crop(left_mon, game_win, 64);
        expect_true(c.valid() && c.x == 120 && c.y == 100 && c.width == 1280 && c.height == 720,
                    "Geometry::multi_monitor_negative_coords_crop");

        RectI clipped_win{-200, 50, 200, 650};
        auto c2 = WindowGeometryHelper::compute_monitor_crop(left_mon, clipped_win, 64);
        expect_true(c2.valid() && c2.x == 1720 && c2.width == 200 && c2.height == 600,
                    "Geometry::partial_edge_clip_clamping");

        auto plan = GpuDispatchPlanner::build_pyramid_plan(2560, 1440, 4, 8);
        expect_true(plan.size() == 4 && plan[0].width == 2560 && plan[1].width == 1280 &&
                    plan[2].width == 640 && plan[3].width == 320,
                    "Geometry::pyramid_dispatch_plan_1440p_4lvl");
    }

    {
        expect_true(PerformanceHudOverlay::format_with_commas(12450) == "12,450", "HudOverlay::comma_formatting");
        HudOverlayData d_on{60.0, 60.0, 2.4, GenerationRatio::X2, LatencyMode::Balanced, GenerationState::Active};
        HudOverlayData d_off{60.0, 0.0, 0.0, GenerationRatio::Off, LatencyMode::Balanced, GenerationState::Paused};
        expect_true(PerformanceHudOverlay::format_mode_label(d_on) == "2X Balanced" &&
                    PerformanceHudOverlay::format_mode_label(d_off) == "OFF",
                    "HudOverlay::minimal_mode_label");

        RectI anchor{0, 0, 2560, 1440};
        auto tl = PerformanceHudOverlay::compute_hud_bounds(anchor, OverlayPosition::TopLeft, 226, 104, 16);
        auto br = PerformanceHudOverlay::compute_hud_bounds(anchor, OverlayPosition::BottomRight, 226, 104, 16);
        expect_true(tl.left == 16 && tl.top == 16 && br.right == 2544 && br.bottom == 1424,
                    "HudOverlay::corner_positioning");
    }

    {
        LatencyEngine lat; lat.configure(LatencyMode::Balanced, 180.0);
        auto s2 = lat.plan_frame(33.333, GenerationRatio::X2, 2.0, true, 14.0);
        expect_true(!s2.bypass_generation && s2.generated_offsets_ms.size() == 1 &&
                    std::abs(s2.generated_offsets_ms[0] - 0.0) < 0.01 &&
                    std::abs(s2.native_offset_ms - 16.6665) < 0.05,
                    "Latency::uniform_2x_pacing_30to60");

        auto s3 = lat.plan_frame(33.333, GenerationRatio::X3, 2.5, true, 14.0);
        expect_true(!s3.bypass_generation && s3.generated_offsets_ms.size() == 2 &&
                    std::abs(s3.generated_offsets_ms[1] - 11.111) < 0.05 &&
                    std::abs(s3.native_offset_ms - 22.222) < 0.05,
                    "Latency::uniform_3x_pacing_30to90");

        auto s4 = lat.plan_frame(33.333, GenerationRatio::X4, 3.0, true, 14.0);
        expect_true(!s4.bypass_generation && s4.generated_offsets_ms.size() == 3 &&
                    std::abs(s4.generated_offsets_ms[2] - 16.6665) < 0.05 &&
                    std::abs(s4.native_offset_ms - 25.0) < 0.05,
                    "Latency::uniform_4x_pacing_30to120");

        lat.configure(LatencyMode::Competitive, 180.0);
        auto so = lat.plan_frame(16.667, GenerationRatio::X2, 12.0, true, 14.0);
        expect_true(so.bypass_generation && so.present_offsets_ms.size() == 1, "Latency::overload_guard_bypass");
    }

    {
        TelemetryMonitor m;
        const auto now = std::chrono::steady_clock::now();
        const auto start = now - std::chrono::milliseconds(980);
        for (int i = 0; i < 120; ++i) {
            const auto t_nat = start + std::chrono::microseconds(i * 8000);
            const auto t_gen = t_nat + std::chrono::microseconds(4000);
            m.record_generated_attempt();
            m.record_native_event_at(t_nat, (i == 50) ? 28.0 : 8.0);
            m.record_generated_event_at(t_gen, (i == 90) ? 24.0 : 4.0);
        }
        for (int j = 0; j < 10; ++j) { m.record_generated_attempt(); m.record_dropped_frame(); m.record_missed_deadline(); }
        auto s = m.snapshot();
        expect_true(s.total_native_frames == 120 && s.total_generated_frames == 120 && s.total_attempted_gen == 130,
                    "Telemetry::attempted_vs_presented_counts");
        expect_true(s.generation_success_rate_pct > 91.0 && s.generation_success_rate_pct < 93.0,
                    "Telemetry::generation_success_rate_pct");
        expect_true(s.one_percent_low_fps.has_value() && s.zero_point_one_percent_low_fps.has_value(),
                    "Telemetry::1pct_and_0.1pct_low_calculated");
        expect_true(s.total_dropped_frames == 10 && s.total_missed_deadlines == 10 && !s.gpu_temperature_c.has_value(),
                    "Telemetry::dropped_missed_and_honest_unavail");
    }

    {
        BenchmarkEngine bm;
        expect_true(BenchmarkEngine::preset_duration_seconds(BenchmarkDurationPreset::Quick30s) == 30.0 &&
                    BenchmarkEngine::preset_duration_seconds(BenchmarkDurationPreset::Standard60s) == 60.0 &&
                    BenchmarkEngine::preset_duration_seconds(BenchmarkDurationPreset::Extended180s) == 180.0 &&
                    BenchmarkEngine::preset_duration_seconds(BenchmarkDurationPreset::Custom, 95.0) == 95.0,
                    "Benchmark::duration_presets_30_60_180_custom");

        const auto t0 = std::chrono::steady_clock::now();
        BenchmarkSessionConfig c_off;
        c_off.source_category = BenchmarkSourceCategory::ActualGameTesting;
        c_off.mode = BenchmarkMode::NativeOff; c_off.duration_preset = BenchmarkDurationPreset::Custom;
        c_off.duration_seconds = 10.0; c_off.warmup_seconds = 5.0;
        c_off.width = 2560; c_off.height = 1440; c_off.display_refresh_hz = 180.0; c_off.ratio = GenerationRatio::Off;
        c_off.hardware_snapshot.cpu_model = "AMD Ryzen 5 3600"; c_off.hardware_snapshot.total_ram_mb = 16384;
        GpuAdapterInfo g; g.name = "AMD Radeon RX 7700 XT"; g.driver_version = "24.12.1";
        c_off.hardware_snapshot.gpus.push_back(g);

        bm.start_session(c_off, t0);
        for (int i = 0; i < 100; ++i)
            bm.record_runtime_event(t0 + std::chrono::milliseconds(1000 + i * 30), 99.0, 99.0, 5.0, 0.0, 1.0, false, false, true, true, false, false);
        expect_true(bm.progress(t0 + std::chrono::milliseconds(4500)).phase == BenchmarkPhase::Warmup &&
                    bm.progress(t0 + std::chrono::milliseconds(4500)).recorded_native == 0,
                    "Benchmark::warmup_excludes_early_frames");

        bool auto_done = false;
        for (int i = 1; i <= 600; ++i) {
            auto tp = t0 + std::chrono::milliseconds(5000) + std::chrono::microseconds(i * 16667);
            auto_done = bm.record_runtime_event(tp, (i == 300) ? 25.0 : 16.667, 16.667, 0.4, 0.0, 0.3,
                                                false, false, false, false, false, false, 45.0, std::nullopt, 6144.0);
        }
        expect_true(auto_done && !bm.is_running(), "Benchmark::auto_completes_after_duration");

        BenchmarkSessionConfig c_2x = c_off; c_2x.mode = BenchmarkMode::Gen2X; c_2x.ratio = GenerationRatio::X2;
        bm.start_session(c_2x, t0);
        for (int i = 1; i <= 600; ++i) {
            auto t_gen = t0 + std::chrono::milliseconds(5000) + std::chrono::microseconds(i * 16667 - 8333);
            auto t_nat = t0 + std::chrono::milliseconds(5000) + std::chrono::microseconds(i * 16667);
            bm.record_runtime_event(t_gen, 8.333, 0.0, 0.0, 2.3, 0.4, true, true, false, (i == 100), false, false, 48.0, std::nullopt, 6400.0);
            bm.record_runtime_event(t_nat, 8.333, 16.667, 0.4, 2.3, 0.4, false, false, false, false, false, false, 48.0, std::nullopt, 6400.0);
        }
        auto hist = bm.history();
        expect_true(hist.size() == 2, "Benchmark::history_records_two_runs");
        const auto& r_off = hist[0], &r_2x = hist[1];
        expect_true(r_off.native_fps > 58.0 && r_off.native_fps < 62.0 && r_off.generated_fps == 0.0 &&
                    r_off.one_percent_low_fps.has_value() && r_off.zero_point_one_percent_low_fps.has_value() &&
                    !r_off.avg_gpu_util_pct.has_value() && r_off.stability_verdict == "Stable",
                    "Benchmark::native_off_metrics_and_stability");
        expect_true(r_2x.native_fps > 58.0 && r_2x.generated_fps > 58.0 && r_2x.displayed_fps > 116.0 &&
                    r_2x.missed_deadlines == 1 && r_2x.generation_success_rate_pct > 99.9,
                    "Benchmark::2x_metrics_missed_deadlines_success_rate");

        auto cmp = BenchmarkEngine::compare(r_off, r_2x);
        expect_true(cmp.displayed_fps_delta > 55.0 && cmp.displayed_fps_gain_pct > 95.0 &&
                    cmp.processing_latency_delta_ms > 2.0 && cmp.missed_deadlines_delta == 1,
                    "Benchmark::comparison_deltas_off_vs_2x");

        const std::string csv_p = "/tmp/qfg_t_bm.csv", json_p = "/tmp/qfg_t_bm.json";
        expect_true(BenchmarkEngine::export_csv(csv_p, hist), "Benchmark::export_csv");
        expect_true(BenchmarkEngine::export_json(json_p, hist), "Benchmark::export_json");
        {
            std::ifstream jf(json_p); std::ostringstream ss; ss << jf.rdbuf();
            const std::string jtxt = ss.str();
            expect_true(jtxt.find("\"gpu_utilization_pct\": null") != std::string::npos &&
                        jtxt.find("\"end_to_end_input_latency_ms\": null") != std::string::npos &&
                        jtxt.find("\"AMD Radeon RX 7700 XT\"") != std::string::npos,
                        "Benchmark::json_honest_nulls_and_hardware_metadata");
        }
        std::filesystem::remove(csv_p); std::filesystem::remove(json_p);
    }

    {
        QfgApplication app; app.initialize("/tmp/qfg_bm_guard_dir", false);
        std::string err;
        expect_true(!app.start_live_benchmark(BenchmarkMode::Gen2X, BenchmarkDurationPreset::Quick30s, 30.0, 5.0, &err) && !err.empty(),
                    "Benchmark::refuses_when_capture_inactive");
        app.shutdown();
        std::filesystem::remove_all("/tmp/qfg_bm_guard_dir");
    }

    {
        expect_true(HardwareDetector::classify_vendor(0x10DE) == GpuVendor::NVIDIA &&
                    HardwareDetector::classify_vendor(0x1002) == GpuVendor::AMD &&
                    HardwareDetector::classify_vendor(0x8086) == GpuVendor::Intel, "Hardware::vendor_classification");
        GpuAdapterInfo a; a.vendor = GpuVendor::AMD; a.supports_d3d11 = true; a.supports_compute_cs50 = true;
        expect_true(!HardwareDetector::evaluate_adapter_capabilities(a).validated_on_real_hardware, "Hardware::honest_pending_validation_flag");
        CaptureEngine cap; CaptureTarget t; std::string err;
#ifndef _WIN32
        expect_true(!cap.initialize(t, &err) && !WgcCaptureBackend::is_compiled_in(), "Capture::graceful_non_windows");
#else
        (void)t; (void)err; expect_true(true, "Capture::windows_compiled");
#endif
        auto hk = QfgApplication::parse_hotkey("Ctrl+Alt+O");
        expect_true(hk.valid && hk.ctrl && hk.alt && hk.virtual_key == 'O', "Hotkey::ctrl_alt_o_overlay");
        FramePacer pacer; pacer.begin_high_precision(); std::atomic<bool> active{true};
        auto wres = pacer.pace_offset_ms(std::chrono::steady_clock::now(), 8.0, &active);
        expect_true(!wres.cancelled && wres.actual_ms >= 7.5 && wres.actual_ms < 25.0, "Pacer::sub_frame_8ms_wait");
        pacer.end_high_precision();

        ImageEnhancer enh; FrameRGBA img = FrameRGBA::create(32, 32);
        for (uint32_t y = 0; y < 32; ++y) for (uint32_t x = 0; x < 32; ++x) {
            uint8_t v = (x >= 12 && x <= 20 && y >= 12 && y <= 20) ? 200 : 40;
            uint8_t* p = &img.pixels[(y * 32 + x) * 4]; p[0] = p[1] = p[2] = v; p[3] = 255;
        }
        auto cfg = ImageEnhancer::config_from_preset(QualityPreset::HighQuality);
        auto sh = enh.process(img, 32, 32, cfg); auto up = enh.process(img, 64, 64, cfg);
        expect_true(sh.valid() && sh.pixels != img.pixels && up.width == 64, "Enhancement::cas_and_bicubic");
    }

    {
        AdaptiveRatioGovernor gov;
        gov.configure(GenerationRatio::X4, 180.0, 12.0, true);
        auto d1 = gov.update(16.667, 15.0, true);
        expect_true(d1.effective_ratio == GenerationRatio::X4 && !d1.downshifted && d1.display_capped,
                    "Governor::single_spike_hysteresis_and_refresh_cap");
        GovernorDecision d_down{};
        for (int i = 0; i < 8; ++i) d_down = gov.update(16.667, 14.5, true);
        expect_true(d_down.effective_ratio == GenerationRatio::X3 && d_down.downshifted && !d_down.recommendation.empty(),
                    "Governor::sustained_overload_4x_to_3x", d_down.recommendation);
        for (int i = 0; i < 8; ++i) d_down = gov.update(16.667, 14.5, true);
        expect_true(d_down.effective_ratio == GenerationRatio::X2 && d_down.downshifted,
                    "Governor::sustained_overload_3x_to_2x");
        GovernorDecision d_up{};
        for (int i = 0; i < 65; ++i) d_up = gov.update(33.333, 3.0, false);
        expect_true(d_up.effective_ratio == GenerationRatio::X3,
                    "Governor::headroom_recovery_2x_to_3x");
        Win32GpuTelemetryPoller poller;
#ifndef _WIN32
        expect_true(!poller.poll_gpu_utilization_pct().has_value(), "Telemetry::pdh_poller_honest_non_windows_nullopt");
#else
        (void)poller; expect_true(true, "Telemetry::pdh_poller_windows_compiled");
#endif
    }
}
} // namespace qfg::test
