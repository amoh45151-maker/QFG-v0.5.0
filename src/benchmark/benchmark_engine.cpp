#include "benchmark/benchmark_engine.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <numeric>
#include <sstream>

namespace qfg {
namespace {
std::string now_iso() {
    auto tt = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &tt);
#else
    localtime_r(&tt, &tm_buf);
#endif
    std::ostringstream oss; oss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S"); return oss.str();
}
std::string json_escape(const std::string& s) {
    std::string out; out.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '"') out += "\\\""; else if (c == '\\') out += "\\\\"; else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r"; else if (c == '\t') out += "\\t"; else out.push_back(c);
    }
    return out;
}
std::string opt_csv(const std::optional<double>& v) {
    if (!v) return "N/A";
    std::ostringstream o;
    o << std::fixed << std::setprecision(2) << *v;
    return o.str();
}
std::string opt_json(const std::optional<double>& v) {
    if (!v) return "null";
    std::ostringstream o;
    o << std::fixed << std::setprecision(2) << *v;
    return o.str();
}
} // namespace

double BenchmarkEngine::preset_duration_seconds(BenchmarkDurationPreset p, double custom_sec) noexcept {
    switch (p) {
        case BenchmarkDurationPreset::Quick30s: return 30.0;
        case BenchmarkDurationPreset::Standard60s: return 60.0;
        case BenchmarkDurationPreset::Extended180s: return 180.0;
        case BenchmarkDurationPreset::Custom: return std::clamp(custom_sec, 5.0, 3600.0);
    }
    return 30.0;
}

void BenchmarkEngine::start_session(const BenchmarkSessionConfig& cfg, std::chrono::steady_clock::time_point now) {
    std::lock_guard<std::mutex> lk(mutex_);
    cfg_ = cfg;
    cfg_.duration_seconds = preset_duration_seconds(cfg.duration_preset, cfg.duration_seconds);
    cfg_.warmup_seconds   = std::clamp(cfg.warmup_seconds, 0.0, 30.0);
    start_tp_        = now;
    record_start_tp_ = now + std::chrono::milliseconds(static_cast<int64_t>(cfg_.warmup_seconds * 1000.0));
    phase_           = (cfg_.warmup_seconds > 0.0) ? BenchmarkPhase::Warmup : BenchmarkPhase::Recording;

    current_ = BenchmarkReport{};
    current_.id = "BM-" + std::to_string(history_.size() + 1); current_.timestamp = now_iso();
    current_.source_category = cfg_.source_category; current_.mode = cfg_.mode; current_.target_name = cfg_.target_name;
    current_.gpu_name = cfg_.hardware_snapshot.gpus.empty() ? "N/A" : cfg_.hardware_snapshot.gpus[0].name;
    current_.gpu_driver = cfg_.hardware_snapshot.gpus.empty() ? "N/A" : cfg_.hardware_snapshot.gpus[0].driver_version;
    current_.cpu_model = cfg_.hardware_snapshot.cpu_model.empty() ? "N/A" : cfg_.hardware_snapshot.cpu_model;
    current_.total_ram_mb = cfg_.hardware_snapshot.total_ram_mb;
    current_.os_version = cfg_.hardware_snapshot.os_version.empty() ? "N/A" : cfg_.hardware_snapshot.os_version;
    current_.capture_api = to_string(cfg_.capture_api); current_.backend_name = cfg_.backend_name;
    current_.width = cfg_.width; current_.height = cfg_.height; current_.display_refresh_hz = cfg_.display_refresh_hz;
    current_.ratio = cfg_.ratio; current_.latency_mode = cfg_.latency_mode; current_.quality = cfg_.quality;
    current_.configured_duration_s = cfg_.duration_seconds; current_.warmup_duration_s = cfg_.warmup_seconds;

    displayed_fts_.clear(); native_fts_.clear(); cap_ms_.clear(); proc_ms_.clear(); pres_ms_.clear();
    cpu_samples_.clear(); gpu_samples_.clear(); vram_samples_.clear();
}

