#pragma once

#include "core/types.hpp"
#include <string>

namespace qfg {

struct AppConfig {
    bool start_with_windows        = false;
    bool start_minimized           = false;
    bool safe_mode                 = false;
    CaptureApi capture_api         = CaptureApi::Auto;
    GpuBackendType gpu_backend     = GpuBackendType::Auto;
    int preferred_gpu_index        = 0;
    int max_frame_queue_depth      = 1;
    bool allow_tearing_present     = true;
    bool enable_live_overlay       = true;
    bool capture_cursor            = false;
    std::string toggle_hotkey      = "Ctrl+Alt+S";
    std::string log_level          = "INFO";
    FrameGenConfig default_fg;
    EnhancementConfig default_enhance;
    HudOverlayConfig hud_overlay;
};

class ConfigManager {
public:
    static bool save(const std::string& path, const AppConfig& cfg, std::string* error_out = nullptr);
    static bool load(const std::string& path, AppConfig& cfg_out, std::string* error_out = nullptr);
    static bool create_backup(const std::string& path, const std::string& backup_path);
    static void validate_and_clamp(AppConfig& cfg);
};

} // namespace qfg
