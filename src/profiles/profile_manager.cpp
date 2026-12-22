#include "profiles/profile_manager.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace qfg {
namespace {
std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return char(std::tolower(c)); });
    return s;
}
std::string clean(std::string s) {
    std::replace(s.begin(), s.end(), '\n', ' '); std::replace(s.begin(), s.end(), '\r', ' '); return s;
}
} // namespace

std::string ProfileManager::add_profile(GameProfile p) {
    if (p.id.empty()) p.id = "game_" + std::to_string(profiles_.size() + 1) + "_" + std::to_string(std::hash<std::string>{}(p.name + p.executable_path) & 0xFFFF);
    profiles_.push_back(p); return p.id;
}
bool ProfileManager::update_profile(const GameProfile& p) {
    for (auto& x : profiles_) {
        if (x.id == p.id) { x = p; return true; }
    }
    return false;
}
bool ProfileManager::remove_profile(const std::string& id) {
    auto n = profiles_.size();
    profiles_.erase(std::remove_if(profiles_.begin(), profiles_.end(), [&](const GameProfile& x){ return x.id == id; }), profiles_.end());
    return profiles_.size() != n;
}
std::optional<GameProfile> ProfileManager::find_by_id(const std::string& id) const {
    for (const auto& x : profiles_) {
        if (x.id == id) return x;
    }
    return std::nullopt;
}
std::optional<GameProfile> ProfileManager::find_by_executable(const std::string& exe) const {
    auto needle = to_lower(std::filesystem::path(exe).filename().string());
    for (const auto& x : profiles_) if (!needle.empty() && to_lower(std::filesystem::path(x.executable_path).filename().string()) == needle) return x;
    return std::nullopt;
}
bool ProfileManager::save(const std::string& path) const {
    std::filesystem::path p(path);
    if (p.has_parent_path()) { std::error_code ec; std::filesystem::create_directories(p.parent_path(), ec); }
    std::ofstream out(path, std::ios::out | std::ios::trunc);
    if (!out.is_open()) return false;
    out << "# QFG Game Profiles v1\n";
    for (const auto& g : profiles_) {
        out << "[profile]\nid=" << clean(g.id) << "\nname=" << clean(g.name) << "\nexe=" << clean(g.executable_path)
            << "\nwindow_hint=" << clean(g.window_title_hint) << "\ncapture_api=" << int(g.capture_api)
            << "\ngpu_backend=" << int(g.gpu_backend) << "\nfg_enabled=" << (g.frame_gen.enabled?1:0)
            << "\nfg_ratio=" << int(g.frame_gen.ratio) << "\nfg_latency=" << int(g.frame_gen.latency_mode)
            << "\nfg_conf=" << g.frame_gen.confidence_threshold << "\nfg_scenecut=" << g.frame_gen.scene_cut_threshold
            << "\nfg_ui=" << (g.frame_gen.preserve_static_ui?1:0) << "\nenh_preset=" << int(g.enhance.preset)
            << "\nenh_sharp_on=" << (g.enhance.enable_sharpening?1:0) << "\nenh_sharp_amt=" << g.enhance.sharpening_amount
            << "\nenh_denoise_on=" << (g.enhance.enable_denoise?1:0) << "\nenh_upscale_on=" << (g.enhance.enable_spatial_upscale?1:0)
            << "\nframe_pacing=" << (g.frame_pacing_enabled?1:0) << "\ncompat=" << clean(g.compatibility_status) << "\n[end]\n";
    }
    return true;
}
bool ProfileManager::load(const std::string& path) {
    std::ifstream in(path); if (!in.is_open()) return false;
    profiles_.clear(); GameProfile cur; bool inside = false; std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "[profile]") { cur = GameProfile{}; inside = true; continue; }
        if (line == "[end]") { if (inside && !cur.name.empty()) profiles_.push_back(cur); inside = false; continue; }
        if (!inside) continue;
        auto eq = line.find('='); if (eq == std::string::npos) continue;
        auto k = line.substr(0, eq), v = line.substr(eq + 1);
        try {
            if (k == "id") cur.id = v; else if (k == "name") cur.name = v; else if (k == "exe") cur.executable_path = v;
            else if (k == "window_hint") cur.window_title_hint = v;
            else if (k == "capture_api") cur.capture_api = static_cast<CaptureApi>(std::stoi(v));
            else if (k == "gpu_backend") cur.gpu_backend = static_cast<GpuBackendType>(std::stoi(v));
            else if (k == "fg_enabled") cur.frame_gen.enabled = (std::stoi(v) != 0);
            else if (k == "fg_ratio") cur.frame_gen.ratio = static_cast<GenerationRatio>(std::stoi(v));
            else if (k == "fg_latency") cur.frame_gen.latency_mode = static_cast<LatencyMode>(std::stoi(v));
            else if (k == "fg_conf") cur.frame_gen.confidence_threshold = std::stof(v);
            else if (k == "fg_scenecut") cur.frame_gen.scene_cut_threshold = std::stof(v);
            else if (k == "fg_ui") cur.frame_gen.preserve_static_ui = (std::stoi(v) != 0);
            else if (k == "enh_preset") cur.enhance.preset = static_cast<QualityPreset>(std::stoi(v));
            else if (k == "enh_sharp_on") cur.enhance.enable_sharpening = (std::stoi(v) != 0);
            else if (k == "enh_sharp_amt") cur.enhance.sharpening_amount = std::stof(v);
            else if (k == "enh_denoise_on") cur.enhance.enable_denoise = (std::stoi(v) != 0);
            else if (k == "enh_upscale_on") cur.enhance.enable_spatial_upscale = (std::stoi(v) != 0);
            else if (k == "frame_pacing") cur.frame_pacing_enabled = (std::stoi(v) != 0);
            else if (k == "compat") cur.compatibility_status = v;
        } catch (...) {}
    }
    return true;
}
} // namespace qfg
