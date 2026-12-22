#pragma once
#include "core/types.hpp"
#include <string>
#include <vector>
#include <optional>

namespace qfg {
struct GameProfile {
    std::string id, name, executable_path, window_title_hint;
    CaptureApi capture_api = CaptureApi::Auto;
    GpuBackendType gpu_backend = GpuBackendType::Auto;
    FrameGenConfig frame_gen;
    EnhancementConfig enhance;
    bool frame_pacing_enabled = true;
    std::string compatibility_status = "Unverified (Borderless Windowed Recommended)";
};

class ProfileManager {
public:
    bool load(const std::string& path);
    bool save(const std::string& path) const;
    std::string add_profile(GameProfile profile);
    bool update_profile(const GameProfile& profile);
    bool remove_profile(const std::string& id);
    std::optional<GameProfile> find_by_id(const std::string& id) const;
    std::optional<GameProfile> find_by_executable(const std::string& exe) const;
    const std::vector<GameProfile>& all() const noexcept { return profiles_; }
private:
    std::vector<GameProfile> profiles_;
};
} // namespace qfg
