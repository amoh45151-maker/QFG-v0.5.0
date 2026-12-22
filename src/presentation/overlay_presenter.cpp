#include "presentation/overlay_presenter.hpp"
#include "core/logger.hpp"

#include <algorithm>
#include <chrono>

#ifdef _WIN32
  #include <d3dcompiler.h>
  #include <filesystem>
  #include <fstream>
  #include <sstream>
#endif

namespace qfg {

#ifdef _WIN32
namespace {
const char* kEmbeddedPresentQuadHLSL = R"(
Texture2D<float4> FrameTex : register(t0);
SamplerState LinearClamp   : register(s0);
struct VSOut { float4 pos : SV_Position; float2 uv : TEXCOORD0; };
VSOut VSMain(uint vid : SV_VertexID) {
    VSOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.uv = uv;
    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}
float4 PSMain(VSOut inp) : SV_Target {
    return float4(FrameTex.Sample(LinearClamp, inp.uv).rgb, 1.0);
}
)";

LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(hwnd, msg, wp, lp);
}
} // namespace

bool OverlayPresenter::compile_present_shaders(std::string* error_out) {
    std::string src;
    if (std::filesystem::exists("shaders/present_quad.hlsl")) {
        std::ifstream f("shaders/present_quad.hlsl");
        std::ostringstream ss; ss << f.rdbuf(); src = ss.str();
    } else {
        src = kEmbeddedPresentQuadHLSL;
    }

    Microsoft::WRL::ComPtr<ID3DBlob> vs_blob, ps_blob, err;
    if (FAILED(D3DCompile(src.data(), src.size(), "present_quad.hlsl", nullptr, nullptr,
                          "VSMain", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs_blob, &err)) || !vs_blob) {
        if (error_out) *error_out = "Failed compiling overlay VSMain shader.";
        return false;
    }
    if (FAILED(D3DCompile(src.data(), src.size(), "present_quad.hlsl", nullptr, nullptr,
                          "PSMain", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &ps_blob, &err)) || !ps_blob) {
        if (error_out) *error_out = "Failed compiling overlay PSMain shader.";
        return false;
    }
    if (FAILED(device_->CreateVertexShader(vs_blob->GetBufferPointer(), vs_blob->GetBufferSize(), nullptr, &vs_quad_)) ||
        FAILED(device_->CreatePixelShader(ps_blob->GetBufferPointer(), ps_blob->GetBufferSize(), nullptr, &ps_quad_))) {
        if (error_out) *error_out = "Failed creating overlay D3D11 shaders.";
        return false;
    }
    return true;
}

bool OverlayPresenter::create_rtv() {
    rtv_.Reset();
    Microsoft::WRL::ComPtr<ID3D11Texture2D> bb;
    return SUCCEEDED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&bb))) &&
           SUCCEEDED(device_->CreateRenderTargetView(bb.Get(), nullptr, &rtv_));
}

