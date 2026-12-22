#pragma once
#include "core/types.hpp"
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
class PresentationEngine {
public:
    ~PresentationEngine() { shutdown(); }
    bool initialize(uintptr_t native_hwnd, uint32_t width, uint32_t height,
                    bool allow_tearing, uint32_t max_frame_latency = 1, std::string* error_out = nullptr);
    void resize(uint32_t width, uint32_t height);
    void shutdown();
    bool present(bool vsync, double& presentation_ms_out);
    bool is_tearing_supported() const noexcept { return tearing_supported_; }
#ifdef _WIN32
    ID3D11Device* device() const noexcept { return device_.Get(); }
    ID3D11DeviceContext* context() const noexcept { return context_.Get(); }
    ID3D11RenderTargetView* rtv() const noexcept { return rtv_.Get(); }
#endif
private:
    bool tearing_supported_ = false, initialized_ = false;
#ifdef _WIN32
    bool create_rtv();
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGISwapChain3> swap_chain_;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv_;
    HANDLE waitable_obj_ = nullptr;
#endif
};
} // namespace qfg