bool BenchmarkEngine::record_runtime_event(std::chrono::steady_clock::time_point tp, double dft, double nft,
                                           double cap, double proc, double pres, bool gen, bool att,
                                           bool drop, bool miss, bool cut, bool byp,
                                           std::optional<double> cpu, std::optional<double> gpu, std::optional<double> vram) {
    std::lock_guard<std::mutex> lk(mutex_);
    if (phase_ != BenchmarkPhase::Warmup && phase_ != BenchmarkPhase::Recording) return false;
    if (phase_ == BenchmarkPhase::Warmup) { if (tp < record_start_tp_) return false; phase_ = BenchmarkPhase::Recording; }
    const double elapsed = std::chrono::duration<double>(tp - record_start_tp_).count();

    if (dft > 0.0) displayed_fts_.push_back(dft);
    if (!gen && nft > 0.0) native_fts_.push_back(nft);
    if (!gen) cap_ms_.push_back(std::max(0.0, cap));
    proc_ms_.push_back(std::max(0.0, proc)); pres_ms_.push_back(std::max(0.0, pres));
    if (gen) ++current_.generated_frame_count; else ++current_.native_frame_count;
    if (att)  ++current_.attempted_gen_count;
    if (drop) ++current_.dropped_frames;
    if (miss) ++current_.missed_deadlines;
    if (cut)  ++current_.scene_cuts_detected;
    if (byp)  ++current_.bypassed_frames;
    if (cpu)  cpu_samples_.push_back(*cpu);
    if (gpu)  gpu_samples_.push_back(*gpu);
    if (vram) vram_samples_.push_back(*vram);

    if (elapsed >= cfg_.duration_seconds) { finalize_locked(tp); return true; }
    return false;
}

void BenchmarkEngine::attach_reference_quality(double psnr, double ssim) {
    std::lock_guard<std::mutex> lk(mutex_); current_.reference_psnr_db = psnr; current_.reference_ssim = ssim;
}

BenchmarkReport BenchmarkEngine::stop_and_finalize(std::chrono::steady_clock::time_point now) {
    std::lock_guard<std::mutex> lk(mutex_);
    if (phase_ == BenchmarkPhase::Idle || phase_ == BenchmarkPhase::Completed) return history_.empty() ? current_ : history_.back();
    return finalize_locked(now);
}

