#pragma once

#include "core/geometry.hpp"
#include <string>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <d3d11.h>
  #include <dxgi1_5.h>
  #include <wrl/client.h>
#endif

namespace qfg {

struct OverlayState {
    bool initialized            = false;
    bool visible                = false;
    bool excluded_from_capture  = false;
    bool click_through          = true;
    bool tearing_supported      = false;
    RectI bounds{};
    uint64_t frames_presented   = 0;
};

class OverlayPresenter {
public:
    OverlayPresenter() = default;
    ~OverlayPresenter() { shutdown(); }

    OverlayState state() const noexcept { return state_; }
    void shutdown();

    // Pure geometry sync helper (unit-testable across all OS platforms)
    static bool needs_bounds_update(const RectI& current, const RectI& target) noexcept {
        return current.left != target.left || current.top != target.top ||
               current.right != target.right || current.bottom != target.bottom;
    }

#ifdef _WIN32
    // Creates a borderless topmost click-through overlay excluded from screen capture
    // using the shared D3D11 device so generated GPU textures present with ZERO CPU copies.
    bool initialize_with_device(ID3D11Device* shared_device,
                                ID3D11DeviceContext* shared_context,
                                HWND target_game_hwnd,
                                bool allow_tearing,
                                uint32_t max_frame_latency = 1,
                                std::string* error_out = nullptr);

    // Syncs overlay window position/size with the target game window
    bool sync_to_target_window();

    // Zero-copy GPU presentation: draws texture SRV directly to overlay backbuffer & presents
    bool present_srv(ID3D11ShaderResourceView* srv, bool vsync, double& present_ms_out);
#endif

private:
    OverlayState state_{};

#ifdef _WIN32
    bool create_rtv();
    bool compile_present_shaders(std::string* error_out);

    HWND overlay_hwnd_ = nullptr;
    HWND target_hwnd_  = nullptr;
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain3> swap_chain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_quad_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_quad_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> linear_sampler_;
    HANDLE waitable_obj_ = nullptr;
#endif
};

} // namespace qfg
