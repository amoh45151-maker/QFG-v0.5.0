#include "app/qfg_app.hpp"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <sstream>

namespace qfg {
QfgApplication::~QfgApplication() { shutdown(); }

ParsedHotkey QfgApplication::parse_hotkey(const std::string& spec) {
    ParsedHotkey hk; std::stringstream ss(spec); std::string tok;
    while (std::getline(ss, tok, '+')) {
        std::string u;
        for (char c : tok) if (!std::isspace(static_cast<unsigned char>(c))) u.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        if (u == "CTRL" || u == "CONTROL") hk.ctrl = true;
        else if (u == "ALT") hk.alt = true;
        else if (u == "SHIFT") hk.shift = true;
        else if (u.size() == 1 && std::isalnum(static_cast<unsigned char>(u[0]))) hk.virtual_key = static_cast<uint32_t>(u[0]);
        else if (u.size() >= 2 && u[0] == 'F') { int fn = std::atoi(u.c_str() + 1); if (fn >= 1 && fn <= 12) hk.virtual_key = static_cast<uint32_t>(0x70 + (fn - 1)); }
    }
    hk.valid = (hk.virtual_key != 0);
    return hk;
}

bool QfgApplication::initialize(const std::string& data_dir, bool safe_mode) {
    if (initialized_) return true;
    data_dir_ = data_dir;
    std::error_code ec; std::filesystem::create_directories(data_dir_, ec);
    config_path_ = (std::filesystem::path(data_dir_) / "qfg_config.cfg").string();
    log_path_    = (std::filesystem::path(data_dir_) / "qfg.log").string();

    Logger::instance().initialize(log_path_, LogLevel::Info);
    QFG_LOG_INFO("Core", "Starting QFG — Frame Generation (Internal Validation Candidate)");
    std::string err;
    if (!ConfigManager::load(config_path_, config_, &err)) ConfigManager::save(config_path_, config_);
    if (safe_mode) { config_.safe_mode = true; config_.default_fg.enabled = false; config_.enable_live_overlay = false; config_.hud_overlay.enabled = false; }

    hw_info_ = HardwareDetector::detect();
    gpu_backend_ = std::make_unique<D3D11ComputeBackend>();
    if (!safe_mode && !hw_info_.gpus.empty()) {
        std::string gerr;
        if (!gpu_backend_->initialize(static_cast<uint32_t>(config_.preferred_gpu_index), &gerr))
            QFG_LOG_WARN("GPU", "D3D11 compute backend unavailable: " + gerr);
    }

    std::string hud_err;
    if (!hud_overlay_.initialize(&hud_err)) QFG_LOG_INFO("Overlay", "Minimal In-Game Overlay: " + hud_err);

    const double hz = hw_info_.displays.empty() ? 120.0 : std::max(60.0, hw_info_.displays[0].refresh_hz);
    fg_engine_.set_config(config_.default_fg, config_.default_enhance, hz);
    diag_checks_ = DiagnosticsEngine::run_preflight(hw_info_, config_.safe_mode);
    refresh_windows();
    initialized_ = true;
    tick_hud_overlay(true);
    return true;
}

void QfgApplication::shutdown() {
    if (benchmark_.is_running()) benchmark_.stop_and_finalize();
    stop_capture_session();
    if (initialized_) {
        hud_overlay_.shutdown();
        ConfigManager::save(config_path_, config_);
        if (gpu_backend_) gpu_backend_->shutdown();
        Logger::instance().shutdown();
        initialized_ = false;
    }
}

void QfgApplication::refresh_windows() { active_windows_ = GameLibrary::enumerate_active_windows(); }

bool QfgApplication::save_config(std::string* err) {
    {
        std::lock_guard<std::mutex> lk(state_mutex_);
        const double hz = hw_info_.displays.empty() ? 120.0 : std::max(60.0, hw_info_.displays[0].refresh_hz);
        fg_engine_.set_config(config_.default_fg, config_.default_enhance, hz);
    }
    tick_hud_overlay(true);
    return ConfigManager::save(config_path_, config_, err);
}

bool QfgApplication::backup_config() {
    return ConfigManager::create_backup(config_path_, (std::filesystem::path(data_dir_) / "qfg_config.backup.cfg").string());
}

std::string QfgApplication::active_backend_name() const {
    if (gpu_backend_ && gpu_backend_->is_initialized())
        return gpu_backend_->name() + " (" + gpu_backend_->active_adapter().name + ")";
    return "CPU Reference Engine (No D3D11 Hardware Backend Active)";
}

PipelineRuntimeStatus QfgApplication::pipeline_status() const {
    std::lock_guard<std::mutex> lk(state_mutex_);
    auto st = runtime_status_;
    st.hud_overlay_visible       = hud_overlay_.is_visible();
    st.hud_excluded_from_capture = hud_overlay_.is_excluded_from_capture();
    return st;
}

void QfgApplication::set_pipeline_error(CaptureState cs, GenerationState gs, const std::string& detail) {
    std::lock_guard<std::mutex> lk(state_mutex_);
    runtime_status_.capture_state = cs; runtime_status_.generation_state = gs;
    runtime_status_.generation_status_detail = detail; runtime_status_.last_error = detail;
}

void QfgApplication::toggle_hud_overlay() {
    config_.hud_overlay.enabled = !config_.hud_overlay.enabled;
    save_config();
    tick_hud_overlay(true);
    QFG_LOG_INFO("Overlay", std::string("Minimal In-Game Overlay toggled ") + (config_.hud_overlay.enabled ? "VISIBLE" : "HIDDEN"));
}

void QfgApplication::tick_hud_overlay(bool force) {
    if (!hud_overlay_.is_initialized()) return;
    const auto now = std::chrono::steady_clock::now();
    if (!force && std::chrono::duration_cast<std::chrono::milliseconds>(now - last_hud_tick_).count() < 125) return;
    last_hud_tick_ = now;

    const auto snap = telemetry_.snapshot();
    HudOverlayConfig hud_cfg; FrameGenConfig fg_cfg; PipelineRuntimeStatus st; uintptr_t target_hwnd = 0;
    { std::lock_guard<std::mutex> lk(state_mutex_); hud_cfg = config_.hud_overlay; fg_cfg = config_.default_fg; st = runtime_status_; target_hwnd = active_target_hwnd_; }

    HudOverlayData d;
    d.native_fps = snap.native_fps; d.generated_fps = snap.generated_fps; d.processing_ms = snap.latency.processing_ms;
    d.ratio = fg_cfg.enabled ? fg_cfg.ratio : GenerationRatio::Off; d.latency_mode = fg_cfg.latency_mode; d.gen_state = st.generation_state;
    hud_overlay_.update(hud_cfg, d, target_hwnd);
}

bool QfgApplication::start_live_benchmark(BenchmarkMode mode, BenchmarkDurationPreset duration_preset,
                                          double custom_duration_s, double warmup_s, std::string* error_out) {
    if (!is_capturing()) {
        if (error_out) *error_out = "Start Capture on a running game first. Benchmark records real runtime telemetry only.";
        return false;
    }
    {
        std::lock_guard<std::mutex> lk(state_mutex_);
        switch (mode) {
            case BenchmarkMode::NativeOff:  config_.default_fg.enabled = false; config_.default_fg.ratio = GenerationRatio::Off; break;
            case BenchmarkMode::Gen2X:      config_.default_fg.enabled = true;  config_.default_fg.ratio = GenerationRatio::X2;  break;
            case BenchmarkMode::Gen3X:      config_.default_fg.enabled = true;  config_.default_fg.ratio = GenerationRatio::X3;  break;
            case BenchmarkMode::Gen4X:      config_.default_fg.enabled = true;  config_.default_fg.ratio = GenerationRatio::X4;  break;
            case BenchmarkMode::LowLatency: config_.default_fg.enabled = true;  config_.default_fg.latency_mode = LatencyMode::Competitive; break;
            case BenchmarkMode::Balanced:   config_.default_fg.enabled = true;  config_.default_fg.latency_mode = LatencyMode::Balanced;    break;
            case BenchmarkMode::Quality:    config_.default_fg.enabled = true;  config_.default_fg.latency_mode = LatencyMode::Quality;     break;
        }
    }
    const auto st = pipeline_status();
    BenchmarkSessionConfig bcfg;
    bcfg.source_category    = BenchmarkSourceCategory::ActualGameTesting;
    bcfg.mode               = mode;
    bcfg.duration_preset    = duration_preset;
    bcfg.duration_seconds   = custom_duration_s;
    bcfg.warmup_seconds     = warmup_s;
    bcfg.target_name        = st.target_window_title;
    bcfg.capture_api        = st.active_capture_api;
    bcfg.backend_name       = active_backend_name();
    bcfg.width              = st.capture_width;
    bcfg.height             = st.capture_height;
    bcfg.display_refresh_hz = hw_info_.displays.empty() ? 0.0 : hw_info_.displays[0].refresh_hz;
    bcfg.ratio              = config_.default_fg.enabled ? config_.default_fg.ratio : GenerationRatio::Off;
    bcfg.latency_mode       = config_.default_fg.latency_mode;
    bcfg.quality            = config_.default_enhance.preset;
    bcfg.hardware_snapshot  = hw_info_;
    benchmark_.start_session(bcfg);
    return true;
}

BenchmarkReport QfgApplication::stop_live_benchmark() { return benchmark_.stop_and_finalize(); }

bool QfgApplication::toggle_foreground_capture(std::string* status_out) {
    if (is_capturing()) {
        stop_capture_session();
        if (status_out) *status_out = "Capture and frame generation stopped via hotkey.";
        return true;
    }
#ifdef _WIN32
    HWND fg = GetForegroundWindow();
    CaptureTarget t; t.preferred_api = config_.capture_api; t.capture_cursor = config_.capture_cursor;
    if (fg && IsWindow(fg)) {
        DWORD pid = 0; GetWindowThreadProcessId(fg, &pid);
        if (pid != 0 && pid != GetCurrentProcessId()) {
            int len = GetWindowTextLengthW(fg);
            if (len > 0) {
                std::wstring wt(static_cast<size_t>(len + 1), L'\0'); GetWindowTextW(fg, wt.data(), len + 1);
                int ulen = WideCharToMultiByte(CP_UTF8, 0, wt.c_str(), -1, nullptr, 0, nullptr, nullptr);
                if (ulen > 1) { t.window_title.assign(static_cast<size_t>(ulen - 1), '\0'); WideCharToMultiByte(CP_UTF8, 0, wt.c_str(), -1, t.window_title.data(), ulen, nullptr, nullptr); }
            }
            t.window_handle = reinterpret_cast<uintptr_t>(fg);
        }
    }
    std::string err;
    if (start_capture_session(t, &err)) { if (status_out) *status_out = "Started capture on: " + (t.window_title.empty() ? "Primary Display" : t.window_title); return true; }
    if (status_out) *status_out = "Hotkey capture failed: " + err;
    return false;
#else
    if (status_out) *status_out = "Global foreground capture requires Windows.";
    return false;
#endif
}

bool QfgApplication::start_capture_session(const CaptureTarget& target, std::string* error_out) {
    stop_capture_session();
    {
        std::lock_guard<std::mutex> lk(state_mutex_);
        runtime_status_.capture_state = CaptureState::Idle; runtime_status_.frame_analysis_active = false;
        runtime_status_.generation_state = config_.default_fg.enabled ? GenerationState::Initializing : GenerationState::Paused;
        runtime_status_.presentation_active = false;
        runtime_status_.target_window_title = target.window_title.empty() ? "Primary Display" : target.window_title;
        runtime_status_.generation_status_detail = "Initializing capture and GPU compute pipeline...";
        runtime_status_.last_error.clear(); active_target_hwnd_ = target.window_handle;
    }
    std::string err;
#ifdef _WIN32
    bool ok = (gpu_backend_ && gpu_backend_->is_initialized())
        ? capture_.initialize_with_device(gpu_backend_->device(), gpu_backend_->context(), target, &err)
        : capture_.initialize(target, &err);
    if (!ok) { set_pipeline_error(CaptureState::Failed, GenerationState::Failed, err); if (error_out) *error_out = err; tick_hud_overlay(true); return false; }
#else
    if (!capture_.initialize(target, &err)) { set_pipeline_error(CaptureState::Failed, GenerationState::Failed, err); if (error_out) *error_out = err; tick_hud_overlay(true); return false; }
#endif
    {
        std::lock_guard<std::mutex> lk(state_mutex_);
        const auto cs = capture_.status();
        runtime_status_.capture_state = CaptureState::Active; runtime_status_.active_capture_api = cs.active_api;
        runtime_status_.capture_width = cs.width; runtime_status_.capture_height = cs.height;
    }
    telemetry_.reset();
    worker_running_.store(true);
    worker_thread_ = std::thread(&QfgApplication::capture_worker_loop, this, target);
    tick_hud_overlay(true);
    return true;
}

void QfgApplication::stop_capture_session() {
    if (benchmark_.is_running()) benchmark_.stop_and_finalize();
    worker_running_.store(false);
    if (worker_thread_.joinable()) worker_thread_.join();
    overlay_.shutdown();
    capture_.shutdown();
    {
        std::lock_guard<std::mutex> lk(state_mutex_);
        runtime_status_.capture_state = CaptureState::Idle; runtime_status_.frame_analysis_active = false;
        runtime_status_.generation_state = GenerationState::Idle; runtime_status_.presentation_active = false;
        runtime_status_.generation_status_detail = "Standby — Select a Target Window and click Start Capture.";
        active_target_hwnd_ = 0;
    }
    tick_hud_overlay(true);
}

void QfgApplication::capture_worker_loop(CaptureTarget target) {
    pacer_.begin_high_precision();
#ifdef _WIN32
    using clock = std::chrono::steady_clock;
    bool live_overlay_active = false; std::string ov_err;
    if (config_.enable_live_overlay && gpu_backend_ && gpu_backend_->is_initialized()) {
        live_overlay_active = overlay_.initialize_with_device(
            gpu_backend_->device(), gpu_backend_->context(),
            reinterpret_cast<HWND>(target.window_handle),
            config_.allow_tearing_present, static_cast<uint32_t>(config_.max_frame_queue_depth), &ov_err);
        if (!live_overlay_active) QFG_LOG_ERROR("Overlay", "Live Overlay presentation failed: " + ov_err);
    }

    if (gpu_backend_ && gpu_backend_->is_initialized()) {
        Microsoft::WRL::ComPtr<ID3D11Texture2D> prev_gpu_tex;
        auto last_native_tp = clock::now(), last_poll_tp = clock::now();
        double smoothed_native_ms = 16.667, last_proc_ms = 0.0;

        while (worker_running_.load()) {
            FrameGenConfig fg_cfg; EnhancementConfig enh_cfg; int max_queue = 1;
            { std::lock_guard<std::mutex> lk(state_mutex_); fg_cfg = config_.default_fg; enh_cfg = config_.default_enhance; max_queue = config_.max_frame_queue_depth; }

            if (live_overlay_active) overlay_.sync_to_target_window();
            Microsoft::WRL::ComPtr<ID3D11Texture2D> curr_gpu_tex; double cap_ms = 0.0;
            if (!capture_.acquire_gpu_texture(curr_gpu_tex, cap_ms, 16) || !curr_gpu_tex) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); continue; }

            const auto arrival_tp = clock::now();
            const double raw_dt   = std::max(1.0, std::chrono::duration<double, std::milli>(arrival_tp - last_native_tp).count());
            last_native_tp = arrival_tp;
            if (raw_dt < 120.0) smoothed_native_ms = 0.80 * smoothed_native_ms + 0.20 * raw_dt;

            D3D11_TEXTURE2D_DESC cd{}; curr_gpu_tex->GetDesc(&cd);
            bool prev_matches = false;
            if (prev_gpu_tex) { D3D11_TEXTURE2D_DESC pd{}; prev_gpu_tex->GetDesc(&pd); prev_matches = (pd.Width == cd.Width && pd.Height == cd.Height && pd.Format == cd.Format); }

            double total_proc_ms = 0.0, last_pres_ms = 0.0;
            bool bypassed = false, any_missed = false, frame_analysis_ran = false;
            size_t presented_gen_cnt = 0;
            GenerationState cur_gen_state = GenerationState::Paused;
            std::string cur_detail;

            const GenerationRatio req_ratio = fg_cfg.enabled ? fg_cfg.ratio : GenerationRatio::Off;
            const double mon_hz = hw_info_.displays.empty() ? 180.0 : std::max(60.0, hw_info_.displays[0].refresh_hz);
            governor_.configure(req_ratio, mon_hz, fg_cfg.max_processing_budget_ms, fg_cfg.dynamic_overload_guard);
            const GenerationRatio eff_ratio = governor_.current().effective_ratio;
            const auto snap_sys = telemetry_.snapshot();
            auto sched = fg_engine_.latency_engine().plan_frame(
                smoothed_native_ms, eff_ratio, last_proc_ms, fg_cfg.dynamic_overload_guard, fg_cfg.max_processing_budget_ms);

            if (!fg_cfg.enabled || req_ratio == GenerationRatio::Off) {
                cur_gen_state = GenerationState::Paused; cur_detail = "Frame Generation disabled (Native Capture).";
            } else if (!live_overlay_active) {
                cur_gen_state = GenerationState::Failed; cur_detail = ov_err.empty() ? "Live Presentation Overlay disabled in Settings." : ("Presentation failed: " + ov_err);
            } else if (!prev_matches) {
                cur_gen_state = GenerationState::Initializing; cur_detail = "Acquiring consecutive frames for motion analysis...";
            } else if (sched.bypass_generation) {
                bypassed = true; cur_gen_state = GenerationState::Paused; cur_detail = "Overload guard bypassed generation (GPU exceeded budget)."; last_proc_ms *= 0.5;
            } else {
                double flow_ms = 0.0;
                if (gpu_backend_->prepare_motion_field_gpu(prev_gpu_tex.Get(), curr_gpu_tex.Get(), fg_cfg, flow_ms)) {
                    frame_analysis_ran = true; total_proc_ms += flow_ms;
                    const int mult = static_cast<int>(eff_ratio);
                    const double slot_ms = raw_dt / static_cast<double>(mult);
                    bool any_failed = false;

                    for (int k = 1; k < mult; ++k) {
                        telemetry_.record_generated_attempt();
                        const float alpha = static_cast<float>(k) / static_cast<float>(mult);
                        ID3D11ShaderResourceView* gen_srv = nullptr; double synth_ms = 0.0;
                        if (gpu_backend_->synthesize_intermediate_gpu(alpha, fg_cfg, enh_cfg, &gen_srv, synth_ms) && gen_srv) {
                            total_proc_ms += synth_ms;
                            bool missed = false;
                            if (k > 1 && static_cast<size_t>(k - 1) < sched.generated_offsets_ms.size()) {
                                const double target_off = sched.generated_offsets_ms[k - 1];
                                const double elapsed_now = std::chrono::duration<double, std::milli>(clock::now() - arrival_tp).count();
                                if (elapsed_now > target_off + 2.0) { missed = true; any_missed = true; telemetry_.record_missed_deadline(); }
                                else { pacer_.pace_offset_ms(arrival_tp, target_off, &worker_running_); }
                            }
                            if (overlay_.present_srv(gen_srv, false, last_pres_ms)) {
                                ++presented_gen_cnt;
                                telemetry_.record_generated_frame(slot_ms);
                                if (benchmark_.is_running())
                                    benchmark_.record_runtime_event(clock::now(), slot_ms, 0.0, 0.0, synth_ms, last_pres_ms,
                                                                    true, true, false, missed, false, false,
                                                                    snap_sys.cpu_utilization_pct, snap_sys.gpu_utilization_pct, snap_sys.vram_used_mb);
                            } else {
                                telemetry_.record_dropped_frame();
                                if (benchmark_.is_running())
                                    benchmark_.record_runtime_event(clock::now(), 0.0, 0.0, 0.0, synth_ms, 0.0, false, true, true, missed, false, false);
                            }
                        } else {
                            std::string rerr; gpu_backend_->handle_device_lost(&rerr);
                            any_failed = true; telemetry_.record_dropped_frame();
                            cur_gen_state = GenerationState::Failed; cur_detail = "GPU synthesis failed (" + rerr + ")."; break;
                        }
                    }
                    if (!any_failed) {
                        cur_gen_state = (presented_gen_cnt > 0) ? GenerationState::Active : GenerationState::Paused;
                        cur_detail = (presented_gen_cnt > 0)
                            ? (std::string("Generating & presenting ") + to_string(eff_ratio) + " frames.")
                            : "Presentation paused (target window minimized or occluded).";
                    }
                    last_proc_ms = total_proc_ms;
                } else {
                    std::string rerr; gpu_backend_->handle_device_lost(&rerr);
                    cur_gen_state = GenerationState::Failed; cur_detail = "GPU optical flow stage failed (" + rerr + ").";
                }
            }

            bool native_presented = false, native_missed = false;
            if (live_overlay_active) {
                if (presented_gen_cnt > 0 && sched.native_offset_ms > 0.5) {
                    const double elapsed_now = std::chrono::duration<double, std::milli>(clock::now() - arrival_tp).count();
                    if (elapsed_now > sched.native_offset_ms + 2.0) { native_missed = true; telemetry_.record_missed_deadline(); }
                    else { pacer_.pace_offset_ms(arrival_tp, sched.native_offset_ms, &worker_running_); }
                }
                ID3D11ShaderResourceView* nat_srv = nullptr;
                if (gpu_backend_->enhance_native_gpu_texture(curr_gpu_tex.Get(), enh_cfg, &nat_srv) && nat_srv) {
                    native_presented = overlay_.present_srv(nat_srv, false, last_pres_ms);
                    if (!native_presented) telemetry_.record_dropped_frame();
                }
            }

            const auto gov_dec = governor_.update(smoothed_native_ms, total_proc_ms, native_missed || any_missed);
            if (!gov_dec.recommendation.empty()) cur_detail = gov_dec.recommendation;
            if (bypassed) telemetry_.record_bypass();
            const double disp_ft = raw_dt / static_cast<double>(1 + presented_gen_cnt);
            telemetry_.record_native_frame(raw_dt, disp_ft);
            telemetry_.update_latency({cap_ms, total_proc_ms, last_pres_ms, std::nullopt, static_cast<uint32_t>(max_queue), bypassed});

            if (benchmark_.is_running()) {
                benchmark_.record_runtime_event(clock::now(), disp_ft, raw_dt, cap_ms, total_proc_ms, last_pres_ms,
                                                false, false, !native_presented && live_overlay_active,
                                                native_missed || any_missed, false, bypassed,
                                                snap_sys.cpu_utilization_pct, snap_sys.gpu_utilization_pct, snap_sys.vram_used_mb);
            }

            {
                std::lock_guard<std::mutex> lk(state_mutex_);
                runtime_status_.capture_state = CaptureState::Active;
                runtime_status_.capture_width = cd.Width; runtime_status_.capture_height = cd.Height;
                runtime_status_.frame_analysis_active = frame_analysis_ran;
                runtime_status_.generation_state = cur_gen_state;
                runtime_status_.presentation_active = (presented_gen_cnt > 0 || native_presented);
                runtime_status_.generation_status_detail = cur_detail;
            }

            if (!prev_matches) {
                D3D11_TEXTURE2D_DESC pd = cd; pd.Usage = D3D11_USAGE_DEFAULT; pd.BindFlags = D3D11_BIND_SHADER_RESOURCE; pd.CPUAccessFlags = 0; pd.MiscFlags = 0;
                gpu_backend_->device()->CreateTexture2D(&pd, nullptr, &prev_gpu_tex);
            }
            if (prev_gpu_tex) gpu_backend_->context()->CopyResource(prev_gpu_tex.Get(), curr_gpu_tex.Get());
            if (std::chrono::duration<double>(arrival_tp - last_poll_tp).count() >= 0.5) {
                telemetry_.poll_system_metrics(static_cast<uint32_t>(config_.preferred_gpu_index)); last_poll_tp = arrival_tp;
            }
        }
        overlay_.shutdown();
        pacer_.end_high_precision();
        return;
    } else {
        set_pipeline_error(CaptureState::Active, GenerationState::Failed, "Direct3D 11 GPU compute backend is not initialized.");
    }
#endif
    (void)target;
    pacer_.end_high_precision();
}
} // namespace qfg
