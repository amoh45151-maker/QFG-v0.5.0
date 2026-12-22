#include "core/config.hpp"
#include "core/logger.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace qfg {
namespace {
std::string trim(const std::string& s) {
    const auto first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const auto last = s.find_last_not_of(" \t\r\n");
    return s.substr(first, last - first + 1);
}
bool parse_bool(const std::string& v, bool fallback) {
    if (v == "1" || v == "true" || v == "TRUE") return true;
    if (v == "0" || v == "false" || v == "FALSE") return false;
    return fallback;
}
} // namespace

void ConfigManager::validate_and_clamp(AppConfig& cfg) {
    cfg.max_frame_queue_depth = std::clamp(cfg.max_frame_queue_depth, 1, 3);
    cfg.preferred_gpu_index   = std::max(0, cfg.preferred_gpu_index);
    if (cfg.toggle_hotkey.empty()) cfg.toggle_hotkey = "Ctrl+Alt+S";
    if (cfg.hud_overlay.toggle_hotkey.empty()) cfg.hud_overlay.toggle_hotkey = "Ctrl+Alt+O";
    cfg.hud_overlay.opacity    = std::clamp(cfg.hud_overlay.opacity, 0.25f, 1.00f);
    cfg.hud_overlay.text_scale = std::clamp(cfg.hud_overlay.text_scale, 0.75f, 1.50f);

    cfg.default_fg.confidence_threshold     = std::clamp(cfg.default_fg.confidence_threshold, 0.10f, 0.95f);
    cfg.default_fg.scene_cut_threshold      = std::clamp(cfg.default_fg.scene_cut_threshold, 0.05f, 0.80f);
    cfg.default_fg.max_processing_budget_ms = std::clamp(cfg.default_fg.max_processing_budget_ms, 2.0, 33.0);
    cfg.default_fg.pyramid_levels           = std::clamp(cfg.default_fg.pyramid_levels, 1, 4);
    cfg.default_fg.search_radius            = std::clamp(cfg.default_fg.search_radius, 2, 16);

    cfg.default_enhance.sharpening_amount = std::clamp(cfg.default_enhance.sharpening_amount, 0.0f, 1.0f);
    cfg.default_enhance.denoise_strength  = std::clamp(cfg.default_enhance.denoise_strength, 0.0f, 1.0f);
    cfg.default_enhance.render_scale      = std::clamp(cfg.default_enhance.render_scale, 0.50f, 1.00f);
}

