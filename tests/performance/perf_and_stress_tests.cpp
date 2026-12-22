#include "../unit/test_framework.hpp"
#include "frame_generation/frame_generation_engine.hpp"
#include "monitoring/telemetry.hpp"
#include "benchmark/benchmark_engine.hpp"
#include "core/logger.hpp"

#include <atomic>
#include <iomanip>
#include <sstream>
#include <thread>
#include <vector>

namespace qfg::test {
void run_performance_and_stress_tests() {
    std::cout << "\n=== [3/3] PERFORMANCE, EDGE-CASE & MULTI-THREADED STRESS TESTS ===\n";

    auto mk = [](uint32_t w, uint32_t h, uint32_t idx) {
        FrameRGBA f = FrameRGBA::create(w, h, idx, int64_t(idx) * 16667);
        for (uint32_t y = 0; y < h; ++y) for (uint32_t x = 0; x < w; ++x) {
            uint8_t* p = &f.pixels[(size_t(y) * w + x) * 4];
            p[0] = uint8_t((x * 4 + idx * 12) & 255);
            p[1] = uint8_t((y * 4 + idx * 6) & 255);
            p[2] = uint8_t(((x + y) * 2) & 255);
            p[3] = 255;
        }
        return f;
    };

    auto bench = [&](LatencyMode m) {
        FrameGenerationEngine eng; FrameGenConfig fg; fg.enabled = true; fg.ratio = GenerationRatio::X2; fg.latency_mode = m; fg.dynamic_overload_guard = false;
        eng.set_config(fg, ImageEnhancer::config_from_preset(QualityPreset::Balanced), 120.0);
        double tot = 0.0;
        for (int i = 0; i < 6; ++i) tot += eng.process_pair(mk(64, 48, i), mk(64, 48, i + 1)).processing_time_ms;
        return tot / 6.0;
    };
    double c = bench(LatencyMode::Competitive), q = bench(LatencyMode::Quality);
    std::ostringstream o; o << std::fixed << std::setprecision(2) << "Competitive=" << c << " ms vs Quality=" << q << " ms";
    expect_true(c < q, "Performance::competitive_faster_than_quality", o.str());

    {
        FrameGenerationEngine eng; FrameGenConfig fg; fg.enabled = true; fg.ratio = GenerationRatio::X4; fg.dynamic_overload_guard = false;
        eng.set_config(fg, ImageEnhancer::config_from_preset(QualityPreset::HighQuality), 180.0);
        bool odd_ok = true;
        for (auto [w, h] : std::vector<std::pair<uint32_t,uint32_t>>{{73, 51}, {97, 63}, {135, 77}}) {
            auto f0 = mk(w, h, 0), f1 = mk(w, h, 1);
            auto out = eng.process_pair(f0, f1);
            if (!out.enhanced_native.valid() || out.generated_frames.size() != 3) odd_ok = false;
            for (const auto& g : out.generated_frames)
                if (!g.valid() || g.width != w || g.height != h) odd_ok = false;
        }
        expect_true(odd_ok, "Stress::odd_non_multiple_of_8_resolutions_4x");
    }

    {
        FrameGenerationEngine se; FrameGenConfig fg; fg.enabled = true; fg.ratio = GenerationRatio::X2; fg.latency_mode = LatencyMode::Adaptive; fg.dynamic_overload_guard = false;
        se.set_config(fg, ImageEnhancer::config_from_preset(QualityPreset::Balanced), 120.0);
        bool ok = true; FrameRGBA prev = mk(48, 36, 0);
        for (uint32_t i = 1; i <= 40; ++i) {
            FrameRGBA curr = mk(i >= 20 ? 64 : 48, i >= 20 ? 48 : 36, i);
            if (prev.width != curr.width) prev = curr;
            if (!se.process_pair(prev, curr).enhanced_native.valid()) ok = false;
            prev = std::move(curr);
        }
        expect_true(ok, "Stress::40_frames_with_midstream_resize_stable");
    }

    {
        TelemetryMonitor mon; BenchmarkEngine bm;
        BenchmarkSessionConfig bcfg; bcfg.duration_preset = BenchmarkDurationPreset::Custom; bcfg.duration_seconds = 60.0; bcfg.warmup_seconds = 0.0;
        const auto t0 = std::chrono::steady_clock::now();
        bm.start_session(bcfg, t0);
        std::atomic<bool> stop{false}; std::atomic<uint64_t> reads{0};

        std::thread w1([&]() {
            for (int i = 0; i < 1500; ++i) {
                mon.record_generated_attempt(); mon.record_generated_frame(8.33); mon.record_native_frame(16.66, 8.33);
                mon.update_latency({0.4, 2.2, 0.3, std::nullopt, 1, false});
                bm.record_runtime_event(t0 + std::chrono::milliseconds(i * 10), 8.33, 16.66, 0.4, 2.2, 0.3,
                                        (i & 1) == 0, true, false, false, false, false);
            }
        });
        std::thread w2([&]() {
            for (int i = 0; i < 500; ++i) { QFG_LOG_DEBUG("Stress", "Concurrent log msg " + std::to_string(i)); mon.record_scene_cut(); }
        });
        std::thread r1([&]() {
            while (!stop.load()) {
                auto s = mon.snapshot(); auto fts = mon.recent_frame_times_ms(60); auto pr = bm.progress();
                if (s.total_native_frames <= 1000000 && pr.progress_01 >= 0.0f && fts.size() <= 60) ++reads;
            }
        });
        std::thread r2([&]() {
            while (!stop.load()) {
                auto logs = Logger::instance().recent_entries(30); auto hist = bm.history();
                if (logs.size() <= 30 && hist.size() <= 10) ++reads;
            }
        });

        w1.join(); w2.join(); stop.store(true); r1.join(); r2.join();
        auto rep = bm.stop_and_finalize(t0 + std::chrono::seconds(15));
        auto snap = mon.snapshot();
        expect_true(snap.total_native_frames == 1500 && snap.total_generated_frames == 1500 &&
                    rep.native_frame_count + rep.generated_frame_count == 1500 && reads.load() > 0,
                    "Stress::4_thread_concurrent_telemetry_benchmark_logger", "reads=" + std::to_string(reads.load()));
    }
}
} // namespace qfg::test
