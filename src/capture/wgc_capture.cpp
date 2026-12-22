#include "capture/wgc_capture.hpp"
#include "core/logger.hpp"

#include <algorithm>
#include <chrono>

#if defined(_WIN32) && defined(QFG_ENABLE_WGC)
  #include <unknwn.h>
  #include <inspectable.h>
  #include <dxgi1_2.h>
  #include <winrt/Windows.Foundation.h>
  #include <winrt/Windows.Foundation.Metadata.h>
  #include <winrt/Windows.Graphics.h>
  #include <winrt/Windows.Graphics.Capture.h>
  #include <winrt/Windows.Graphics.DirectX.h>
  #include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
  #include <windows.graphics.capture.interop.h>
  #include <windows.graphics.directx.direct3d11.interop.h>
#endif

namespace qfg {

struct WgcCaptureBackend::Impl {
    bool active = false;
#if defined(_WIN32) && defined(QFG_ENABLE_WGC)
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> gpu_copy_tex;
    winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice winrt_device{nullptr};
    winrt::Windows::Graphics::Capture::GraphicsCaptureItem item{nullptr};
    winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool frame_pool{nullptr};
    winrt::Windows::Graphics::Capture::GraphicsCaptureSession session{nullptr};
    winrt::Windows::Graphics::SizeInt32 last_size{0, 0};
    HWND target_hwnd = nullptr;
#endif
};

WgcCaptureBackend::WgcCaptureBackend() : impl_(new Impl()) {}
WgcCaptureBackend::~WgcCaptureBackend() {
    shutdown();
    delete impl_;
    impl_ = nullptr;
}

bool WgcCaptureBackend::is_compiled_in() noexcept {
#if defined(_WIN32) && defined(QFG_ENABLE_WGC)
    return true;
#else
    return false;
#endif
}

bool WgcCaptureBackend::is_supported_on_os() {
#ifdef _WIN32
    HKEY key = nullptr;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        char buf[64] = {0};
        DWORD sz = sizeof(buf);
        int build = 0;
        if (RegQueryValueExA(key, "CurrentBuildNumber", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) {
            build = std::atoi(buf);
        }
        RegCloseKey(key);
        return build >= 18362;
    }
#endif
    return false;
}

#ifdef _WIN32
bool WgcCaptureBackend::is_active() const noexcept {
    return impl_ && impl_->active;
}

bool WgcCaptureBackend::initialize(ID3D11Device* shared_device,
                                   ID3D11DeviceContext* shared_context,
                                   HWND target_hwnd,
                                   bool capture_cursor,
                                   std::string* error_out) {
    shutdown();
#if defined(QFG_ENABLE_WGC)
    if (!shared_device || !shared_context || !target_hwnd || !IsWindow(target_hwnd)) {
        if (error_out) *error_out = "WGC requires a valid shared D3D11 device and target HWND.";
        return false;
    }
    try {
        // Safe to call multiple times per thread; ignore RPC_E_CHANGED_MODE if apartment already set
        try { winrt::init_apartment(winrt::apartment_type::multi_threaded); } catch (...) {}

        impl_->device      = shared_device;
        impl_->context     = shared_context;
        impl_->target_hwnd = target_hwnd;

        Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_dev;
        if (FAILED(shared_device->QueryInterface(IID_PPV_ARGS(&dxgi_dev)))) {
            if (error_out) *error_out = "Failed querying IDXGIDevice for WGC.";
            return false;
        }

        winrt::com_ptr<::IInspectable> inspectable;
        HRESULT hr = CreateDirect3D11DeviceFromDXGIDevice(dxgi_dev.Get(), inspectable.put());
        if (FAILED(hr) || !inspectable) {
            if (error_out) *error_out = "CreateDirect3D11DeviceFromDXGIDevice failed.";
            return false;
        }
        impl_->winrt_device = inspectable.as<winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice>();

        auto interop = winrt::get_activation_factory<
            winrt::Windows::Graphics::Capture::GraphicsCaptureItem,
            IGraphicsCaptureItemInterop>();
        hr = interop->CreateForWindow(
            target_hwnd,
            winrt::guid_of<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem>(),
            winrt::put_abi(impl_->item));
        if (FAILED(hr) || !impl_->item) {
            if (error_out) *error_out = "WGC CreateForWindow failed for target HWND.";
            return false;
        }

        impl_->last_size = impl_->item.Size();
        if (impl_->last_size.Width <= 0 || impl_->last_size.Height <= 0) {
            if (error_out) *error_out = "WGC target window reported zero dimensions.";
            return false;
        }

        impl_->frame_pool = winrt::Windows::Graphics::Capture::Direct3D11CaptureFramePool::CreateFreeThreaded(
            impl_->winrt_device,
            winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            2,
            impl_->last_size);
        impl_->session = impl_->frame_pool.CreateCaptureSession(impl_->item);

        // Disable yellow capture border on Windows 11 21H2+ when supported
        if (winrt::Windows::Foundation::Metadata::ApiInformation::IsPropertyPresent(
                L"Windows.Graphics.Capture.GraphicsCaptureSession", L"IsBorderRequired")) {
            impl_->session.IsBorderRequired(false);
        }
        if (winrt::Windows::Foundation::Metadata::ApiInformation::IsPropertyPresent(
                L"Windows.Graphics.Capture.GraphicsCaptureSession", L"IsCursorCaptureEnabled")) {
            impl_->session.IsCursorCaptureEnabled(capture_cursor);
        }

        impl_->session.StartCapture();
        impl_->active = true;
        QFG_LOG_INFO("Capture", "Windows Graphics Capture (WGC) session active (" +
                     std::to_string(impl_->last_size.Width) + "x" + std::to_string(impl_->last_size.Height) + ").");
        return true;
    } catch (const winrt::hresult_error& ex) {
        if (error_out) *error_out = "WGC initialization exception (HRESULT=" + std::to_string(ex.code()) + ").";
        shutdown();
        return false;
    } catch (...) {
        if (error_out) *error_out = "WGC initialization failed with unexpected exception.";
        shutdown();
        return false;
    }
#else
    (void)shared_device; (void)shared_context; (void)target_hwnd; (void)capture_cursor;
    if (error_out) *error_out = "WGC was not compiled into this binary (C++/WinRT SDK headers unavailable at configure time).";
    return false;
#endif
}

void WgcCaptureBackend::shutdown() {
    if (!impl_) return;
#if defined(QFG_ENABLE_WGC)
    try {
        if (impl_->session) { impl_->session.Close(); impl_->session = nullptr; }
        if (impl_->frame_pool) { impl_->frame_pool.Close(); impl_->frame_pool = nullptr; }
        impl_->item = nullptr;
        impl_->winrt_device = nullptr;
    } catch (...) {}
    impl_->gpu_copy_tex.Reset();
    impl_->context.Reset();
    impl_->device.Reset();
#endif
    impl_->active = false;
}

bool WgcCaptureBackend::acquire_gpu_texture(Microsoft::WRL::ComPtr<ID3D11Texture2D>& out_tex,
                                            uint32_t& out_width,
                                            uint32_t& out_height,
                                            double& capture_ms_out) {
    capture_ms_out = 0.0;
#if defined(QFG_ENABLE_WGC)
    if (!impl_ || !impl_->active || !impl_->frame_pool) return false;
    if (impl_->target_hwnd && (!IsWindow(impl_->target_hwnd) || IsIconic(impl_->target_hwnd))) {
        return false;
    }
    const auto t0 = std::chrono::steady_clock::now();
    try {
        auto frame = impl_->frame_pool.TryGetNextFrame();
        if (!frame) return false;
        while (auto newer = impl_->frame_pool.TryGetNextFrame()) { frame.Close(); frame = std::move(newer); }

        const auto sz = frame.ContentSize();
        if (sz.Width <= 0 || sz.Height <= 0) {
            frame.Close();
            return false;
        }
        if (sz.Width != impl_->last_size.Width || sz.Height != impl_->last_size.Height) {
            impl_->last_size = sz;
            impl_->frame_pool.Recreate(
                impl_->winrt_device,
                winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                2,
                impl_->last_size);
        }

        auto access = frame.Surface().as<Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        Microsoft::WRL::ComPtr<ID3D11Texture2D> surf_tex;
        if (FAILED(access->GetInterface(IID_PPV_ARGS(&surf_tex))) || !surf_tex) {
            frame.Close();
            return false;
        }

        D3D11_TEXTURE2D_DESC td{};
        surf_tex->GetDesc(&td);
        const uint32_t w = static_cast<uint32_t>(std::min<int32_t>(sz.Width,  static_cast<int32_t>(td.Width)));
        const uint32_t h = static_cast<uint32_t>(std::min<int32_t>(sz.Height, static_cast<int32_t>(td.Height)));

        bool need_alloc = !impl_->gpu_copy_tex;
        if (!need_alloc) {
            D3D11_TEXTURE2D_DESC cd{};
            impl_->gpu_copy_tex->GetDesc(&cd);
            need_alloc = (cd.Width != w || cd.Height != h || cd.Format != td.Format);
        }
        if (need_alloc) {
            D3D11_TEXTURE2D_DESC cd{};
            cd.Width = w; cd.Height = h; cd.MipLevels = 1; cd.ArraySize = 1;
            cd.Format = td.Format; cd.SampleDesc.Count = 1;
            cd.Usage = D3D11_USAGE_DEFAULT; cd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            if (FAILED(impl_->device->CreateTexture2D(&cd, nullptr, &impl_->gpu_copy_tex))) {
                frame.Close();
                return false;
            }
        }

        D3D11_BOX box{0, 0, 0, w, h, 1};
        impl_->context->CopySubresourceRegion(impl_->gpu_copy_tex.Get(), 0, 0, 0, 0, surf_tex.Get(), 0, &box);
        frame.Close();

        out_tex    = impl_->gpu_copy_tex;
        out_width  = w;
        out_height = h;
        capture_ms_out = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return true;
    } catch (...) {
        return false;
    }
#else
    (void)out_tex; (void)out_width; (void)out_height;
    return false;
#endif
}
#endif

} // namespace qfg
