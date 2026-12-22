#pragma once
#ifdef QFG_WITH_IMGUI
#include "app/qfg_app.hpp"
#include "imgui.h"
#include <string>

namespace qfg {

struct UiFontSet {
    ImFont* regular = nullptr;
    ImFont* bold    = nullptr;
    ImFont* metric  = nullptr;
    ImFont* caption = nullptr;
};

class QfgUserInterface {
public:
    explicit QfgUserInterface(QfgApplication& app);

    void set_fonts(const UiFontSet& fonts) { fonts_ = fonts; }
    void apply_theme();
    void render();

private:
    enum class NavTab : int {
        Home = 0,
        FrameGeneration,
        ImageQuality,
        Performance,
        OverlaySettings,
        Benchmark,
        Hardware,
        Settings,
        Diagnostics,
        About
    };

    void draw_qfg_logo(ImDrawList* dl, ImVec2 center, float radius);
    void draw_status_pill(const char* label, const char* value, ImVec4 color);
    void draw_metric_card(const char* id, const char* title, const std::string& value,
                          const char* subtitle, ImVec4 accent_col, float width);

    void draw_sidebar();
    void draw_top_header();
    void draw_home();
    void draw_frame_generation();
    void draw_image_quality();
    void draw_performance();
    void draw_overlay_settings();
    void draw_benchmark();
    void draw_hardware();
    void draw_settings();
    void draw_diagnostics();
    void draw_about();

    QfgApplication& app_;
    UiFontSet fonts_{};
    NavTab current_tab_ = NavTab::Home;
    int selected_window_idx_ = 0;
    std::string status_banner_;
    bool status_is_error_ = false;
    int bench_mode_idx_ = 0, bench_dur_idx_ = 0; float bench_custom_sec_ = 45.0f, bench_warmup_sec_ = 5.0f;
    int cmp_base_idx_ = 0, cmp_cand_idx_ = 1;
};

} // namespace qfg
#endif
