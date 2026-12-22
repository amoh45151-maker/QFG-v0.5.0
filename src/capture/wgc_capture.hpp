#pragma once

#include "core/types.hpp"
#include <cstdint>
#include <string>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <d3d11.h>
  #include <wrl/client.h>
#endif

namespace qfg {

class WgcCaptureBackend {
public:
    WgcCaptureBackend();
    ~WgcCaptureBackend();

    static bool is_compiled_in() noexcept;
    static bool is_supported_on_os();

#ifdef _WIN32
    bool initialize(ID3D11Device* shared_device,
                    ID3D11DeviceContext* shared_context,
                    HWND target_hwnd,
                    bool capture_cursor,
                    std::string* error_out = nullptr);
    void shutdown();
    bool is_active() const noexcept;
    bool acquire_gpu_texture(Microsoft::WRL::ComPtr<ID3D11Texture2D>& out_tex,
                             uint32_t& out_width,
                             uint32_t& out_height,
                             double& capture_ms_out);
#else
    void shutdown() {}
    bool is_active() const noexcept { return false; }
#endif

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

} // namespace qfg
