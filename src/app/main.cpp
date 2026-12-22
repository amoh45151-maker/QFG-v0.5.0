#include "app/qfg_app.hpp"
#include "presentation/presentation_engine.hpp"
#include <cstring>
#include <filesystem>
#include <iostream>

#if defined(_WIN32) && defined(QFG_WITH_IMGUI)
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <dwmapi.h>
  #include <shlobj.h>
  #include "ui/qfg_ui.hpp"
  #include "imgui.h"
  #include "imgui_impl_win32.h"
  #include "imgui_impl_dx11.h"

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace {
constexpr int kQfgToggleCaptureHotkeyId = 0x5146;
constexpr int kQfgToggleOverlayHotkeyId = 0x514F;

qfg::PresentationEngine* g_pres = nullptr;
qfg::QfgApplication*     g_app  = nullptr;

LRESULT WINAPI QfgWndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam)) return true;
    if (msg == WM_HOTKEY && g_app) {
        if (wParam == kQfgToggleCaptureHotkeyId) {
            std::string status;
            g_app->toggle_foreground_capture(&status);
            QFG_LOG_INFO("Hotkey", status);
            return 0;
        }
        if (wParam == kQfgToggleOverlayHotkeyId) {
            g_app->toggle_hud_overlay();
            return 0;
        }
    }
    if (msg == WM_SIZE && g_pres && wParam != SIZE_MINIMIZED) {
        g_pres->resize(LOWORD(lParam), HIWORD(lParam));
        return 0;
    }
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}

std::string win_data_dir() {
    char p[MAX_PATH] = {0};
    return SUCCEEDED(SHGetFolderPathA(nullptr, CSIDL_APPDATA, nullptr, 0, p))
        ? (std::filesystem::path(p) / "QFG").string()
        : "./qfg_data";
}

