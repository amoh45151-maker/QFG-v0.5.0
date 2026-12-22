#ifdef QFG_WITH_IMGUI
#include "ui/qfg_ui.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace qfg {

namespace {
const ImVec4 kColBgCanvas    (0.043f, 0.055f, 0.078f, 1.00f); // #0B0E14
const ImVec4 kColBgSidebar   (0.055f, 0.071f, 0.102f, 1.00f); // #0E121A
const ImVec4 kColCard        (0.075f, 0.094f, 0.137f, 1.00f); // #131823
const ImVec4 kColCardElev    (0.098f, 0.125f, 0.184f, 1.00f); // #19202F
const ImVec4 kColBorder      (0.145f, 0.184f, 0.255f, 1.00f); // #252F41
const ImVec4 kColCyan        (0.000f, 0.831f, 1.000f, 1.00f); // #00D4FF
const ImVec4 kColCyanDim     (0.000f, 0.560f, 0.720f, 0.35f);
const ImVec4 kColGreen       (0.063f, 0.785f, 0.506f, 1.00f); // #10C881
const ImVec4 kColAmber       (0.961f, 0.659f, 0.145f, 1.00f); // #F5A825
const ImVec4 kColRed         (0.937f, 0.298f, 0.341f, 1.00f); // #EF4C57
const ImVec4 kColTextPrimary (0.937f, 0.957f, 0.984f, 1.00f);
const ImVec4 kColTextMuted   (0.557f, 0.616f, 0.714f, 1.00f);

ImVec4 gen_state_color(GenerationState s) {
    switch (s) {
        case GenerationState::Active:       return kColGreen;
        case GenerationState::Initializing: return kColCyan;
        case GenerationState::Paused:       return kColAmber;
        case GenerationState::Failed:       return kColRed;
        case GenerationState::Idle:         return kColTextMuted;
    }
    return kColTextMuted;
}

ImVec4 cap_state_color(CaptureState s) {
    switch (s) {
        case CaptureState::Active: return kColGreen;
        case CaptureState::Paused: return kColAmber;
        case CaptureState::Failed: return kColRed;
        case CaptureState::Idle:   return kColTextMuted;
    }
    return kColTextMuted;
}
} // namespace

QfgUserInterface::QfgUserInterface(QfgApplication& app) : app_(app) {}

void QfgUserInterface::apply_theme() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding    = 0.0f;
    s.ChildRounding     = 10.0f;
    s.FrameRounding     = 7.0f;
    s.PopupRounding     = 8.0f;
    s.GrabRounding      = 6.0f;
    s.ScrollbarRounding = 8.0f;
    s.TabRounding       = 7.0f;
    s.WindowBorderSize  = 0.0f;
    s.ChildBorderSize   = 1.0f;
    s.FrameBorderSize   = 1.0f;
    s.WindowPadding     = ImVec2(0.0f, 0.0f);
    s.FramePadding      = ImVec2(12.0f, 8.0f);
    s.ItemSpacing       = ImVec2(10.0f, 10.0f);
    s.ScrollbarSize     = 10.0f;

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]         = kColBgCanvas;
    c[ImGuiCol_ChildBg]          = kColCard;
    c[ImGuiCol_PopupBg]          = kColCardElev;
    c[ImGuiCol_Border]           = kColBorder;
    c[ImGuiCol_FrameBg]          = ImVec4(0.094f, 0.118f, 0.169f, 1.00f);
    c[ImGuiCol_FrameBgHovered]   = ImVec4(0.125f, 0.161f, 0.231f, 1.00f);
    c[ImGuiCol_FrameBgActive]    = ImVec4(0.145f, 0.196f, 0.286f, 1.00f);
    c[ImGuiCol_Button]           = ImVec4(0.000f, 0.545f, 0.725f, 0.92f);
    c[ImGuiCol_ButtonHovered]    = ImVec4(0.000f, 0.675f, 0.875f, 1.00f);
    c[ImGuiCol_ButtonActive]     = ImVec4(0.000f, 0.450f, 0.620f, 1.00f);
    c[ImGuiCol_Header]           = ImVec4(0.000f, 0.560f, 0.740f, 0.28f);
    c[ImGuiCol_HeaderHovered]    = ImVec4(0.000f, 0.650f, 0.850f, 0.36f);
    c[ImGuiCol_HeaderActive]     = ImVec4(0.000f, 0.720f, 0.920f, 0.45f);
    c[ImGuiCol_CheckMark]        = kColCyan;
    c[ImGuiCol_SliderGrab]       = kColCyan;
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.28f, 0.90f, 1.00f, 1.00f);
    c[ImGuiCol_Separator]        = kColBorder;
    c[ImGuiCol_Text]             = kColTextPrimary;
    c[ImGuiCol_TextDisabled]     = kColTextMuted;
    c[ImGuiCol_PlotLines]        = kColCyan;
    c[ImGuiCol_PlotLinesHovered] = kColGreen;
    c[ImGuiCol_PlotHistogram]    = kColCyan;
}

void QfgUserInterface::draw_qfg_logo(ImDrawList* dl, ImVec2 center, float r) {
    const ImU32 bg  = ImGui::GetColorU32(ImVec4(0.08f, 0.11f, 0.17f, 1.0f));
    const ImU32 brd = ImGui::GetColorU32(ImVec4(0.00f, 0.68f, 0.86f, 0.85f));
    const ImU32 cyn = ImGui::GetColorU32(kColCyan);
    const ImU32 wht = ImGui::GetColorU32(kColTextPrimary);

    dl->AddRectFilled(ImVec2(center.x - r, center.y - r), ImVec2(center.x + r, center.y + r), bg, r * 0.35f);
    dl->AddRect(ImVec2(center.x - r, center.y - r), ImVec2(center.x + r, center.y + r), brd, r * 0.35f, 0, 1.5f);
    dl->AddCircle(center, r * 0.56f, cyn, 24, r * 0.17f);
    dl->AddLine(ImVec2(center.x + r * 0.20f, center.y + r * 0.20f),
                ImVec2(center.x + r * 0.68f, center.y + r * 0.68f), cyn, r * 0.17f);
    // Double frame speed bars inside emblem
    dl->AddLine(ImVec2(center.x - r * 0.26f, center.y - r * 0.14f),
                ImVec2(center.x + r * 0.20f, center.y - r * 0.14f), wht, r * 0.11f);
    dl->AddLine(ImVec2(center.x - r * 0.26f, center.y + r * 0.12f),
                ImVec2(center.x + r * 0.10f, center.y + r * 0.12f), wht, r * 0.11f);
}