bool OverlayPresenter::initialize_with_device(ID3D11Device* shared_device,
                                              ID3D11DeviceContext* shared_context,
                                              HWND target_game_hwnd,
                                              bool allow_tearing,
                                              uint32_t max_frame_latency,
                                              std::string* error_out) {
    shutdown();
    if (!shared_device || !shared_context) {
        if (error_out) *error_out = "OverlayPresenter requires a valid shared D3D11 device.";
        return false;
    }
    device_      = shared_device;
    context_     = shared_context;
    target_hwnd_ = target_game_hwnd;

    // Resolve initial overlay rectangle (target game client rect or primary screen)
    RectI bounds{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    if (target_hwnd_ && IsWindow(target_hwnd_)) {
        RECT cr{};
        if (GetClientRect(target_hwnd_, &cr)) {
            POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
            ClientToScreen(target_hwnd_, &tl);
            ClientToScreen(target_hwnd_, &br);
            if (br.x - tl.x >= 64 && br.y - tl.y >= 64) {
                bounds = {tl.x, tl.y, br.x, br.y};
            }
        }
    }

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = OverlayWndProc;
    wc.hInstance     = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"QFGLiveOverlayClass";
    RegisterClassExW(&wc);

    const DWORD ex_style = WS_EX_TOPMOST | WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    overlay_hwnd_ = CreateWindowExW(
        ex_style, wc.lpszClassName, L"QFG Live Overlay", WS_POPUP,
        bounds.left, bounds.top, bounds.width(), bounds.height(),
        nullptr, nullptr, wc.hInstance, nullptr);
    if (!overlay_hwnd_) {
        if (error_out) *error_out = "Failed creating Win32 Live Overlay window.";
        shutdown();
        return false;
    }

    SetLayeredWindowAttributes(overlay_hwnd_, 0, 255, LWA_ALPHA);
    // CRITICAL: Exclude QFG overlay from DXGI/WGC capture to eliminate recursive feedback loops!
    const BOOL aff_ok = SetWindowDisplayAffinity(overlay_hwnd_, WDA_EXCLUDEFROMCAPTURE);
    state_.excluded_from_capture = (aff_ok == TRUE);
    if (!state_.excluded_from_capture) {
        QFG_LOG_WARN("Overlay", "WDA_EXCLUDEFROMCAPTURE rejected by OS; disabling live overlay to prevent feedback loop.");
        if (error_out) *error_out = "OS rejected WDA_EXCLUDEFROMCAPTURE (requires Windows 10 2004+).";
        shutdown();
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_dev;
    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    Microsoft::WRL::ComPtr<IDXGIFactory2> f2;
    if (FAILED(device_.As(&dxgi_dev)) || FAILED(dxgi_dev->GetAdapter(&adapter)) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(&f2)))) {
        if (error_out) *error_out = "Failed retrieving IDXGIFactory2 from shared device.";
        shutdown();
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIFactory5> f5;
    if (SUCCEEDED(f2.As(&f5))) {
        BOOL tear = FALSE;
        if (SUCCEEDED(f5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &tear, sizeof(tear)))) {
            state_.tearing_supported = (tear == TRUE) && allow_tearing;
        }
    }

    DXGI_SWAP_CHAIN_DESC1 sd{};
    sd.Width            = static_cast<UINT>(bounds.width());
    sd.Height           = static_cast<UINT>(bounds.height());
    sd.Format           = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.SampleDesc.Count = 1;
    sd.BufferUsage      = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.BufferCount      = 3;
    sd.SwapEffect       = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    sd.Flags            = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
                          (state_.tearing_supported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);

    Microsoft::WRL::ComPtr<IDXGISwapChain1> sc1;
    if (FAILED(f2->CreateSwapChainForHwnd(device_.Get(), overlay_hwnd_, &sd, nullptr, nullptr, &sc1)) ||
        FAILED(sc1.As(&swap_chain_))) {
        if (error_out) *error_out = "Failed creating Flip-Model SwapChain for Live Overlay.";
        shutdown();
        return false;
    }
    f2->MakeWindowAssociation(overlay_hwnd_, DXGI_MWA_NO_ALT_ENTER);
    swap_chain_->SetMaximumFrameLatency(std::clamp(max_frame_latency, 1u, 3u));
    waitable_obj_ = swap_chain_->GetFrameLatencyWaitableObject();

    if (!create_rtv() || !compile_present_shaders(error_out)) {
        shutdown();
        return false;
    }

    D3D11_SAMPLER_DESC sdesc{};
    sdesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sdesc.AddressU = sdesc.AddressV = sdesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    device_->CreateSamplerState(&sdesc, &linear_sampler_);

    ShowWindow(overlay_hwnd_, SW_SHOWNOACTIVATE);
    state_.initialized = true;
    state_.visible     = true;
    state_.bounds      = bounds;
    QFG_LOG_INFO("Overlay", "Zero-Copy Live Overlay active (" + std::to_string(bounds.width()) + "x" +
                 std::to_string(bounds.height()) + ", WDA_EXCLUDEFROMCAPTURE=ON).");
    return true;
}