qfg::UiFontSet load_unicode_fonts() {
    qfg::UiFontSet fs;
    ImGuiIO& io = ImGui::GetIO();

    // Extended Unicode ranges: Basic Latin + Latin-1 + General Punctuation (includes em-dash U+2014 & bullets)
    // + Arabic presentation forms so Arabic Windows titles never show as "?????"
    static const ImWchar kUnicodeRanges[] = {
        0x0020, 0x00FF,
        0x2000, 0x206F,
        0x25A0, 0x25FF,
        0x0600, 0x06FF,
        0xFB50, 0xFDFF,
        0xFE70, 0xFEFF,
        0
    };

    const char* reg_path  = "C:\\Windows\\Fonts\\segoeui.ttf";
    const char* bold_path = "C:\\Windows\\Fonts\\segoeuib.ttf";
    const bool has_reg  = std::filesystem::exists(reg_path);
    const bool has_bold = std::filesystem::exists(bold_path);

    if (has_reg) {
        fs.regular = io.Fonts->AddFontFromFileTTF(reg_path, 16.5f, nullptr, kUnicodeRanges);
        fs.caption = io.Fonts->AddFontFromFileTTF(reg_path, 13.5f, nullptr, kUnicodeRanges);
    }
    if (has_bold) {
        fs.bold    = io.Fonts->AddFontFromFileTTF(bold_path, 17.5f, nullptr, kUnicodeRanges);
        fs.metric  = io.Fonts->AddFontFromFileTTF(bold_path, 30.0f, nullptr, kUnicodeRanges);
    } else if (has_reg) {
        fs.bold    = io.Fonts->AddFontFromFileTTF(reg_path, 17.5f, nullptr, kUnicodeRanges);
        fs.metric  = io.Fonts->AddFontFromFileTTF(reg_path, 30.0f, nullptr, kUnicodeRanges);
    }
    if (!fs.regular) {
        fs.regular = io.Fonts->AddFontDefault();
    }
    return fs;
}
} // namespace

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR lpCmdLine, int nCmdShow) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    const bool safe_mode = (lpCmdLine && std::strstr(lpCmdLine, "--safe-mode") != nullptr);

    HICON app_icon = LoadIconW(hInst, L"IDI_QFG_ICON");
    if (!app_icon) app_icon = LoadIconW(nullptr, IDI_APPLICATION);

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_CLASSDC;
    wc.lpfnWndProc   = QfgWndProc;
    wc.hInstance     = hInst;
    wc.hIcon         = app_icon;
    wc.hIconSm       = app_icon;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = L"QFGMainWnd";
    RegisterClassExW(&wc);

    // Explicit Unicode escape \u2014 guarantees crisp "QFG — Frame Generation" title on every Windows locale
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"QFG \u2014 Frame Generation", WS_OVERLAPPEDWINDOW,
                              100, 100, 1340, 840, nullptr, nullptr, hInst, nullptr);

    // Enable native Windows 10/11 dark title bar to match the QFG dark visual identity
    const BOOL dark_mode = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark_mode, sizeof(dark_mode));

    qfg::PresentationEngine pres; g_pres = &pres; std::string perr;
    if (!pres.initialize(reinterpret_cast<uintptr_t>(hwnd), 1340, 840, true, 1, &perr)) {
        MessageBoxW(nullptr, L"Failed to initialize Direct3D 11 presentation.", L"QFG \u2014 Startup Error", MB_ICONERROR);
        return 1;
    }

    qfg::QfgApplication app; g_app = &app;
    app.initialize(win_data_dir(), safe_mode);

    ShowWindow(hwnd, app.config().start_minimized ? SW_MINIMIZE : nCmdShow);
    UpdateWindow(hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    const auto fonts = load_unicode_fonts();

    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(pres.device(), pres.context());

    auto reg_hotkey = [&](int id, const std::string& spec, const char* label) {
        const auto hk = qfg::QfgApplication::parse_hotkey(spec);
        if (hk.valid) {
            UINT mods = MOD_NOREPEAT | (hk.ctrl ? MOD_CONTROL : 0) | (hk.alt ? MOD_ALT : 0) | (hk.shift ? MOD_SHIFT : 0);
            if (RegisterHotKey(hwnd, id, mods, hk.virtual_key)) {
                QFG_LOG_INFO("Hotkey", std::string("Registered ") + label + " hotkey: " + spec);
            }
        }
    };
    reg_hotkey(kQfgToggleCaptureHotkeyId, app.config().toggle_hotkey, "capture toggle");
    reg_hotkey(kQfgToggleOverlayHotkeyId, app.config().hud_overlay.toggle_hotkey, "overlay toggle");

    qfg::QfgUserInterface ui(app);
    ui.set_fonts(fonts);
    ui.apply_theme();

    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) done = true;
        }
        if (done) break;

        // Keep external In-Game Performance Overlay updating smoothly even when QFG is minimized
        app.tick_hud_overlay(false);

        if (IsIconic(hwnd)) {
            Sleep(30);
            continue;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        ui.render();
        ImGui::Render();

        const float clr[4] = {0.043f, 0.055f, 0.078f, 1.0f};
        ID3D11RenderTargetView* rtv = pres.rtv();
        pres.context()->OMSetRenderTargets(1, &rtv, nullptr);
        pres.context()->ClearRenderTargetView(rtv, clr);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        double pm = 0.0;
        pres.present(true, pm);
    }

    UnregisterHotKey(hwnd, kQfgToggleCaptureHotkeyId);
    UnregisterHotKey(hwnd, kQfgToggleOverlayHotkeyId);
    g_app = nullptr;
    app.shutdown();
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    g_pres = nullptr;
    pres.shutdown();
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, hInst);
    return 0;
}
#else
int main(int argc, char** argv) {
    bool safe_mode = false;
    for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], "--safe-mode") == 0) safe_mode = true;
    qfg::QfgApplication app; app.initialize("./qfg_runtime_data", safe_mode);
    std::cout << qfg::DiagnosticsEngine::export_diagnostic_bundle(app.hardware(), app.diagnostics()) << "\n";
    std::cout << "[Validation Gate] Internal Validation Build — Physical RX 7700 XT GPU Validation Pending.\n";
    app.shutdown();
    return 0;
}
#endif