void QfgUserInterface::draw_status_pill(const char* label, const char* value, ImVec4 color) {
    ImGui::BeginGroup();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = std::max(142.0f, ImGui::CalcTextSize(label).x + 40.0f);
    const float h = 48.0f;

    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), ImGui::GetColorU32(kColCardElev), 8.0f);
    dl->AddRect(p, ImVec2(p.x + w, p.y + h), ImGui::GetColorU32(kColBorder), 8.0f, 0, 1.0f);
    dl->AddCircleFilled(ImVec2(p.x + 14.0f, p.y + 32.0f), 4.5f, ImGui::GetColorU32(color));

    ImGui::SetCursorScreenPos(ImVec2(p.x + 12.0f, p.y + 6.0f));
    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColTextMuted, "%s", label);
    if (fonts_.caption) ImGui::PopFont();

    ImGui::SetCursorScreenPos(ImVec2(p.x + 25.0f, p.y + 23.0f));
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(color, "%s", value);
    if (fonts_.bold) ImGui::PopFont();

    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + h));
    ImGui::Dummy(ImVec2(w, 0.0f));
    ImGui::EndGroup();
}

void QfgUserInterface::draw_metric_card(const char* id, const char* title, const std::string& value,
                                        const char* subtitle, ImVec4 accent_col, float width) {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild(id, ImVec2(width, 106.0f), true, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 wp = ImGui::GetWindowPos();
    const ImVec2 ws = ImGui::GetWindowSize();
    dl->AddRectFilled(ImVec2(wp.x + 1.0f, wp.y + 1.0f), ImVec2(wp.x + ws.x - 1.0f, wp.y + 3.5f),
                      ImGui::GetColorU32(accent_col), 2.0f);

    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColTextMuted, "%s", title);
    if (fonts_.caption) ImGui::PopFont();

    ImGui::Spacing();
    if (fonts_.metric) ImGui::PushFont(fonts_.metric);
    ImGui::TextColored(accent_col, "%s", value.c_str());
    if (fonts_.metric) ImGui::PopFont();

    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColTextMuted, "%s", subtitle);
    if (fonts_.caption) ImGui::PopFont();

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::render() {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->Pos);
    ImGui::SetNextWindowSize(vp->Size);

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("QFG_RootWindow", nullptr, flags);

    draw_sidebar();
    ImGui::SameLine(0.0f, 0.0f);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColBgCanvas);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.0f, 18.0f));
    ImGui::BeginChild("QFG_MainArea", ImVec2(0, 0), false);

    draw_top_header();
    ImGui::Spacing();

    if (!status_banner_.empty()) {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, status_is_error_
            ? ImVec4(0.24f, 0.08f, 0.10f, 0.90f)
            : ImVec4(0.05f, 0.16f, 0.22f, 0.90f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 8.0f));
        ImGui::BeginChild("StatusBanner", ImVec2(0, 36.0f), true, ImGuiWindowFlags_NoScrollbar);
        ImGui::TextColored(status_is_error_ ? kColRed : kColCyan, "%s", status_banner_.c_str());
        ImGui::EndChild();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        ImGui::Spacing();
    }

    switch (current_tab_) {
        case NavTab::Home:            draw_home(); break;
        case NavTab::FrameGeneration: draw_frame_generation(); break;
        case NavTab::ImageQuality:    draw_image_quality(); break;
        case NavTab::Performance:     draw_performance(); break;
        case NavTab::OverlaySettings: draw_overlay_settings(); break;
        case NavTab::Benchmark:       draw_benchmark(); break;
        case NavTab::Hardware:        draw_hardware(); break;
        case NavTab::Settings:        draw_settings(); break;
        case NavTab::Diagnostics:     draw_diagnostics(); break;
        case NavTab::About:           draw_about(); break;
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
    ImGui::End();
}