bool ConfigManager::save(const std::string& path, const AppConfig& in_cfg, std::string* error_out) {
    AppConfig cfg = in_cfg;
    validate_and_clamp(cfg);
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string tmp_path = path + ".tmp";
        std::ofstream out(tmp_path, std::ios::out | std::ios::trunc);
        if (!out.is_open()) { if (error_out) *error_out = "Unable to open temp config file: " + tmp_path; return false; }

        out << "# QFG — Frame Generation Configuration\nschema_version=4\n"
            << "start_with_windows=" << (cfg.start_with_windows ? "true" : "false") << "\n"
            << "start_minimized=" << (cfg.start_minimized ? "true" : "false") << "\n"
            << "safe_mode=" << (cfg.safe_mode ? "true" : "false") << "\n"
            << "capture_api=" << static_cast<int>(cfg.capture_api) << "\n"
            << "gpu_backend=" << static_cast<int>(cfg.gpu_backend) << "\n"
            << "preferred_gpu_index=" << cfg.preferred_gpu_index << "\n"
            << "max_frame_queue_depth=" << cfg.max_frame_queue_depth << "\n"
            << "allow_tearing_present=" << (cfg.allow_tearing_present ? "true" : "false") << "\n"
            << "enable_live_overlay=" << (cfg.enable_live_overlay ? "true" : "false") << "\n"
            << "capture_cursor=" << (cfg.capture_cursor ? "true" : "false") << "\n"
            << "toggle_hotkey=" << cfg.toggle_hotkey << "\n"
            << "log_level=" << cfg.log_level << "\n"
            << "fg.enabled=" << (cfg.default_fg.enabled ? "true" : "false") << "\n"
            << "fg.ratio=" << static_cast<int>(cfg.default_fg.ratio) << "\n"
            << "fg.latency_mode=" << static_cast<int>(cfg.default_fg.latency_mode) << "\n"
            << "fg.confidence_threshold=" << cfg.default_fg.confidence_threshold << "\n"
            << "fg.scene_cut_threshold=" << cfg.default_fg.scene_cut_threshold << "\n"
            << "fg.preserve_static_ui=" << (cfg.default_fg.preserve_static_ui ? "true" : "false") << "\n"
            << "fg.dynamic_overload_guard=" << (cfg.default_fg.dynamic_overload_guard ? "true" : "false") << "\n"
            << "fg.max_processing_budget_ms=" << cfg.default_fg.max_processing_budget_ms << "\n"
            << "fg.pyramid_levels=" << cfg.default_fg.pyramid_levels << "\n"
            << "fg.search_radius=" << cfg.default_fg.search_radius << "\n"
            << "enhance.preset=" << static_cast<int>(cfg.default_enhance.preset) << "\n"
            << "enhance.enable_sharpening=" << (cfg.default_enhance.enable_sharpening ? "true" : "false") << "\n"
            << "enhance.sharpening_amount=" << cfg.default_enhance.sharpening_amount << "\n"
            << "enhance.enable_denoise=" << (cfg.default_enhance.enable_denoise ? "true" : "false") << "\n"
            << "enhance.denoise_strength=" << cfg.default_enhance.denoise_strength << "\n"
            << "enhance.enable_edge_preserve=" << (cfg.default_enhance.enable_edge_preserve ? "true" : "false") << "\n"
            << "enhance.enable_spatial_upscale=" << (cfg.default_enhance.enable_spatial_upscale ? "true" : "false") << "\n"
            << "enhance.render_scale=" << cfg.default_enhance.render_scale << "\n"
            << "hud.enabled=" << (cfg.hud_overlay.enabled ? "true" : "false") << "\n"
            << "hud.position=" << static_cast<int>(cfg.hud_overlay.position) << "\n"
            << "hud.opacity=" << cfg.hud_overlay.opacity << "\n"
            << "hud.text_scale=" << cfg.hud_overlay.text_scale << "\n"
            << "hud.show_background=" << (cfg.hud_overlay.show_background ? "true" : "false") << "\n"
            << "hud.toggle_hotkey=" << cfg.hud_overlay.toggle_hotkey << "\n";
        out.flush(); out.close();

        std::error_code ec;
        std::filesystem::rename(tmp_path, path, ec);
        if (ec) {
            std::filesystem::copy_file(tmp_path, path, std::filesystem::copy_options::overwrite_existing, ec);
            std::filesystem::remove(tmp_path);
            if (ec) { if (error_out) *error_out = "Failed replacing config file: " + ec.message(); return false; }
        }
        return true;
    } catch (const std::exception& ex) {
        if (error_out) *error_out = ex.what();
        return false;
    }
}

