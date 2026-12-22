#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace qfg {

struct RectI {
    int32_t left   = 0;
    int32_t top    = 0;
    int32_t right  = 0;
    int32_t bottom = 0;

    int32_t width()  const noexcept { return std::max<int32_t>(0, right - left); }
    int32_t height() const noexcept { return std::max<int32_t>(0, bottom - top); }
    bool valid()     const noexcept { return width() > 0 && height() > 0; }
};

struct CropRegion {
    uint32_t x      = 0;
    uint32_t y      = 0;
    uint32_t width  = 0;
    uint32_t height = 0;
    bool valid() const noexcept { return width > 0 && height > 0; }
};

struct PyramidLevelDesc {
    uint32_t width    = 0;
    uint32_t height   = 0;
    uint32_t groups_x = 0;
    uint32_t groups_y = 0;
};

class WindowGeometryHelper {
public:
    // Safely converts a window client rect in virtual-desktop coordinates (which may be
    // negative on secondary left/top monitors) into a clamped monitor-local GPU crop box.
    static CropRegion compute_monitor_crop(const RectI& monitor_rect,
                                           const RectI& window_client_rect,
                                           uint32_t min_dim = 64) noexcept {
        if (!monitor_rect.valid() || !window_client_rect.valid()) {
            return {};
        }
        const int32_t mon_w = monitor_rect.width();
        const int32_t mon_h = monitor_rect.height();

        const int32_t rel_left   = std::clamp(window_client_rect.left   - monitor_rect.left, 0, mon_w);
        const int32_t rel_top    = std::clamp(window_client_rect.top    - monitor_rect.top,  0, mon_h);
        const int32_t rel_right  = std::clamp(window_client_rect.right  - monitor_rect.left, 0, mon_w);
        const int32_t rel_bottom = std::clamp(window_client_rect.bottom - monitor_rect.top,  0, mon_h);

        const int32_t cw = std::max<int32_t>(0, rel_right - rel_left);
        const int32_t ch = std::max<int32_t>(0, rel_bottom - rel_top);
        if (static_cast<uint32_t>(cw) < min_dim || static_cast<uint32_t>(ch) < min_dim) {
            return {};
        }
        return CropRegion{
            static_cast<uint32_t>(rel_left),
            static_cast<uint32_t>(rel_top),
            static_cast<uint32_t>(cw),
            static_cast<uint32_t>(ch)
        };
    }
};

class GpuDispatchPlanner {
public:
    static uint32_t ceil_div(uint32_t value, uint32_t group_size) noexcept {
        return (group_size == 0) ? 0 : ((value + group_size - 1) / group_size);
    }

    // Builds 1..4 mip-level pyramid dimensions and 8x8 compute shader dispatch counts.
    static std::vector<PyramidLevelDesc> build_pyramid_plan(uint32_t base_w,
                                                            uint32_t base_h,
                                                            int requested_levels = 3,
                                                            uint32_t group_size = 8) {
        std::vector<PyramidLevelDesc> plan;
        if (base_w == 0 || base_h == 0) return plan;
        const int levels = std::clamp(requested_levels, 1, 4);
        uint32_t w = base_w;
        uint32_t h = base_h;
        for (int i = 0; i < levels; ++i) {
            plan.push_back({w, h, ceil_div(w, group_size), ceil_div(h, group_size)});
            if (w < 32 || h < 32) break;
            w = std::max(1u, w / 2);
            h = std::max(1u, h / 2);
        }
        return plan;
    }
};

} // namespace qfg
