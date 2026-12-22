#include "presentation/hud_overlay.hpp"
#include "core/logger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
  #include <objidl.h>
  #include <gdiplus.h>
#endif

namespace qfg {

std::string PerformanceHudOverlay::format_with_commas(uint64_t value) {
    std::string s = std::to_string(value);
    std::string out;
    int count = 0;
    for (auto it = s.rbegin(); it != s.rend(); ++it) {
        if (count > 0 && count % 3 == 0) out.push_back(',');
        out.push_back(*it);
        ++count;
    }
    std::reverse(out.begin(), out.end());
    return out;
}

std::string PerformanceHudOverlay::format_mode_label(const HudOverlayData& d) {
    if (d.ratio == GenerationRatio::Off || d.gen_state == GenerationState::Idle || d.gen_state == GenerationState::Paused) {
        return "OFF";
    }
    if (d.gen_state == GenerationState::Failed) return "FAILED";
    return std::string(to_string(d.ratio)) + " " + to_string(d.latency_mode);
}

RectI PerformanceHudOverlay::compute_hud_bounds(const RectI& anchor_rect,
                                                OverlayPosition pos,
                                                int32_t hud_width,
                                                int32_t hud_height,
                                                int32_t margin) noexcept {
    int32_t x = anchor_rect.left + margin;
    int32_t y = anchor_rect.top  + margin;
    switch (pos) {
        case OverlayPosition::TopLeft:     x = anchor_rect.left + margin;               y = anchor_rect.top + margin; break;
        case OverlayPosition::TopRight:    x = anchor_rect.right - hud_width - margin;  y = anchor_rect.top + margin; break;
        case OverlayPosition::BottomLeft:  x = anchor_rect.left + margin;               y = anchor_rect.bottom - hud_height - margin; break;
        case OverlayPosition::BottomRight: x = anchor_rect.right - hud_width - margin;  y = anchor_rect.bottom - hud_height - margin; break;
    }
    return RectI{x, y, x + hud_width, y + hud_height};
}

#ifdef _WIN32
namespace {
LRESULT CALLBACK HudOverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    return DefWindowProcW(hwnd, msg, wp, lp);
}
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
    if (n <= 1) return L"";
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), n);
    return w;
}
void add_rounded_rect(Gdiplus::GraphicsPath& path, float x, float y, float w, float h, float r) {
    const float d = r * 2.0f;
    path.AddArc(x, y, d, d, 180.0f, 90.0f);
    path.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
    path.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
    path.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}
} // namespace
#endif

bool PerformanceHudOverlay::initialize(std::string* error_out) {
    shutdown();
#ifdef _WIN32
    Gdiplus::GdiplusStartupInput gsi;
    if (Gdiplus::GdiplusStartup(&gdip_token_, &gsi, nullptr) != Gdiplus::Ok) {
        if (error_out) *error_out = "GDI+ startup failed for Minimal Performance Overlay.";
        return false;
    }
    gdip_started_ = true;

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = HudOverlayWndProc;
    wc.hInstance     = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"QFGMinimalHudOverlayClass";
    RegisterClassExW(&wc);

    const DWORD ex_style = WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    hwnd_ = CreateWindowExW(ex_style, wc.lpszClassName, L"QFG Overlay",
                            WS_POPUP, 16, 16, 226, 104, nullptr, nullptr, wc.hInstance, nullptr);
    if (!hwnd_) {
        if (error_out) *error_out = "Failed creating Minimal Performance Overlay window.";
        shutdown();
        return false;
    }
    excluded_from_capture_ = (SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE) == TRUE);
    initialized_ = true;
    visible_     = false;
    return true;
#else
    if (error_out) *error_out = "Performance HUD Overlay requires Windows.";
    return false;
#endif
}

void PerformanceHudOverlay::shutdown() {
#ifdef _WIN32
    if (hwnd_) { DestroyWindow(hwnd_); hwnd_ = nullptr; }
    if (gdip_started_) { Gdiplus::GdiplusShutdown(gdip_token_); gdip_started_ = false; }
#endif
    initialized_ = false;
    visible_ = false;
    excluded_from_capture_ = false;
}

