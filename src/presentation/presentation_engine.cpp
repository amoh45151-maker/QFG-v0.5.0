#include "presentation/presentation_engine.hpp"
#include "core/logger.hpp"
#include <algorithm>
#include <chrono>

namespace qfg {
bool PresentationEngine::initialize(uintptr_t native_hwnd, uint32_t width, uint32_t height,
                                    bool allow_tearing, uint32_t max_frame_latency, std::string* error_out) {
    shutdown();
#ifdef _WIN32
    HWND hwnd = reinterpret_cast<HWND>(native_hwnd);
    if (!hwnd || !IsWindow(hwnd)) { if (error_out) *error_out = "Invalid HWND."; return false; }
    D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 }; D3D_FEATURE_LEVEL fl_out{};
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 fls, 2, D3D11_SDK_VERSION, &device_, &fl_out, &context_)) || !device_) {
        if (error_out) *error_out = "D3D11CreateDevice failed."; return false;
    }
    Microsoft::WRL::ComPtr<IDXGIFactory5> f5;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&f5)))) {
        BOOL tear = FALSE;
        if (SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tear, sizeof(tear))))
            tearing_supported_ = (tear == TRUE) && allow_tearing;
    }
    Microsoft::WRL::ComPtr<IDXGIFactory2> f2;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&f2)))) return false;
    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width = std::max(1u, width); sd.Height = std::max(1u, height); sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; sd.BufferCount = 2;
    sd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (tearing_supported_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
    Microsoft::WRL::ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(f2->CreateSwapChainForHwnd(device_.Get(), hwnd, &sd, nullptr, nullptr, &sc1)) || !sc1) return false;
    f2->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
    if (FAILED(sc1.As(&swap_chain_))) return false;
    swap_chain_->SetMaximumFrameLatency(std::clamp(max_frame_latency, 1u, 3u));
    waitable_obj_ = swap_chain_->GetFrameLatencyWaitableObject();
    if (!create_rtv()) return false;
    initialized_ = true;
    return true;
#else
    (void)native_hwnd; (void)width; (void)height; (void)allow_tearing; (void)max_frame_latency;
    if (error_out) *error_out = "DXGI PresentationEngine is Windows-only.";
    return false;
#endif
}
#ifdef _WIN32
bool PresentationEngine::create_rtv() {
    rtv_.Reset(); Microsoft::WRL::ComPtr<ID3D11Texture2D> bb;
    return SUCCEEDED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&bb))) && SUCCEEDED(device_->CreateRenderTargetView(bb.Get(), nullptr, &rtv_));
}
#endif
void PresentationEngine::resize(uint32_t w, uint32_t h) {
#ifdef _WIN32
    if (!initialized_ || !swap_chain_ || w == 0 || h == 0) return;
    rtv_.Reset();
    UINT fl = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT | (tearing_supported_ ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
    if (SUCCEEDED(swap_chain_->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, fl))) create_rtv();
#else
    (void)w; (void)h;
#endif
}
bool PresentationEngine::present(bool vsync, double& presentation_ms_out) {
    presentation_ms_out = 0.0;
#ifdef _WIN32
    if (!initialized_ || !swap_chain_) return false;
    const auto t0 = std::chrono::steady_clock::now();
    if (waitable_obj_) WaitForSingleObjectEx(waitable_obj_, 100, TRUE);
    HRESULT hr = swap_chain_->Present(vsync ? 1 : 0, (!vsync && tearing_supported_) ? DXGI_PRESENT_ALLOW_TEARING : 0);
    presentation_ms_out = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return SUCCEEDED(hr);
#else
    (void)vsync; return false;
#endif
}
void PresentationEngine::shutdown() {
#ifdef _WIN32
    if (waitable_obj_) { CloseHandle(waitable_obj_); waitable_obj_ = nullptr; }
    rtv_.Reset(); swap_chain_.Reset(); context_.Reset(); device_.Reset();
#endif
    initialized_ = false;
}
} // namespace qfg
