#include "games/game_library.hpp"
#include <algorithm>
#include <filesystem>
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <dwmapi.h>
#endif

namespace qfg {
GameLibrary::GameLibrary(std::string sp) : storage_path_(std::move(sp)) {}
bool GameLibrary::load() { return profiles_.load(storage_path_); }
bool GameLibrary::save() const { return profiles_.save(storage_path_); }

std::string GameLibrary::add_game_manual(const std::string& name, const std::string& exe_path) {
    GameProfile p;
    p.name = name.empty() ? std::filesystem::path(exe_path).stem().string() : name;
    p.executable_path = exe_path; p.window_title_hint = p.name;
    p.frame_gen.enabled = true; p.frame_gen.ratio = GenerationRatio::X2; p.frame_gen.latency_mode = LatencyMode::Balanced;
    p.compatibility_status = std::filesystem::exists(exe_path) ? "Executable Found (Borderless Windowed Recommended)" : "Executable Path Not Found";
    auto id = profiles_.add_profile(p); save(); return id;
}
bool GameLibrary::remove_game(const std::string& id) { if (profiles_.remove_profile(id)) { save(); return true; } return false; }
bool GameLibrary::update_game(const GameProfile& p) { if (profiles_.update_profile(p)) { save(); return true; } return false; }

size_t GameLibrary::scan_installed_games() { return 0; }

std::vector<RunningWindowInfo> GameLibrary::enumerate_active_windows() {
    std::vector<RunningWindowInfo> res;
#ifdef _WIN32
    struct EnumCtx {
        std::vector<RunningWindowInfo>* list;
        DWORD self_pid;
    } ctx{&res, GetCurrentProcessId()};

    auto cb = [](HWND hwnd, LPARAM lp) -> BOOL {
        auto* c = reinterpret_cast<EnumCtx*>(lp);
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd)) return TRUE;

        // Skip tool windows and invisible DWM-cloaked UWP windows (Settings/Search/etc.)
        const LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if (ex & WS_EX_TOOLWINDOW) return TRUE;
        BOOL cloaked = FALSE;
        if (SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) {
            return TRUE;
        }

        // CRITICAL: Never list QFG's own main window or overlays as a capture target!
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == 0 || pid == c->self_pid) return TRUE;

        int len = GetWindowTextLengthW(hwnd);
        if (len <= 0) return TRUE;

        RECT r{};
        if (!GetClientRect(hwnd, &r)) return TRUE;
        const uint32_t w = uint32_t(std::max<LONG>(0, r.right - r.left));
        const uint32_t h = uint32_t(std::max<LONG>(0, r.bottom - r.top));
        if (w < 320 || h < 240) return TRUE;

        std::wstring wt(size_t(len + 1), L'\0');
        GetWindowTextW(hwnd, wt.data(), len + 1);
        int ulen = WideCharToMultiByte(CP_UTF8, 0, wt.c_str(), -1, nullptr, 0, nullptr, nullptr);
        std::string title(ulen > 1 ? size_t(ulen - 1) : 0, '\0');
        if (ulen > 1) WideCharToMultiByte(CP_UTF8, 0, wt.c_str(), -1, title.data(), ulen, nullptr, nullptr);

        // Exclude Windows desktop shell / Program Manager
        if (title == "Program Manager" || title == "Windows Input Experience" || title == "Microsoft Text Input Application") {
            return TRUE;
        }

        std::string exe = "Unknown";
        HANDLE pr = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (pr) {
            wchar_t pb[MAX_PATH] = {0};
            DWORD sz = MAX_PATH;
            if (QueryFullProcessImageNameW(pr, 0, pb, &sz)) {
                std::wstring wexe = std::filesystem::path(pb).filename().wstring();
                int elen = WideCharToMultiByte(CP_UTF8, 0, wexe.c_str(), -1, nullptr, 0, nullptr, nullptr);
                if (elen > 1) {
                    exe.assign(size_t(elen - 1), '\0');
                    WideCharToMultiByte(CP_UTF8, 0, wexe.c_str(), -1, exe.data(), elen, nullptr, nullptr);
                }
            }
            CloseHandle(pr);
        }
        if (exe == "QFG.exe" || exe == "explorer.exe" && title == "Program Manager") return TRUE;

        c->list->push_back({reinterpret_cast<uintptr_t>(hwnd), std::move(title), std::move(exe), w, h});
        return TRUE;
    };
    EnumWindows(cb, reinterpret_cast<LPARAM>(&ctx));
#endif
    return res;
}
} // namespace qfg