bool ConfigManager::load(const std::string& path, AppConfig& cfg_out, std::string* error_out) {
    std::ifstream in(path);
    if (!in.is_open()) { if (error_out) *error_out = "Config file not found: " + path; return false; }
    AppConfig cfg;
    int schema_version = 1;
    std::string line;
    while (std::getline(in, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq));
        const std::string val = trim(line.substr(eq + 1));
        try {
            if (key == "schema_version") schema_version = std::stoi(val);
            else if (key == "start_with_windows") cfg.start_with_windows = parse_bool(val, false);
            else if (key == "start_minimized") cfg.start_minimized = parse_bool(val, false);
            else if (key == "safe_mode") cfg.safe_mode = parse_bool(val, false);
            else if (key == "capture_api") cfg.capture_api = static_cast<CaptureApi>(std::clamp(std::stoi(val), 0, 2));
            else if (key == "gpu_backend") cfg.gpu_backend = static_cast<GpuBackendType>(std::clamp(std::stoi(val), 0, 3));
            else if (key == "preferred_gpu_index") cfg.preferred_gpu_index = std::stoi(val);
            else if (key == "max_frame_queue_depth") cfg.max_frame_queue_depth = std::stoi(val);
            else if (key == "allow_tearing_present") cfg.allow_tearing_present = parse_bool(val, true);
            else if (key == "enable_live_overlay") cfg.enable_live_overlay = parse_bool(val, true);
            else if (key == "capture_cursor") cfg.capture_cursor = parse_bool(val, false);
            else if (key == "toggle_hotkey") cfg.toggle_hotkey = val;
            else if (key == "log_level") cfg.log_level = val;
            else if (key == "fg.enabled") cfg.default_fg.enabled = parse_bool(val, true);
            else if (key == "fg.ratio") {
                int r = std::stoi(val);
                if (r == 1 || r == 2 || r == 3 || r == 4) cfg.default_fg.ratio = static_cast<GenerationRatio>(r);
            }
            else if (key == "fg.latency_mode") cfg.default_fg.latency_mode = static_cast<LatencyMode>(std::clamp(std::stoi(val), 0, 3));
            else if (key == "fg.confidence_threshold") cfg.default_fg.confidence_threshold = std::stof(val);
            else if (key == "fg.scene_cut_threshold") cfg.default_fg.scene_cut_threshold = std::stof(val);
            else if (key == "fg.preserve_static_ui") cfg.default_fg.preserve_static_ui = parse_bool(val, true);
            else if (key == "fg.dynamic_overload_guard") cfg.default_fg.dynamic_overload_guard = parse_bool(val, true);
            else if (key == "fg.max_processing_budget_ms") cfg.default_fg.max_processing_budget_ms = std::stod(val);
            else if (key == "fg.pyramid_levels") cfg.default_fg.pyramid_levels = std::stoi(val);
            else if (key == "fg.search_radius") cfg.default_fg.search_radius = std::stoi(val);
            else if (key == "enhance.preset") cfg.default_enhance.preset = static_cast<QualityPreset>(std::clamp(std::stoi(val), 0, 3));
            else if (key == "enhance.enable_sharpening") cfg.default_enhance.enable_sharpening = parse_bool(val, true);
            else if (key == "enhance.sharpening_amount") cfg.default_enhance.sharpening_amount = std::stof(val);
            else if (key == "enhance.enable_denoise") cfg.default_enhance.enable_denoise = parse_bool(val, false);
            else if (key == "enhance.denoise_strength") cfg.default_enhance.denoise_strength = std::stof(val);
            else if (key == "enhance.enable_edge_preserve") cfg.default_enhance.enable_edge_preserve = parse_bool(val, true);
            else if (key == "enhance.enable_spatial_upscale") cfg.default_enhance.enable_spatial_upscale = parse_bool(val, false);
            else if (key == "enhance.render_scale") cfg.default_enhance.render_scale = std::stof(val);
            else if (key == "hud.enabled") cfg.hud_overlay.enabled = parse_bool(val, false);
            else if (key == "hud.position") cfg.hud_overlay.position = static_cast<OverlayPosition>(std::clamp(std::stoi(val), 0, 3));
            else if (key == "hud.opacity") cfg.hud_overlay.opacity = std::stof(val);
            else if (key == "hud.text_scale") cfg.hud_overlay.text_scale = std::stof(val);
            else if (key == "hud.show_background") cfg.hud_overlay.show_background = parse_bool(val, true);
            else if (key == "hud.toggle_hotkey") cfg.hud_overlay.toggle_hotkey = val;
        } catch (...) {
            QFG_LOG_WARN("Config", "Skipped malformed config value for key: " + key);
        }
    }
    if (schema_version < 3) {
        cfg.default_fg.enabled = true;
        cfg.default_fg.max_processing_budget_ms = std::max(cfg.default_fg.max_processing_budget_ms, 14.0);
    }
    if (schema_version < 4) {
        cfg.hud_overlay.enabled = false;
    }
    validate_and_clamp(cfg);
    cfg_out = cfg;
    return true;
}

bool ConfigManager::create_backup(const std::string& path, const std::string& backup_path) {
    std::error_code ec;
    if (!std::filesystem::exists(path)) return false;
    const std::filesystem::path bp(backup_path);
    if (bp.has_parent_path()) std::filesystem::create_directories(bp.parent_path(), ec);
    return std::filesystem::copy_file(path, backup_path, std::filesystem::copy_options::overwrite_existing, ec);
}
} // namespace qfg