BenchmarkReport BenchmarkEngine::finalize_locked(std::chrono::steady_clock::time_point end_tp) {
    phase_ = BenchmarkPhase::Completed;
    auto mean = [](const std::vector<double>& v) { return v.empty() ? 0.0 : std::accumulate(v.begin(), v.end(), 0.0) / double(v.size()); };
    current_.recorded_duration_s = std::max(0.0, std::chrono::duration<double>(end_tp - record_start_tp_).count());
    if (current_.recorded_duration_s > 0.05) {
        current_.native_fps = double(current_.native_frame_count) / current_.recorded_duration_s;
        current_.generated_fps = double(current_.generated_frame_count) / current_.recorded_duration_s;
        current_.displayed_fps = current_.native_fps + current_.generated_fps;
    }
    if (!displayed_fts_.empty()) {
        const double avg = mean(displayed_fts_);
        current_.avg_frame_time_ms = avg;
        double var = 0.0; for (double x : displayed_fts_) var += (x - avg) * (x - avg);
        current_.pacing_stddev_ms = std::sqrt(var / double(displayed_fts_.size()));
        std::vector<double> asc = displayed_fts_; std::sort(asc.begin(), asc.end());
        current_.pacing_p99_p50_jitter_ms = std::max(0.0, asc[std::min(asc.size()-1, (asc.size()*99)/100)] - asc[asc.size()/2]);
        std::vector<double> desc(asc.rbegin(), asc.rend());
        if (desc.size() >= 50) {
            size_t n1 = std::max<size_t>(1, desc.size()/100); double s = 0.0; for (size_t i = 0; i < n1; ++i) s += desc[i];
            if (s > 0.0) current_.one_percent_low_fps = 1000.0 / (s / double(n1));
        }
        if (desc.size() >= 200) {
            size_t n01 = std::max<size_t>(1, desc.size()/1000); double s = 0.0; for (size_t i = 0; i < n01; ++i) s += desc[i];
            if (s > 0.0) current_.zero_point_one_percent_low_fps = 1000.0 / (s / double(n01));
        }
    }
    current_.avg_capture_ms = mean(cap_ms_); current_.avg_processing_ms = mean(proc_ms_); current_.avg_presentation_ms = mean(pres_ms_);
    if (!cpu_samples_.empty()) current_.avg_cpu_util_pct = mean(cpu_samples_);
    if (!gpu_samples_.empty()) current_.avg_gpu_util_pct = mean(gpu_samples_);
    if (!vram_samples_.empty()) current_.avg_vram_used_mb = mean(vram_samples_);
    if (current_.attempted_gen_count > 0)
        current_.generation_success_rate_pct = std::clamp(100.0 * double(current_.generated_frame_count) / double(current_.attempted_gen_count), 0.0, 100.0);

    const uint64_t tot = current_.native_frame_count + current_.generated_frame_count;
    if (tot < 10) current_.stability_verdict = "Insufficient Samples";
    else {
        const double mr = double(current_.missed_deadlines + current_.dropped_frames) / double(tot);
        if (mr < 0.02 && current_.pacing_stddev_ms < 2.5) current_.stability_verdict = "Stable";
        else if (mr < 0.08 && current_.pacing_stddev_ms < 6.0) current_.stability_verdict = "Moderate Jitter";
        else current_.stability_verdict = "Unstable / Overloaded";
    }
    history_.push_back(current_);
    return current_;
}

bool BenchmarkEngine::is_running() const { std::lock_guard<std::mutex> lk(mutex_); return phase_ == BenchmarkPhase::Warmup || phase_ == BenchmarkPhase::Recording; }

BenchmarkProgress BenchmarkEngine::progress(std::chrono::steady_clock::time_point now) const {
    std::lock_guard<std::mutex> lk(mutex_);
    BenchmarkProgress p; p.phase = phase_; p.total_seconds = cfg_.duration_seconds; p.warmup_seconds = cfg_.warmup_seconds;
    p.recorded_native = current_.native_frame_count; p.recorded_gen = current_.generated_frame_count;
    if (phase_ == BenchmarkPhase::Warmup) {
        p.elapsed_seconds = std::max(0.0, std::chrono::duration<double>(now - start_tp_).count());
        p.progress_01 = (cfg_.warmup_seconds > 0.0) ? float(std::clamp(p.elapsed_seconds / cfg_.warmup_seconds, 0.0, 1.0)) : 1.0f;
    } else if (phase_ == BenchmarkPhase::Recording) {
        p.elapsed_seconds = std::max(0.0, std::chrono::duration<double>(now - record_start_tp_).count());
        p.progress_01 = (cfg_.duration_seconds > 0.0) ? float(std::clamp(p.elapsed_seconds / cfg_.duration_seconds, 0.0, 1.0)) : 1.0f;
    } else if (phase_ == BenchmarkPhase::Completed) { p.elapsed_seconds = current_.recorded_duration_s; p.progress_01 = 1.0f; }
    return p;
}

std::vector<BenchmarkReport> BenchmarkEngine::history() const { std::lock_guard<std::mutex> lk(mutex_); return history_; }