bool OverlayPresenter::sync_to_target_window() {
    if (!state_.initialized || !overlay_hwnd_) return false;

    // Pump overlay window messages non-blockingly on the worker thread
    MSG msg;
    while (PeekMessageW(&msg, overlay_hwnd_, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (!target_hwnd_) return true;
    if (!IsWindow(target_hwnd_)) {
        ShowWindow(overlay_hwnd_, SW_HIDE);
        state_.visible = false;
        return false;
    }
    if (IsIconic(target_hwnd_)) {
        if (state_.visible) { ShowWindow(overlay_hwnd_, SW_HIDE); state_.visible = false; }
        return false;
    }

    RECT cr{};
    if (GetClientRect(target_hwnd_, &cr)) {
        POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
        ClientToScreen(target_hwnd_, &tl);
        ClientToScreen(target_hwnd_, &br);
        RectI nb{tl.x, tl.y, br.x, br.y};
        if (nb.width() >= 64 && nb.height() >= 64 && needs_bounds_update(state_.bounds, nb)) {
            SetWindowPos(overlay_hwnd_, HWND_TOPMOST, nb.left, nb.top, nb.width(), nb.height(),
                         SWP_NOACTIVATE | SWP_SHOWWINDOW);
            rtv_.Reset();
            UINT flags = DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT |
                         (state_.tearing_supported ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0);
            if (SUCCEEDED(swap_chain_->ResizeBuffers(0, static_cast<UINT>(nb.width()), static_cast<UINT>(nb.height()),
                                                     DXGI_FORMAT_UNKNOWN, flags))) {
                create_rtv();
                state_.bounds = nb;
            }
        }
    }
    if (!state_.visible) {
        ShowWindow(overlay_hwnd_, SW_SHOWNOACTIVATE);
        state_.visible = true;
    }
    return true;
}

bool OverlayPresenter::present_srv(ID3D11ShaderResourceView* srv, bool vsync, double& present_ms_out) {
    present_ms_out = 0.0;
    if (!state_.initialized || !state_.visible || !srv || !rtv_) return false;

    const auto t0 = std::chrono::steady_clock::now();
    if (waitable_obj_) WaitForSingleObjectEx(waitable_obj_, 16, TRUE);

    D3D11_VIEWPORT vp{};
    vp.Width    = static_cast<float>(state_.bounds.width());
    vp.Height   = static_cast<float>(state_.bounds.height());
    vp.MaxDepth = 1.0f;

    ID3D11RenderTargetView* rtv = rtv_.Get();
    context_->OMSetRenderTargets(1, &rtv, nullptr);
    context_->RSSetViewports(1, &vp);
    context_->IASetInputLayout(nullptr);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vs_quad_.Get(), nullptr, 0);
    context_->PSSetShader(ps_quad_.Get(), nullptr, 0);
    context_->PSSetSamplers(0, 1, linear_sampler_.GetAddressOf());
    context_->PSSetShaderResources(0, 1, &srv);
    context_->Draw(3, 0);

    ID3D11ShaderResourceView* null_srv[1] = {nullptr};
    context_->PSSetShaderResources(0, 1, null_srv);

    UINT sync = vsync ? 1u : 0u;
    UINT flags = (!vsync && state_.tearing_supported) ? DXGI_PRESENT_ALLOW_TEARING : 0u;
    HRESULT hr = swap_chain_->Present(sync, flags);
    if (hr == DXGI_ERROR_INVALID_CALL && (flags & DXGI_PRESENT_ALLOW_TEARING)) {
        QFG_LOG_WARN("Overlay", "DXGI_PRESENT_ALLOW_TEARING rejected by DWM; switching to non-tearing Flip-Model.");
        state_.tearing_supported = false;
        hr = swap_chain_->Present(0u, 0u);
    }
    present_ms_out = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (SUCCEEDED(hr)) { ++state_.frames_presented; return true; }
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        QFG_LOG_ERROR("Overlay", "SwapChain device lost during Present (HRESULT=" + std::to_string(static_cast<long>(hr)) + ").");
    }
    return false;
}
#endif

void OverlayPresenter::shutdown() {
#ifdef _WIN32
    if (waitable_obj_) { CloseHandle(waitable_obj_); waitable_obj_ = nullptr; }
    linear_sampler_.Reset(); ps_quad_.Reset(); vs_quad_.Reset();
    rtv_.Reset(); swap_chain_.Reset();
    if (overlay_hwnd_) { DestroyWindow(overlay_hwnd_); overlay_hwnd_ = nullptr; }
    context_.Reset(); device_.Reset();
    target_hwnd_ = nullptr;
#endif
    state_ = OverlayState{};
}

} // namespace qfg
