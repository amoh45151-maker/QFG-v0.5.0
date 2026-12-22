#pragma once
#include "profiles/profile_manager.hpp"
#include <string>
#include <vector>

namespace qfg {
struct RunningWindowInfo {
    uintptr_t native_handle = 0;
    std::string title, executable_name;
    uint32_t width = 0, height = 0;
};
class GameLibrary {
public:
    explicit GameLibrary(std::string storage_path);
    bool load();
    bool save() const;
    std::string add_game_manual(const std::string& name, const std::string& exe_path);
    bool remove_game(const std::string& id);
    bool update_game(const GameProfile& profile);
    size_t scan_installed_games();
    static std::vector<RunningWindowInfo> enumerate_active_windows();
    ProfileManager& profiles() noexcept { return profiles_; }
    const ProfileManager& profiles() const noexcept { return profiles_; }
private:
    std::string storage_path_;
    ProfileManager profiles_;
};
} // namespace qfg