BenchmarkComparison BenchmarkEngine::compare(const BenchmarkReport& base, const BenchmarkReport& cand) {
    BenchmarkComparison c; c.baseline_id = base.id; c.candidate_id = cand.id;
    c.displayed_fps_delta = cand.displayed_fps - base.displayed_fps;
    c.displayed_fps_gain_pct = (base.displayed_fps > 0.01) ? (100.0 * c.displayed_fps_delta / base.displayed_fps) : 0.0;
    c.native_fps_delta = cand.native_fps - base.native_fps;
    c.avg_frame_time_delta_ms = cand.avg_frame_time_ms - base.avg_frame_time_ms;
    c.processing_latency_delta_ms = cand.avg_processing_ms - base.avg_processing_ms;
    c.pacing_stddev_delta_ms = cand.pacing_stddev_ms - base.pacing_stddev_ms;
    c.missed_deadlines_delta = int64_t(cand.missed_deadlines) - int64_t(base.missed_deadlines);
    c.dropped_frames_delta = int64_t(cand.dropped_frames) - int64_t(base.dropped_frames);
    if (base.one_percent_low_fps && cand.one_percent_low_fps) c.one_pct_low_delta = *cand.one_percent_low_fps - *base.one_percent_low_fps;
    return c;
}

bool BenchmarkEngine::export_csv(const std::string& path, const std::vector<BenchmarkReport>& reports) {
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (!out.is_open()) return false;
    out << "ID,Timestamp,SourceCategory,Mode,Target,GPU,Driver,CPU,RAM_MB,OS,CaptureAPI,Backend,"
           "Resolution,RefreshHz,Ratio,LatencyMode,DurationSec,NativeFPS,GeneratedFPS,DisplayedFPS,"
           "AvgFrameTimeMs,OnePctLowFPS,ZeroPointOnePctLowFPS,CaptureMs,ProcessingMs,PresentationMs,"
           "PacingStdDevMs,P99P50JitterMs,NativeFrames,GeneratedFrames,AttemptedGen,SuccessRatePct,"
           "DroppedFrames,MissedDeadlines,SceneCuts,Bypassed,GPUUtilPct,CPUUtilPct,VRAM_MB,RefPSNR_dB,RefSSIM,Stability\n";
    for (const auto& r : reports) {
        out << r.id << "," << r.timestamp << "," << to_string(r.source_category) << ",\""
            << to_string(r.mode) << "\",\"" << r.target_name << "\",\"" << r.gpu_name << "\",\""
            << r.gpu_driver << "\",\"" << r.cpu_model << "\"," << r.total_ram_mb << ",\""
            << r.os_version << "\",\"" << r.capture_api << "\",\"" << r.backend_name << "\","
            << r.width << "x" << r.height << "," << std::fixed << std::setprecision(1) << r.display_refresh_hz << ","
            << to_string(r.ratio) << "," << to_string(r.latency_mode) << "," << std::setprecision(2) << r.recorded_duration_s << ","
            << r.native_fps << "," << r.generated_fps << "," << r.displayed_fps << "," << r.avg_frame_time_ms << ","
            << opt_csv(r.one_percent_low_fps) << "," << opt_csv(r.zero_point_one_percent_low_fps) << ","
            << r.avg_capture_ms << "," << r.avg_processing_ms << "," << r.avg_presentation_ms << ","
            << r.pacing_stddev_ms << "," << r.pacing_p99_p50_jitter_ms << ","
            << r.native_frame_count << "," << r.generated_frame_count << "," << r.attempted_gen_count << ","
            << r.generation_success_rate_pct << "," << r.dropped_frames << "," << r.missed_deadlines << ","
            << r.scene_cuts_detected << "," << r.bypassed_frames << ","
            << opt_csv(r.avg_gpu_util_pct) << "," << opt_csv(r.avg_cpu_util_pct) << ","
            << opt_csv(r.avg_vram_used_mb) << "," << opt_csv(r.reference_psnr_db) << ","
            << opt_csv(r.reference_ssim) << ",\"" << r.stability_verdict << "\"\n";
    }
    return true;
}

