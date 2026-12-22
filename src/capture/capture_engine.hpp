#pragma once

#include "core/types.hpp"
#include "capture/wgc_capture.hpp"
#include <string>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <d3d11.h>
  #include <dxgi1_2.h>
  #include <wrl/client.h>
#endif

namespace qfg {

struct CaptureTarget {
    uint32_t output_index    = 0;
    uintptr_t window_handle  = 0;
    std::string window_title;
    CaptureApi preferred_api = CaptureApi::Auto;
    bool capture_cursor      = false;
};

struct CaptureStatus {
    bool active              = false;
    bool recovered_from_loss = false;
    uint32_t width           = 0;
    uint32_t height          = 0;
    double refresh_hz        = 0.0;
    CaptureApi active_api    = CaptureApi::DesktopDuplication;
    std::string diagnostic_message;
};

class CaptureEngine {
public:
    CaptureEngine() = default;
    ~CaptureEngine();

    bool initialize(const CaptureTarget& target, std::string* error_out = nullptr);
#ifdef _WIN32
    // Zero-copy shared-device initialization (shares GPU device with Compute & Overlay)
    bool initialize_with_device(ID3D11Device* shared_device,
                                ID3D11DeviceContext* shared_context,
                                const CaptureTarget& target,
                                std::string* error_out = nullptr);
    bool acquire_gpu_texture(Microsoft::WRL::ComPtr<ID3D11Texture2D>& out_tex,
                             double& capture_ms_out,
                             uint32_t timeout_ms = 16);
#endif
    void shutdown();

    bool is_active() const noexcept { return status_.active; }
    CaptureStatus status() const { return status_; }
    bool acquire_frame(FrameRGBA& out_frame, double& capture_ms_out, uint32_t timeout_ms = 16);
    static bool is_wgc_supported_on_os();

private:
    bool reinitialize_duplication(std::string* error_out);

    CaptureTarget target_{};
    CaptureStatus status_{};
    uint64_t frame_counter_ = 0;
    WgcCaptureBackend wgc_;

#ifdef _WIN32
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> duplication_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> gpu_copy_tex_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> staging_tex_;
    DXGI_OUTPUT_DESC output_desc_{};
#endif
};

} // namespace qfg