void PerformanceHudOverlay::update(const HudOverlayConfig& cfg,
                                   const HudOverlayData& data,
                                   uintptr_t target_window_handle) {
#ifdef _WIN32
    if (!initialized_ || !hwnd_) return;
    if (!cfg.enabled) {
        if (visible_) { ShowWindow(hwnd_, SW_HIDE); visible_ = false; }
        return;
    }

    const float sc = std::clamp(cfg.text_scale, 0.75f, 1.50f);
    const int32_t hud_w = static_cast<int32_t>(std::lround(226.0f * sc));
    const int32_t hud_h = static_cast<int32_t>(std::lround(104.0f * sc));

    RectI anchor{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (target_window_handle != 0) {
        HWND th = reinterpret_cast<HWND>(target_window_handle);
        if (IsWindow(th) && IsWindowVisible(th) && !IsIconic(th)) {
            RECT cr{};
            if (GetClientRect(th, &cr)) {
                POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
                ClientToScreen(th, &tl); ClientToScreen(th, &br);
                if (br.x - tl.x >= 320 && br.y - tl.y >= 240) anchor = {tl.x, tl.y, br.x, br.y};
            }
        }
    }

    const RectI bounds = compute_hud_bounds(anchor, cfg.position, hud_w, hud_h, 16);
    render_layered_gdiplus(cfg, data, bounds);

    if (!visible_) { ShowWindow(hwnd_, SW_SHOWNOACTIVATE); visible_ = true; }
    SetWindowPos(hwnd_, HWND_TOPMOST, bounds.left, bounds.top, bounds.width(), bounds.height(),
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
#else
    (void)cfg; (void)data; (void)target_window_handle;
#endif
}

#ifdef _WIN32
void PerformanceHudOverlay::render_layered_gdiplus(const HudOverlayConfig& cfg,
                                                   const HudOverlayData& data,
                                                   const RectI& bounds) {
    const int w = bounds.width(), h = bounds.height();
    if (w <= 0 || h <= 0) return;

    HDC screen_dc = GetDC(nullptr);
    HDC mem_dc    = CreateCompatibleDC(screen_dc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w; bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32; bmi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bmp = CreateDIBSection(mem_dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!bmp) { DeleteDC(mem_dc); ReleaseDC(nullptr, screen_dc); return; }
    HGDIOBJ old_bmp = SelectObject(mem_dc, bmp);
    std::memset(bits, 0, static_cast<size_t>(w) * h * 4);

    {
        Gdiplus::Graphics g(mem_dc);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);

        const float sc = std::clamp(cfg.text_scale, 0.75f, 1.50f);
        const BYTE bg_a = static_cast<BYTE>(std::clamp(cfg.opacity * 218.0f, 35.0f, 240.0f));
        const BYTE fg_a = static_cast<BYTE>(std::clamp((0.60f + 0.40f * cfg.opacity) * 255.0f, 150.0f, 255.0f));

        if (cfg.show_background) {
            Gdiplus::GraphicsPath card;
            add_rounded_rect(card, 1.0f, 1.0f, float(w - 2), float(h - 2), 8.0f * sc);
            Gdiplus::SolidBrush bg(Gdiplus::Color(bg_a, 11, 15, 22));
            g.FillPath(&bg, &card);
            Gdiplus::Pen brd(Gdiplus::Color(static_cast<BYTE>(bg_a * 0.8f), 36, 50, 72), 1.0f);
            g.DrawPath(&brd, &card);
        }

        Gdiplus::FontFamily ff(L"Segoe UI");
        Gdiplus::Font f_lbl(&ff, 9.0f * sc, Gdiplus::FontStyleRegular, Gdiplus::UnitPoint);
        Gdiplus::Font f_val(&ff, 9.2f * sc, Gdiplus::FontStyleBold,    Gdiplus::UnitPoint);

        Gdiplus::SolidBrush br_cyan(Gdiplus::Color(fg_a, 0, 212, 255));
        Gdiplus::SolidBrush br_muted(Gdiplus::Color(fg_a, 152, 166, 189));
        Gdiplus::SolidBrush br_white(Gdiplus::Color(fg_a, 238, 244, 252));
        Gdiplus::SolidBrush br_green(Gdiplus::Color(fg_a, 24, 216, 136));

        const float px = 12.0f * sc;
        const float vx = 118.0f * sc;
        float y = 10.0f * sc;

        auto row = [&](const wchar_t* label, const std::string& val, Gdiplus::Brush* vb) {
            g.DrawString(label, -1, &f_lbl, Gdiplus::PointF(px, y), &br_muted);
            const std::wstring wv = utf8_to_wide(val);
            g.DrawString(wv.c_str(), -1, &f_val, Gdiplus::PointF(vx, y), vb);
            y += 21.0f * sc;
        };

        char b[32];
        std::snprintf(b, sizeof(b), "%.0f FPS", data.native_fps);
        row(L"Native FPS:", b, &br_white);

        std::snprintf(b, sizeof(b), "%.0f FPS", data.generated_fps);
        row(L"Generated FPS:", b, (data.generated_fps > 0.5) ? &br_cyan : &br_muted);

        std::snprintf(b, sizeof(b), "%.1f ms", data.processing_ms);
        row(L"Latency:", b, &br_white);

        row(L"Mode:", format_mode_label(data),
            (data.gen_state == GenerationState::Active) ? &br_green : &br_muted);
    }

    POINT pt_dst{bounds.left, bounds.top}, pt_src{0, 0};
    SIZE sz{w, h};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd_, screen_dc, &pt_dst, &sz, mem_dc, &pt_src, 0, &bf, ULW_ALPHA);

    SelectObject(mem_dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(mem_dc);
    ReleaseDC(nullptr, screen_dc);
}
#endif

} // namespace qfg