bool BenchmarkEngine::export_json(const std::string& path, const std::vector<BenchmarkReport>& reports) {
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (!out.is_open()) return false;
    out << "{\n  \"application\": \"QFG — Frame Generation\",\n  \"build_stage\": \"Internal Validation Candidate\",\n  \"reports\": [\n";
    for (size_t i = 0; i < reports.size(); ++i) {
        const auto& r = reports[i];
        out << "    {\n"
            << "      \"id\": \"" << json_escape(r.id) << "\",\n"
            << "      \"timestamp\": \"" << json_escape(r.timestamp) << "\",\n"
            << "      \"source_category\": \"" << json_escape(to_string(r.source_category)) << "\",\n"
            << "      \"mode\": \"" << json_escape(to_string(r.mode)) << "\",\n"
            << "      \"target\": \"" << json_escape(r.target_name) << "\",\n"
            << "      \"hardware\": {\n"
            << "        \"gpu\": \"" << json_escape(r.gpu_name) << "\", \"driver\": \"" << json_escape(r.gpu_driver) << "\",\n"
            << "        \"cpu\": \"" << json_escape(r.cpu_model) << "\", \"ram_mb\": " << r.total_ram_mb << ",\n"
            << "        \"os\": \"" << json_escape(r.os_version) << "\", \"resolution\": \"" << r.width << "x" << r.height << "\", \"refresh_hz\": " << std::fixed << std::setprecision(1) << r.display_refresh_hz << "\n"
            << "      },\n"
            << "      \"config\": {\n"
            << "        \"capture_api\": \"" << json_escape(r.capture_api) << "\", \"backend\": \"" << json_escape(r.backend_name) << "\",\n"
            << "        \"ratio\": \"" << to_string(r.ratio) << "\", \"latency_mode\": \"" << to_string(r.latency_mode) << "\",\n"
            << "        \"warmup_s\": " << std::setprecision(2) << r.warmup_duration_s << ", \"recorded_duration_s\": " << r.recorded_duration_s << "\n"
            << "      },\n"
            << "      \"metrics\": {\n"
            << "        \"native_fps\": " << r.native_fps << ", \"generated_fps\": " << r.generated_fps << ", \"displayed_fps\": " << r.displayed_fps << ",\n"
            << "        \"avg_frame_time_ms\": " << r.avg_frame_time_ms << ", \"one_percent_low_fps\": " << opt_json(r.one_percent_low_fps) << ", \"zero_point_one_percent_low_fps\": " << opt_json(r.zero_point_one_percent_low_fps) << ",\n"
            << "        \"capture_latency_ms\": " << r.avg_capture_ms << ", \"processing_latency_ms\": " << r.avg_processing_ms << ", \"presentation_timing_ms\": " << r.avg_presentation_ms << ",\n"
            << "        \"end_to_end_input_latency_ms\": null, \"pacing_stddev_ms\": " << r.pacing_stddev_ms << ", \"pacing_p99_p50_jitter_ms\": " << r.pacing_p99_p50_jitter_ms << ",\n"
            << "        \"native_frames\": " << r.native_frame_count << ", \"generated_frames\": " << r.generated_frame_count << ", \"attempted_generated_frames\": " << r.attempted_gen_count << ",\n"
            << "        \"generation_success_rate_pct\": " << r.generation_success_rate_pct << ", \"dropped_frames\": " << r.dropped_frames << ", \"missed_deadlines\": " << r.missed_deadlines << ",\n"
            << "        \"gpu_utilization_pct\": " << opt_json(r.avg_gpu_util_pct) << ", \"cpu_utilization_pct\": " << opt_json(r.avg_cpu_util_pct) << ", \"vram_used_mb\": " << opt_json(r.avg_vram_used_mb) << ",\n"
            << "        \"reference_psnr_db\": " << opt_json(r.reference_psnr_db) << ", \"reference_ssim\": " << opt_json(r.reference_ssim) << ", \"stability\": \"" << json_escape(r.stability_verdict) << "\"\n"
            << "      }\n    }" << ((i + 1 < reports.size()) ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    return true;
}
} // namespace qfg