void QfgUserInterface::draw_sidebar() {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColBgSidebar);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14.0f, 18.0f));
    ImGui::BeginChild("QFG_Sidebar", ImVec2(236.0f, 0.0f), true);

    // Brand Emblem + Title
    const ImVec2 lp = ImGui::GetCursorScreenPos();
    draw_qfg_logo(ImGui::GetWindowDrawList(), ImVec2(lp.x + 18.0f, lp.y + 18.0f), 17.0f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 44.0f);
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColTextPrimary, "QFG");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + 44.0f);
    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColCyan, "FRAME GENERATION");
    if (fonts_.caption) ImGui::PopFont();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const char* labels[] = {
        "Home",
        "Frame Generation",
        "Image Quality",
        "Performance",
        "Overlay Settings",
        "Benchmark",
        "Hardware",
        "Settings",
        "Diagnostics",
        "About QFG"
    };

    for (int i = 0; i < 10; ++i) {
        const bool sel = (static_cast<int>(current_tab_) == i);
        if (sel) {
            ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(0.00f, 0.58f, 0.76f, 0.26f));
            ImGui::PushStyleColor(ImGuiCol_Text, kColCyan);
        }
        if (ImGui::Selectable(labels[i], sel, 0, ImVec2(0.0f, 34.0f))) {
            current_tab_ = static_cast<NavTab>(i);
        }
        if (sel) {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 rmin = ImGui::GetItemRectMin();
            const ImVec2 rmax = ImGui::GetItemRectMax();
            dl->AddRectFilled(ImVec2(rmin.x, rmin.y + 5.0f), ImVec2(rmin.x + 3.5f, rmax.y - 5.0f),
                              ImGui::GetColorU32(kColCyan), 2.0f);
            ImGui::PopStyleColor(2);
        }
    }

    // Bottom System Status Summary Card inside Sidebar
    const float avail_y = ImGui::GetContentRegionAvail().y;
    if (avail_y > 118.0f) {
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + avail_y - 110.0f);
    }
    const auto st = app_.pipeline_status();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
    ImGui::BeginChild("SidebarStatus", ImVec2(0.0f, 102.0f), true, ImGuiWindowFlags_NoScrollbar);
    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColTextMuted, "GENERATION STATUS");
    if (fonts_.caption) ImGui::PopFont();
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(gen_state_color(st.generation_state), "%s", to_string(st.generation_state));
    if (fonts_.bold) ImGui::PopFont();
    ImGui::Separator();
    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    const auto& hw = app_.hardware();
    ImGui::TextWrapped("Active GPU: %s", hw.gpus.empty() ? "Unavailable" : hw.gpus[0].name.c_str());
    if (fonts_.caption) ImGui::PopFont();
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_top_header() {
    const auto st = app_.pipeline_status();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 12.0f));
    ImGui::BeginChild("TopHeader", ImVec2(0.0f, 62.0f), true, ImGuiWindowFlags_NoScrollbar);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColTextPrimary, "QFG \xe2\x80\x94 Frame Generation");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::SameLine();
    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColCyan, "  Internal Validation");
    ImGui::SameLine();
    ImGui::TextColored(kColTextMuted, "  |  Windows x64");
    if (fonts_.caption) ImGui::PopFont();

    // Right-aligned live status badge + Settings shortcut
    const float right_x = ImGui::GetWindowWidth() - 285.0f;
    if (right_x > 340.0f) {
        ImGui::SameLine(right_x);
        ImGui::TextColored(gen_state_color(st.generation_state), "● %s", to_string(st.generation_state));
        ImGui::SameLine(ImGui::GetWindowWidth() - 122.0f);
        if (ImGui::Button("Settings", ImVec2(100.0f, 30.0f))) {
            current_tab_ = NavTab::Settings;
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_home() {
    const auto snap = app_.telemetry().snapshot();
    const auto st   = app_.pipeline_status();
    const auto& hw  = app_.hardware();
    auto& fg        = app_.config().default_fg;

    // 1. Performance Overview — 4 KPI Metric Cards
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float card_w  = std::max(165.0f, (avail_w - 30.0f) / 4.0f);

    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f", snap.native_fps);
    draw_metric_card("CardNative", "NATIVE FPS", buf, "Captured game frames/sec", kColTextPrimary, card_w);
    ImGui::SameLine();

    std::snprintf(buf, sizeof(buf), "%.1f", snap.generated_fps);
    draw_metric_card("CardGen", "GENERATED FPS", buf,
                     st.generation_state == GenerationState::Active ? "Synthesized & presented" : to_string(st.generation_state),
                     snap.generated_fps > 0.5 ? kColCyan : kColTextMuted, card_w);
    ImGui::SameLine();

    std::snprintf(buf, sizeof(buf), "%.1f", snap.displayed_fps);
    draw_metric_card("CardDisp", "DISPLAYED FPS", buf, "Native + Generated output", kColGreen, card_w);
    ImGui::SameLine();

    draw_metric_card("CardTotal", "TOTAL GENERATED FRAMES",
                     PerformanceHudOverlay::format_with_commas(snap.total_generated_frames),
                     "Presented intermediate frames", kColCyan, card_w);

    ImGui::Spacing();

    // 2. Capture and Generation Status — 5 Distinct Pipeline Indicators
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 12.0f));
    ImGui::BeginChild("PipelineStrip", ImVec2(0.0f, 110.0f), true, ImGuiWindowFlags_NoScrollbar);
    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColTextMuted, "PIPELINE STATUS");
    if (fonts_.caption) ImGui::PopFont();

    draw_status_pill("Capture",          to_string(st.capture_state),    cap_state_color(st.capture_state));
    ImGui::SameLine();
    draw_status_pill("Frame Analysis",   st.frame_analysis_active ? "Active" : "Standby",
                     st.frame_analysis_active ? kColGreen : kColTextMuted);
    ImGui::SameLine();
    draw_status_pill("Frame Generation", to_string(st.generation_state), gen_state_color(st.generation_state));
    ImGui::SameLine();
    draw_status_pill("Presentation",     st.presentation_active ? "Active" : "Standby",
                     st.presentation_active ? kColGreen : kColTextMuted);
    ImGui::SameLine();
    draw_status_pill("Overlay",          st.hud_overlay_visible ? "Visible" : (app_.config().hud_overlay.enabled ? "Armed" : "Hidden"),
                     st.hud_overlay_visible ? kColCyan : kColTextMuted);

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::Spacing();

    // 3. Target Window & Session Control Card + Active Game Specs
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild("TargetSessionCard", ImVec2(0.0f, 206.0f), true, ImGuiWindowFlags_NoScrollbar);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColTextPrimary, "Target Window & Capture Session");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::Spacing();

    const auto& wins = app_.active_windows();
    ImGui::SetNextItemWidth(std::max(320.0f, avail_w - 230.0f));
    if (!wins.empty()) {
        selected_window_idx_ = std::clamp(selected_window_idx_, 0, static_cast<int>(wins.size()) - 1);
        const std::string preview = wins[selected_window_idx_].title + "  [" + wins[selected_window_idx_].executable_name + "]";
        if (ImGui::BeginCombo("##TargetWindowCombo", preview.c_str())) {
            for (int i = 0; i < static_cast<int>(wins.size()); ++i) {
                const bool sel = (i == selected_window_idx_);
                const std::string item = wins[i].title + " (" + std::to_string(wins[i].width) + "x" +
                                         std::to_string(wins[i].height) + ")  [" + wins[i].executable_name + "]";
                if (ImGui::Selectable(item.c_str(), sel)) selected_window_idx_ = i;
            }
            ImGui::EndCombo();
        }
    } else {
        if (ImGui::BeginCombo("##TargetWindowCombo", "Primary Display (No Game Windows Found)")) {
            ImGui::EndCombo();
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh Windows", ImVec2(165.0f, 34.0f))) {
        app_.refresh_windows();
        status_banner_ = "Target Window list refreshed.";
        status_is_error_ = false;
    }

    ImGui::Spacing();

    // Primary Session Actions
    if (!app_.is_capturing()) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.05f, 0.56f, 0.38f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.07f, 0.70f, 0.48f, 1.0f));
        if (ImGui::Button("Start Capture", ImVec2(180.0f, 38.0f))) {
            CaptureTarget t;
            t.preferred_api  = app_.config().capture_api;
            t.capture_cursor = app_.config().capture_cursor;
            if (!wins.empty() && selected_window_idx_ < static_cast<int>(wins.size())) {
                t.window_handle = wins[selected_window_idx_].native_handle;
                t.window_title  = wins[selected_window_idx_].title;
            }
            std::string err;
            if (app_.start_capture_session(t, &err)) {
                status_banner_ = "Capture session active on: " + (t.window_title.empty() ? "Primary Display" : t.window_title);
                status_is_error_ = false;
            } else {
                status_banner_ = "Capture failed: " + err;
                status_is_error_ = true;
            }
        }
        ImGui::PopStyleColor(2);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.18f, 0.22f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.86f, 0.24f, 0.28f, 1.0f));
        if (ImGui::Button("Stop Capture", ImVec2(180.0f, 38.0f))) {
            app_.stop_capture_session();
            status_banner_ = "Capture session stopped cleanly.";
            status_is_error_ = false;
        }
        ImGui::PopStyleColor(2);
    }

    ImGui::SameLine();
    if (ImGui::Button(fg.enabled ? "Disable Frame Generation" : "Enable Frame Generation", ImVec2(220.0f, 38.0f))) {
        fg.enabled = !fg.enabled;
        app_.save_config();
        status_banner_ = fg.enabled ? "Frame Generation enabled." : "Frame Generation disabled (Capture Only).";
        status_is_error_ = false;
    }

    ImGui::SameLine();
    if (ImGui::Button(app_.config().hud_overlay.enabled ? "Hide Overlay (Ctrl+Alt+O)" : "Show Overlay (Ctrl+Alt+O)", ImVec2(140.0f, 38.0f))) {
        app_.toggle_hud_overlay();
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColTextMuted, "Target: %s   |   Resolution: %ux%u   |   Capture API: %s   |   Generation Ratio: %s   |   Processing Latency: %.2f ms",
                       st.target_window_title.c_str(),
                       st.capture_width, st.capture_height,
                       to_string(st.active_capture_api),
                       fg.enabled ? to_string(fg.ratio) : "Off",
                       snap.latency.processing_ms);
    ImGui::TextColored(gen_state_color(st.generation_state), "Status Detail: %s", st.generation_status_detail.c_str());
    if (fonts_.caption) ImGui::PopFont();

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();

    ImGui::Spacing();

    // 4. Live Performance Graphs (Strictly Real Measurements)
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(16.0f, 14.0f));
    ImGui::BeginChild("LiveGraphsCard", ImVec2(0.0f, 175.0f), true, ImGuiWindowFlags_NoScrollbar);
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColTextPrimary, "Live Performance Graphs");
    if (fonts_.bold) ImGui::PopFont();

    const auto ft_hist   = app_.telemetry().recent_frame_times_ms(120);
    const auto proc_hist = app_.telemetry().recent_processing_ms(120);
    const float gw = std::max(200.0f, (ImGui::GetContentRegionAvail().x - 16.0f) * 0.5f);

    if (!ft_hist.empty()) {
        ImGui::PlotLines("##FTGraph", ft_hist.data(), static_cast<int>(ft_hist.size()),
                         0, "Frame Time (ms)", 0.0f, 40.0f, ImVec2(gw, 110.0f));
        ImGui::SameLine();
        if (!proc_hist.empty()) {
            ImGui::PlotLines("##ProcGraph", proc_hist.data(), static_cast<int>(proc_hist.size()),
                             0, "Processing Latency (ms)", 0.0f, 20.0f, ImVec2(gw, 110.0f));
        }
    } else {
        ImGui::Spacing();
        ImGui::TextColored(kColTextMuted, "No active telemetry samples yet. Start Capture on a Borderless Windowed game to plot live Frame Time and Processing Latency.");
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_frame_generation() {
    auto& fg  = app_.config().default_fg;
    auto& enh = app_.config().default_enhance;
    const auto st   = app_.pipeline_status();
    const auto snap = app_.telemetry().snapshot();
    bool changed = false;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("FGControlCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "Frame Generation Control Center");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::TextColored(kColTextMuted, "External optical-flow intermediate frame synthesis for Borderless Windowed and Windowed games.");
    ImGui::Separator();
    ImGui::Spacing();

    // Main Toggle + Live Status Readout
    if (ImGui::Button(fg.enabled ? "Disable Frame Generation" : "Enable Frame Generation", ImVec2(230.0f, 38.0f))) {
        fg.enabled = !fg.enabled;
        changed = true;
    }
    ImGui::SameLine();
    ImGui::TextColored(gen_state_color(st.generation_state), "  Generation Status: %s", to_string(st.generation_state));
    ImGui::SameLine();
    ImGui::TextColored(kColTextMuted, "  |  Processing Latency: %.2f ms", snap.latency.processing_ms);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    // Generation Ratio Selection
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::Text("Generation Ratio");
    if (fonts_.bold) ImGui::PopFont();

    const GenerationRatio ratios[4] = { GenerationRatio::Off, GenerationRatio::X2, GenerationRatio::X3, GenerationRatio::X4 };
    const char* r_labels[4] = { "Off (1X)", "2X (Recommended)", "3X (Advanced)", "4X (Experimental)" };
    for (int i = 0; i < 4; ++i) {
        if (i > 0) ImGui::SameLine();
        const bool active = (fg.ratio == ratios[i]);
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.00f, 0.65f, 0.85f, 1.0f));
        else        ImGui::PushStyleColor(ImGuiCol_Button, kColCardElev);
        if (ImGui::Button(r_labels[i], ImVec2(165.0f, 36.0f))) {
            fg.ratio = ratios[i];
            if (fg.ratio != GenerationRatio::Off) fg.enabled = true;
            changed = true;
        }
        ImGui::PopStyleColor();
    }
    if (fg.ratio == GenerationRatio::X3 || fg.ratio == GenerationRatio::X4) {
        ImGui::TextColored(kColAmber, "Note: 3X/4X external generation multiplies motion sensitivity and requires high native frame rates for clean pacing.");
    }

    ImGui::Spacing();

    // Latency Mode Selection
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::Text("Latency Mode");
    if (fonts_.bold) ImGui::PopFont();

    const char* l_labels[4] = { "Competitive", "Balanced", "Quality", "Adaptive" };
    for (int i = 0; i < 4; ++i) {
        if (i > 0) ImGui::SameLine();
        const bool active = (static_cast<int>(fg.latency_mode) == i);
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.00f, 0.65f, 0.85f, 1.0f));
        else        ImGui::PushStyleColor(ImGuiCol_Button, kColCardElev);
        if (ImGui::Button(l_labels[i], ImVec2(145.0f, 34.0f))) {
            fg.latency_mode = static_cast<LatencyMode>(i);
            changed = true;
        }
        ImGui::PopStyleColor();
    }

    ImGui::Spacing();
    int qp_idx = static_cast<int>(enh.preset);
    const char* qp_names[] = { "Performance", "Balanced", "High Quality", "Custom" };
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::Combo("Quality Preset", &qp_idx, qp_names, 4)) {
        auto pr = static_cast<QualityPreset>(qp_idx);
        if (pr != QualityPreset::Custom) enh = ImageEnhancer::config_from_preset(pr);
        else enh.preset = QualityPreset::Custom;
        changed = true;
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::SetNextItemWidth(320.0f);
    changed |= ImGui::SliderFloat("Motion Confidence Threshold", &fg.confidence_threshold, 0.15f, 0.85f, "%.2f");
    ImGui::SetNextItemWidth(320.0f);
    changed |= ImGui::SliderFloat("Scene-Cut Threshold", &fg.scene_cut_threshold, 0.10f, 0.55f, "%.2f");
    ImGui::SetNextItemWidth(320.0f);
    float budget = static_cast<float>(fg.max_processing_budget_ms);
    if (ImGui::SliderFloat("Overload Guard Budget (ms)", &budget, 4.0f, 25.0f, "%.1f ms")) {
        fg.max_processing_budget_ms = static_cast<double>(budget);
        changed = true;
    }
    changed |= ImGui::Checkbox("Preserve Static UI & Crosshairs", &fg.preserve_static_ui);
    changed |= ImGui::Checkbox("Dynamic Overload Guard (Bypass if GPU Processing Exceeds Budget)", &fg.dynamic_overload_guard);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextColored(kColTextMuted, "GPU Backend: %s", app_.active_backend_name().c_str());
    ImGui::TextColored(gen_state_color(st.generation_state), "Runtime Detail: %s", st.generation_status_detail.c_str());

    if (changed) {
        app_.save_config();
        status_banner_ = "Frame Generation settings saved and applied live.";
        status_is_error_ = false;
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_image_quality() {
    auto& e = app_.config().default_enhance;
    bool ch = false;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("IQCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "Image Quality & Upscaling");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::Separator();
    ImGui::Spacing();

    int pi = static_cast<int>(e.preset);
    const char* presets[] = { "Performance", "Balanced", "High Quality", "Custom" };
    ImGui::SetNextItemWidth(260.0f);
    if (ImGui::Combo("Quality Preset", &pi, presets, 4)) {
        auto pr = static_cast<QualityPreset>(pi);
        if (pr != QualityPreset::Custom) e = ImageEnhancer::config_from_preset(pr);
        else e.preset = QualityPreset::Custom;
        app_.save_config();
    }

    ImGui::Spacing();
    ch |= ImGui::Checkbox("Contrast Adaptive Sharpening (CAS)", &e.enable_sharpening);
    ImGui::SetNextItemWidth(320.0f);
    ch |= ImGui::SliderFloat("Sharpening Strength", &e.sharpening_amount, 0.0f, 1.0f, "%.2f");
    ch |= ImGui::Checkbox("Edge-Preserving Anti-Ringing Clamp", &e.enable_edge_preserve);
    ch |= ImGui::Checkbox("Edge-Preserving Noise Reduction", &e.enable_denoise);
    ImGui::SetNextItemWidth(320.0f);
    ch |= ImGui::SliderFloat("Denoise Strength", &e.denoise_strength, 0.0f, 1.0f, "%.2f");
    ch |= ImGui::Checkbox("Spatial Bicubic Upscaling", &e.enable_spatial_upscale);
    ImGui::SetNextItemWidth(320.0f);
    ch |= ImGui::SliderFloat("Render Scale", &e.render_scale, 0.50f, 1.00f, "%.2f");

    if (ch) {
        e.preset = QualityPreset::Custom;
        app_.save_config();
        status_banner_ = "Image Quality settings updated.";
        status_is_error_ = false;
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_performance() {
    const auto s = app_.telemetry().snapshot();
    const float avail_w = ImGui::GetContentRegionAvail().x;
    const float card_w  = std::max(165.0f, (avail_w - 30.0f) / 4.0f);

    char b[64];
    std::snprintf(b, sizeof(b), "%.1f", s.native_fps);
    draw_metric_card("PerfNative", "NATIVE FPS", b, "Real game frames", kColTextPrimary, card_w);
    ImGui::SameLine();
    std::snprintf(b, sizeof(b), "%.1f", s.generated_fps);
    draw_metric_card("PerfGen", "GENERATED FPS", b, "Presented generated frames", kColCyan, card_w);
    ImGui::SameLine();
    std::snprintf(b, sizeof(b), "%.1f", s.displayed_fps);
    draw_metric_card("PerfDisp", "DISPLAYED FPS", b, "Combined output rate", kColGreen, card_w);
    ImGui::SameLine();
    std::snprintf(b, sizeof(b), "%.2f ms", s.latency.processing_ms);
    draw_metric_card("PerfProc", "PROCESSING LATENCY", b, "GPU compute duration", kColCyan, card_w);

    ImGui::Spacing();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("PerfDetailCard", ImVec2(0.0f, 0.0f), true);

    ImGui::Columns(2, "perf_cols", true);
    ImGui::Text("Total Generated Frames: %s", PerformanceHudOverlay::format_with_commas(s.total_generated_frames).c_str());
    ImGui::Text("Total Native Frames:    %s", PerformanceHudOverlay::format_with_commas(s.total_native_frames).c_str());
    if (s.one_percent_low_fps) ImGui::Text("1%% Low FPS:             %.1f FPS", *s.one_percent_low_fps);
    else ImGui::TextColored(kColTextMuted, "1%% Low FPS:             Collecting samples (min 50 frames)...");
    ImGui::Text("Capture Latency:        %.2f ms", s.latency.capture_ms);
    ImGui::Text("Processing Latency:     %.2f ms", s.latency.processing_ms);
    ImGui::Text("Presentation Latency:   %.2f ms", s.latency.presentation_ms);
    ImGui::TextColored(kColTextMuted, "End-to-End Input:       Unavailable (requires external hardware probe)");

    ImGui::NextColumn();
    ImGui::Text("CPU Usage:   %s", s.cpu_utilization_pct ? (std::to_string(static_cast<int>(*s.cpu_utilization_pct)) + "%").c_str() : "Unavailable");
    ImGui::Text("GPU Usage:   %s", s.gpu_utilization_pct ? (std::to_string(static_cast<int>(*s.gpu_utilization_pct)) + "%").c_str() : "Unavailable");
    if (s.vram_used_mb && s.vram_budget_mb) {
        ImGui::Text("VRAM Usage:  %.0f MB / %.0f MB", *s.vram_used_mb, *s.vram_budget_mb);
    } else {
        ImGui::Text("VRAM Usage:  Unavailable");
    }
    if (s.ram_used_mb && s.ram_total_mb) {
        ImGui::Text("RAM Usage:   %.0f MB / %.0f MB", *s.ram_used_mb, *s.ram_total_mb);
    } else {
        ImGui::Text("RAM Usage:   Unavailable");
    }
    ImGui::Text("Scene Cuts:  %llu  |  Bypassed: %llu",
                static_cast<unsigned long long>(s.total_scene_cuts),
                static_cast<unsigned long long>(s.total_bypassed_frames));
    ImGui::Columns(1);

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    const auto fts = app_.telemetry().recent_frame_times_ms(180);
    if (!fts.empty()) {
        ImGui::PlotLines("Frame Time (ms)", fts.data(), static_cast<int>(fts.size()), 0, nullptr, 0.0f, 40.0f, ImVec2(-1, 140.0f));
    } else {
        ImGui::TextColored(kColTextMuted, "Start Capture to view live Frame Time telemetry graph.");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_overlay_settings() {
    auto& hud = app_.config().hud_overlay;
    const auto snap = app_.telemetry().snapshot();
    const auto st   = app_.pipeline_status();
    bool changed = false;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("OverlaySettingsCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "Overlay Settings");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::TextColored(kColTextMuted, "Minimal in-game overlay — hidden by default, toggled via Ctrl+Alt+O, excluded from capture.");
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Columns(2, "overlay_split", false);

    changed |= ImGui::Checkbox("Show Minimal In-Game Overlay", &hud.enabled);
    changed |= ImGui::Checkbox("Show Subtle Background Panel", &hud.show_background);

    int pos_idx = static_cast<int>(hud.position);
    const char* positions[] = { "Top Left", "Top Right", "Bottom Left", "Bottom Right" };
    ImGui::SetNextItemWidth(220.0f);
    if (ImGui::Combo("Overlay Position", &pos_idx, positions, 4)) { hud.position = static_cast<OverlayPosition>(pos_idx); changed = true; }
    ImGui::SetNextItemWidth(220.0f);
    changed |= ImGui::SliderFloat("Opacity", &hud.opacity, 0.25f, 1.00f, "%.0f%%");
    ImGui::SetNextItemWidth(220.0f);
    changed |= ImGui::SliderFloat("Text Size", &hud.text_scale, 0.75f, 1.50f, "%.2fx");

    ImGui::Spacing();
    if (fonts_.caption) ImGui::PushFont(fonts_.caption);
    ImGui::TextColored(kColTextMuted, "Toggle Hotkey: %s", hud.toggle_hotkey.c_str());
    ImGui::TextColored(kColTextMuted, "Capture Exclusion (WDA_EXCLUDEFROMCAPTURE): %s",
                       st.hud_excluded_from_capture ? "Active" : "Windows 10 2004+ Required");
    ImGui::TextColored(kColTextMuted, "Displays ONLY: Native FPS, Generated FPS, Latency, and Mode.");
    if (fonts_.caption) ImGui::PopFont();

    ImGui::NextColumn();
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::Text("Minimal Overlay Preview");
    if (fonts_.bold) ImGui::PopFont();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 area_p = ImGui::GetCursorScreenPos();
    const ImVec2 area_sz(std::max(300.0f, ImGui::GetContentRegionAvail().x - 10.0f), 220.0f);
    dl->AddRectFilled(area_p, ImVec2(area_p.x + area_sz.x, area_p.y + area_sz.y), IM_COL32(18, 24, 34, 255), 8.0f);
    dl->AddRect(area_p, ImVec2(area_p.x + area_sz.x, area_p.y + area_sz.y), ImGui::GetColorU32(kColBorder), 8.0f, 0, 1.0f);

    if (hud.enabled) {
        const float pw = 195.0f, ph = 98.0f;
        float ox = area_p.x + 14.0f, oy = area_p.y + 14.0f;
        if (hud.position == OverlayPosition::TopRight || hud.position == OverlayPosition::BottomRight) ox = area_p.x + area_sz.x - pw - 14.0f;
        if (hud.position == OverlayPosition::BottomLeft || hud.position == OverlayPosition::BottomRight) oy = area_p.y + area_sz.y - ph - 14.0f;
        if (hud.show_background) {
            const int alpha = static_cast<int>(hud.opacity * 220.0f);
            dl->AddRectFilled(ImVec2(ox, oy), ImVec2(ox + pw, oy + ph), IM_COL32(11, 15, 22, alpha), 8.0f);
            dl->AddRect(ImVec2(ox, oy), ImVec2(ox + pw, oy + ph), IM_COL32(36, 50, 72, alpha), 8.0f);
        }
        HudOverlayData prev_d;
        prev_d.native_fps = snap.native_fps; prev_d.generated_fps = snap.generated_fps; prev_d.processing_ms = snap.latency.processing_ms;
        prev_d.ratio = app_.config().default_fg.enabled ? app_.config().default_fg.ratio : GenerationRatio::Off;
        prev_d.latency_mode = app_.config().default_fg.latency_mode; prev_d.gen_state = st.generation_state;

        ImGui::SetCursorScreenPos(ImVec2(ox + 12.0f, oy + 10.0f));
        ImGui::BeginGroup();
        ImGui::Text("Native FPS:    %.0f FPS", prev_d.native_fps);
        ImGui::TextColored(kColCyan, "Generated FPS: %.0f FPS", prev_d.generated_fps);
        ImGui::Text("Latency:       %.1f ms", prev_d.processing_ms);
        ImGui::TextColored(kColGreen, "Mode:          %s", PerformanceHudOverlay::format_mode_label(prev_d).c_str());
        ImGui::EndGroup();
    } else {
        ImGui::SetCursorScreenPos(ImVec2(area_p.x + 24.0f, area_p.y + 98.0f));
        ImGui::TextColored(kColTextMuted, "Overlay Hidden (Press Ctrl+Alt+O in-game to show)");
    }

    ImGui::Columns(1);
    if (changed) { app_.save_config(); status_banner_ = "Overlay Settings saved."; status_is_error_ = false; }
    ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::PopStyleColor();
}

void QfgUserInterface::draw_benchmark() {
    auto& bm = app_.benchmark();
    const auto prog = bm.progress();
    const auto hist = bm.history();

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("BenchCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "Professional Runtime Benchmark");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::TextColored(kColTextMuted, "Measures real runtime telemetry during live game capture — zero simulated or theoretical FPS values.");
    ImGui::Separator();
    ImGui::Spacing();

    const char* mode_names[] = {
        "Native Performance (OFF)", "Frame Generation 2X", "Frame Generation 3X",
        "Frame Generation 4X", "Low Latency Mode", "Balanced Mode", "Quality Mode"
    };
    const char* dur_names[] = { "Quick (30s)", "Standard (60s)", "Extended (180s)", "Custom" };

    ImGui::SetNextItemWidth(240.0f); ImGui::Combo("Benchmark Mode", &bench_mode_idx_, mode_names, 7);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(170.0f); ImGui::Combo("Duration", &bench_dur_idx_, dur_names, 4);
    if (bench_dur_idx_ == 3) { ImGui::SameLine(); ImGui::SetNextItemWidth(120.0f); ImGui::InputFloat("Seconds", &bench_custom_sec_, 5.0f, 15.0f, "%.0f"); }
    ImGui::SetNextItemWidth(170.0f); ImGui::SliderFloat("Warm-up Period (s)", &bench_warmup_sec_, 0.0f, 15.0f, "%.0f s");

    ImGui::Spacing();
    if (!bm.is_running()) {
        if (ImGui::Button("Start Benchmark", ImVec2(180.0f, 36.0f))) {
            std::string err;
            if (app_.start_live_benchmark(static_cast<BenchmarkMode>(bench_mode_idx_),
                                          static_cast<BenchmarkDurationPreset>(bench_dur_idx_),
                                          static_cast<double>(bench_custom_sec_),
                                          static_cast<double>(bench_warmup_sec_), &err)) {
                status_banner_ = "Live Runtime Benchmark started (Warm-up phase active)."; status_is_error_ = false;
            } else { status_banner_ = err; status_is_error_ = true; }
        }
    } else {
        if (ImGui::Button("Stop Benchmark", ImVec2(180.0f, 36.0f))) {
            auto rep = app_.stop_live_benchmark();
            status_banner_ = "Benchmark " + rep.id + " finalized."; status_is_error_ = false;
        }
        ImGui::SameLine();
        const char* p_lbl = (prog.phase == BenchmarkPhase::Warmup) ? "WARM-UP" : "RECORDING";
        char ptxt[96];
        std::snprintf(ptxt, sizeof(ptxt), "%s: %.1fs / %.0fs (Native=%llu, Gen=%llu)",
                      p_lbl, prog.elapsed_seconds,
                      (prog.phase == BenchmarkPhase::Warmup) ? prog.warmup_seconds : prog.total_seconds,
                      static_cast<unsigned long long>(prog.recorded_native),
                      static_cast<unsigned long long>(prog.recorded_gen));
        ImGui::ProgressBar(prog.progress_01, ImVec2(360.0f, 26.0f), ptxt);
    }

    ImGui::SameLine();
    if (ImGui::Button("Export CSV", ImVec2(120.0f, 36.0f)) && !hist.empty()) {
        auto p = (std::filesystem::path(app_.data_dir()) / "qfg_benchmarks.csv").string();
        if (BenchmarkEngine::export_csv(p, hist)) { status_banner_ = "Exported CSV: " + p; status_is_error_ = false; }
    }
    ImGui::SameLine();
    if (ImGui::Button("Export JSON", ImVec2(120.0f, 36.0f)) && !hist.empty()) {
        auto p = (std::filesystem::path(app_.data_dir()) / "qfg_benchmarks.json").string();
        if (BenchmarkEngine::export_json(p, hist)) { status_banner_ = "Exported JSON: " + p; status_is_error_ = false; }
    }

    ImGui::Spacing();
    const auto ft_hist   = app_.telemetry().recent_frame_times_ms(120);
    const auto proc_hist = app_.telemetry().recent_processing_ms(120);
    if (!ft_hist.empty()) {
        const float gw = std::max(200.0f, (ImGui::GetContentRegionAvail().x - 16.0f) * 0.5f);
        ImGui::PlotLines("##BmFT", ft_hist.data(), static_cast<int>(ft_hist.size()), 0, "Live Frame Time (ms)", 0.0f, 40.0f, ImVec2(gw, 88.0f));
        ImGui::SameLine();
        if (!proc_hist.empty())
            ImGui::PlotLines("##BmProc", proc_hist.data(), static_cast<int>(proc_hist.size()), 0, "Live Processing Latency (ms)", 0.0f, 20.0f, ImVec2(gw, 88.0f));
    }

    ImGui::Spacing();
    ImGui::Separator();
    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::Text("Benchmark History (%zu runs)", hist.size());
    if (fonts_.bold) ImGui::PopFont();

    if (hist.empty()) {
        ImGui::TextColored(kColTextMuted, "No runtime benchmarks recorded yet. Start Capture on a Borderless Windowed game and click Start Benchmark.");
    } else {
        for (const auto& r : hist) {
            ImGui::Text("%s | %s | Nat %.1f | Gen %.1f | Disp %.1f FPS | 1%%L %s | 0.1%%L %s | Proc %.2fms | Miss %llu | Drop %llu | %s",
                        r.id.c_str(), to_string(r.mode), r.native_fps, r.generated_fps, r.displayed_fps,
                        r.one_percent_low_fps ? std::to_string(int(*r.one_percent_low_fps)).c_str() : "N/A",
                        r.zero_point_one_percent_low_fps ? std::to_string(int(*r.zero_point_one_percent_low_fps)).c_str() : "N/A",
                        r.avg_processing_ms,
                        static_cast<unsigned long long>(r.missed_deadlines),
                        static_cast<unsigned long long>(r.dropped_frames),
                        r.stability_verdict.c_str());
        }
        if (hist.size() >= 2) {
            ImGui::Spacing(); ImGui::Separator();
            if (fonts_.bold) ImGui::PushFont(fonts_.bold);
            ImGui::TextColored(kColCyan, "Side-by-Side Run Comparison");
            if (fonts_.bold) ImGui::PopFont();
            cmp_base_idx_ = std::clamp(cmp_base_idx_, 0, static_cast<int>(hist.size()) - 1);
            cmp_cand_idx_ = std::clamp(cmp_cand_idx_, 0, static_cast<int>(hist.size()) - 1);
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::BeginCombo("Baseline Run", hist[cmp_base_idx_].id.c_str())) {
                for (int i = 0; i < static_cast<int>(hist.size()); ++i)
                    if (ImGui::Selectable((hist[i].id + " — " + to_string(hist[i].mode)).c_str(), i == cmp_base_idx_)) cmp_base_idx_ = i;
                ImGui::EndCombo();
            }
            ImGui::SameLine();
            ImGui::SetNextItemWidth(160.0f);
            if (ImGui::BeginCombo("Comparison Run", hist[cmp_cand_idx_].id.c_str())) {
                for (int i = 0; i < static_cast<int>(hist.size()); ++i)
                    if (ImGui::Selectable((hist[i].id + " — " + to_string(hist[i].mode)).c_str(), i == cmp_cand_idx_)) cmp_cand_idx_ = i;
                ImGui::EndCombo();
            }
            const auto cmp = BenchmarkEngine::compare(hist[cmp_base_idx_], hist[cmp_cand_idx_]);
            ImGui::Text("Displayed FPS Delta: %+.1f FPS (%+.1f%%)  |  Frame Time Delta: %+.2f ms  |  Processing Delta: %+.2f ms  |  Missed Deadlines Delta: %+lld",
                        cmp.displayed_fps_delta, cmp.displayed_fps_gain_pct,
                        cmp.avg_frame_time_delta_ms, cmp.processing_latency_delta_ms,
                        static_cast<long long>(cmp.missed_deadlines_delta));
        }
    }

    ImGui::EndChild(); ImGui::PopStyleVar(); ImGui::PopStyleColor();
}

void QfgUserInterface::draw_hardware() {
    const auto& hw = app_.hardware();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("HardwareCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "Hardware & System Information");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("Operating System: %s", hw.os_version.c_str());
    ImGui::Text("Processor:        %s (%u logical cores)", hw.cpu_model.c_str(), hw.logical_cores);
    ImGui::Text("System Memory:    %llu MB", static_cast<unsigned long long>(hw.total_ram_mb));
    ImGui::Text("WGC Support:      %s (Compiled: %s)",
                CaptureEngine::is_wgc_supported_on_os() ? "Supported" : "Unavailable",
                WgcCaptureBackend::is_compiled_in() ? "Yes" : "No");
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();

    for (const auto& g : hw.gpus) {
        if (fonts_.bold) ImGui::PushFont(fonts_.bold);
        ImGui::TextColored(kColCyan, "Active GPU [%u]: %s (%s)", g.index, g.name.c_str(), to_string(g.vendor));
        if (fonts_.bold) ImGui::PopFont();
        ImGui::Text("Driver Version: %s  |  Dedicated VRAM: %llu MB  |  D3D11 CS 5.0: %s",
                    g.driver_version.c_str(),
                    static_cast<unsigned long long>(g.dedicated_vram_mb),
                    g.supports_compute_cs50 ? "Supported" : "Unsupported");
        ImGui::TextColored(kColTextMuted, "%s", g.capability_notes.c_str());
        ImGui::Spacing();
    }

    for (const auto& d : hw.displays) {
        ImGui::Text("Display: %s  |  %ux%u @ %.1f Hz %s",
                    d.name.c_str(), d.width, d.height, d.refresh_hz, d.primary ? "[Primary]" : "");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_settings() {
    auto& c = app_.config();
    bool ch = false;

    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("SettingsCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "Settings");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::Separator();
    ImGui::Spacing();

    ch |= ImGui::Checkbox("Start Minimized", &c.start_minimized);
    ch |= ImGui::Checkbox("Enable Zero-Copy Live Presentation Overlay", &c.enable_live_overlay);
    ch |= ImGui::Checkbox("Allow Tearing Presentation Mode (Lowest Flip-Model Latency)", &c.allow_tearing_present);
    ch |= ImGui::Checkbox("Capture Mouse Cursor (WGC)", &c.capture_cursor);

    ImGui::SetNextItemWidth(260.0f);
    ch |= ImGui::SliderInt("Max Frame Queue Depth", &c.max_frame_queue_depth, 1, 3);

    int cap_i = static_cast<int>(c.capture_api);
    const char* cap_names[] = { "Auto (WGC -> DXGI Fallback)", "DXGI Desktop Duplication", "Windows Graphics Capture" };
    ImGui::SetNextItemWidth(280.0f);
    if (ImGui::Combo("Capture API", &cap_i, cap_names, 3)) {
        c.capture_api = static_cast<CaptureApi>(cap_i);
        ch = true;
    }

    ImGui::Spacing();
    ImGui::TextColored(kColTextMuted, "Global Capture Toggle Hotkey: %s", c.toggle_hotkey.c_str());
    ImGui::TextColored(kColTextMuted, "Global Overlay Toggle Hotkey: %s", c.hud_overlay.toggle_hotkey.c_str());

    if (ch) {
        app_.save_config();
        status_banner_ = "Settings saved.";
        status_is_error_ = false;
    }

    ImGui::Spacing();
    if (ImGui::Button("Create Configuration Backup", ImVec2(230.0f, 34.0f))) {
        if (app_.backup_config()) {
            status_banner_ = "Configuration backup created.";
            status_is_error_ = false;
        }
    }

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_diagnostics() {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("DiagCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "Diagnostics & Structured Logs");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::Separator();
    ImGui::Spacing();

    for (const auto& x : app_.diagnostics()) {
        ImGui::TextColored(x.passed ? kColGreen : kColAmber, "[%s] [%s] %s",
                           x.passed ? "PASS" : "WARN", x.category.c_str(), x.name.c_str());
        ImGui::TextColored(kColTextMuted, "    %s", x.details.c_str());
    }

    ImGui::Spacing();
    if (ImGui::Button("Export Diagnostic Bundle", ImVec2(210.0f, 34.0f))) {
        auto p = (std::filesystem::path(app_.data_dir()) / "qfg_diagnostics.txt").string();
        std::ofstream f(p);
        if (f.is_open()) {
            f << DiagnosticsEngine::export_diagnostic_bundle(app_.hardware(), app_.diagnostics());
            status_banner_ = "Diagnostics exported to: " + p;
            status_is_error_ = false;
        }
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::BeginChild("LogList", ImVec2(0.0f, 0.0f), true);
    for (const auto& e : Logger::instance().recent_entries(100)) {
        const std::string line = "[" + e.timestamp + "] [" + Logger::level_to_string(e.level) +
                                 "] [" + e.subsystem + "] " + e.message;
        ImGui::TextUnformatted(line.c_str());
    }
    ImGui::EndChild();

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void QfgUserInterface::draw_about() {
    ImGui::PushStyleColor(ImGuiCol_ChildBg, kColCard);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 16.0f));
    ImGui::BeginChild("AboutCard", ImVec2(0.0f, 0.0f), true);

    if (fonts_.bold) ImGui::PushFont(fonts_.bold);
    ImGui::TextColored(kColCyan, "About QFG");
    if (fonts_.bold) ImGui::PopFont();
    ImGui::Separator();
    ImGui::Spacing();

    ImGui::Text("Product:    QFG \xe2\x80\x94 Frame Generation");
    ImGui::Text("Version:    0.3.0 (Windows 10/11 64-bit)");
    ImGui::Text("Executable: QFG.exe");
    ImGui::Spacing();
    ImGui::TextWrapped("QFG is an independent external frame generation application written in Modern C++20 and Direct3D 11 Multi-Scale HLSL Compute Shaders.");
    ImGui::Spacing();
    ImGui::BulletText("External capture via standard Windows APIs (WGC & DXGI Desktop Duplication) with zero anti-cheat tampering.");
    ImGui::BulletText("Vendor-neutral HLSL CS 5.0 compute pipeline supporting NVIDIA, AMD, and Intel GPUs.");
    ImGui::BulletText("Transparent, click-through In-Game Performance Overlay excluded from capture.");
    ImGui::BulletText("Honest separation of Native FPS, Generated FPS, Displayed FPS, and Processing Latency.");

    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

} // namespace qfg
#endif
