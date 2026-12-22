#include "capture/capture_engine.hpp"
#include "core/geometry.hpp"
#include "core/logger.hpp"

#include <algorithm>
#include <chrono>

namespace qfg {

CaptureEngine::~CaptureEngine() { shutdown(); }

bool CaptureEngine::is_wgc_supported_on_os() {
    return WgcCaptureBackend::is_supported_on_os();
}

bool CaptureEngine::initialize(const CaptureTarget& target, std::string* error_out) {
#ifdef _WIN32
    D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    D3D_FEATURE_LEVEL fl_out{};
    Microsoft::WRL::ComPtr<ID3D11Device> dev;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 fls, 2, D3D11_SDK_VERSION, &dev, &fl_out, &ctx)) || !dev) {
        if (error_out) *error_out = "Failed creating D3D11 device for CaptureEngine.";
        return false;
    }
    return initialize_with_device(dev.Get(), ctx.Get(), target, error_out);
#else
    shutdown();
    target_ = target;
    if (error_out) *error_out = "Windows Capture APIs (DXGI / WGC) are unavailable on non-Windows hosts.";
    status_.active = false;
    status_.diagnostic_message = "Non-Windows platform: hardware desktop capture unavailable.";
    return false;
#endif
}

#ifdef _WIN32
bool CaptureEngine::initialize_with_device(ID3D11Device* shared_device,
                                           ID3D11DeviceContext* shared_context,
                                           const CaptureTarget& target,
                                           std::string* error_out) {
    shutdown();
    target_ = target;
    if (!shared_device || !shared_context) {
        if (error_out) *error_out = "Invalid shared D3D11 device passed to CaptureEngine.";
        return false;
    }
    if (target_.window_handle != 0) {
        HWND th = reinterpret_cast<HWND>(target_.window_handle);
        DWORD pid = 0;
        GetWindowThreadProcessId(th, &pid);
        if (pid == GetCurrentProcessId()) {
            if (error_out) *error_out = "Cannot capture QFG's own window. Select a running game window instead.";
            status_.diagnostic_message = "Self-capture blocked (target belongs to QFG.exe).";
            QFG_LOG_WARN("Capture", status_.diagnostic_message);
            return false;
        }
    }
    device_  = shared_device;
    context_ = shared_context;

    // 1) Try Windows Graphics Capture when explicitly requested OR in Auto mode for a specific HWND
    const bool try_wgc = (target_.window_handle != 0) &&
                         WgcCaptureBackend::is_compiled_in() &&
                         WgcCaptureBackend::is_supported_on_os() &&
                         (target_.preferred_api == CaptureApi::WindowsGraphicsCap ||
                          target_.preferred_api == CaptureApi::Auto);
    if (try_wgc) {
        std::string wgc_err;
        if (wgc_.initialize(device_.Get(), context_.Get(),
                            reinterpret_cast<HWND>(target_.window_handle),
                            target_.capture_cursor, &wgc_err)) {
            status_.active = true;
            status_.active_api = CaptureApi::WindowsGraphicsCap;
            RECT cr{};
            if (GetClientRect(reinterpret_cast<HWND>(target_.window_handle), &cr)) {
                status_.width  = static_cast<uint32_t>(std::max<LONG>(0, cr.right - cr.left));
                status_.height = static_cast<uint32_t>(std::max<LONG>(0, cr.bottom - cr.top));
            }
            status_.diagnostic_message = "Windows Graphics Capture (WGC) active (zero-copy window capture).";
            return true;
        }
        QFG_LOG_WARN("Capture", "WGC unavailable (" + wgc_err + "); falling back to DXGI Desktop Duplication.");
        if (target_.preferred_api == CaptureApi::WindowsGraphicsCap) {
            if (error_out) *error_out = wgc_err;
            shutdown();
            return false;
        }
    }

    // 2) DXGI Desktop Duplication (shared GPU device, zero-copy with GPU-side window sub-region crop)
    if (!reinitialize_duplication(error_out)) {
        shutdown();
        return false;
    }
    status_.active = true;
    status_.active_api = CaptureApi::DesktopDuplication;
    status_.diagnostic_message = "DXGI Desktop Duplication active (" +
        std::to_string(status_.width) + "x" + std::to_string(status_.height) + ").";
    QFG_LOG_INFO("Capture", status_.diagnostic_message);
    return true;
}
#endif

bool CaptureEngine::reinitialize_duplication(std::string* error_out) {
#ifdef _WIN32
    duplication_.Reset(); gpu_copy_tex_.Reset(); staging_tex_.Reset();
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_dev; Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    if (FAILED(device_.As(&dxgi_dev)) || FAILED(dxgi_dev->GetAdapter(&adapter))) return false;
    HMONITOR target_mon = nullptr;
    if (target_.window_handle != 0 && IsWindow(reinterpret_cast<HWND>(target_.window_handle)))
        target_mon = MonitorFromWindow(reinterpret_cast<HWND>(target_.window_handle), MONITOR_DEFAULTTONEAREST);

    Microsoft::WRL::ComPtr<IDXGIOutput> chosen, iter;
    for (UINT i = 0; adapter->EnumOutputs(i, &iter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_OUTPUT_DESC od{};
        if (SUCCEEDED(iter->GetDesc(&od))) {
            if ((target_mon && od.Monitor == target_mon) || (!target_mon && i == target_.output_index)) {
                chosen = iter; output_desc_ = od; break;
            }
        }
        iter.Reset();
    }
    if (!chosen) { if (FAILED(adapter->EnumOutputs(0, &chosen))) return false; chosen->GetDesc(&output_desc_); }
    Microsoft::WRL::ComPtr<IDXGIOutput1> out1;
    if (FAILED(chosen.As(&out1)) || FAILED(out1->DuplicateOutput(device_.Get(), &duplication_)) || !duplication_) {
        if (error_out) *error_out = "DuplicateOutput failed (ensure game is Borderless Windowed and on the active display GPU).";
        return false;
    }
    status_.width = static_cast<uint32_t>(output_desc_.DesktopCoordinates.right - output_desc_.DesktopCoordinates.left);
    status_.height = static_cast<uint32_t>(output_desc_.DesktopCoordinates.bottom - output_desc_.DesktopCoordinates.top);
    DEVMODEW dm{}; dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(output_desc_.DeviceName, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 0)
        status_.refresh_hz = static_cast<double>(dm.dmDisplayFrequency);
    return true;
#else
    (void)error_out; return false;
#endif
}

void CaptureEngine::shutdown() {
    wgc_.shutdown();
#ifdef _WIN32
    duplication_.Reset(); gpu_copy_tex_.Reset(); staging_tex_.Reset(); context_.Reset(); device_.Reset();
#endif
    status_.active = false;
}

#ifdef _WIN32
bool CaptureEngine::acquire_gpu_texture(Microsoft::WRL::ComPtr<ID3D11Texture2D>& out_tex,
                                        double& capture_ms_out,
                                        uint32_t timeout_ms) {
    capture_ms_out = 0.0;
    if (!status_.active) return false;

    // Route through WGC if active
    if (status_.active_api == CaptureApi::WindowsGraphicsCap && wgc_.is_active()) {
        uint32_t w = 0, h = 0;
        if (wgc_.acquire_gpu_texture(out_tex, w, h, capture_ms_out) && out_tex) {
            status_.width  = w;
            status_.height = h;
            ++frame_counter_;
            return true;
        }
        return false;
    }

    if (!duplication_) return false;
    if (target_.window_handle != 0) {
        HWND hwnd = reinterpret_cast<HWND>(target_.window_handle);
        if (!IsWindow(hwnd)) { status_.active = false; status_.diagnostic_message = "Target window closed."; return false; }
        if (IsIconic(hwnd)) { status_.diagnostic_message = "Target window minimized."; return false; }
    }

    const auto t0 = std::chrono::steady_clock::now();
    DXGI_OUTDUPL_FRAME_INFO fi{}; Microsoft::WRL::ComPtr<IDXGIResource> res;
    HRESULT hr = duplication_->AcquireNextFrame(timeout_ms, &fi, &res);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) return false;
    if (hr == DXGI_ERROR_ACCESS_LOST || hr == DXGI_ERROR_INVALID_CALL) {
        std::string rec_err;
        if (reinitialize_duplication(&rec_err)) { status_.recovered_from_loss = true; }
        else { status_.active = false; status_.diagnostic_message = rec_err; }
        return false;
    }
    if (FAILED(hr) || !res) return false;

    Microsoft::WRL::ComPtr<ID3D11Texture2D> acq;
    if (SUCCEEDED(res.As(&acq)) && acq) {
        D3D11_TEXTURE2D_DESC d{}; acq->GetDesc(&d);

        // Compute GPU-side crop box for target window so zero-copy shaders only process game pixels!
        CropRegion crop{0, 0, d.Width, d.Height};
        if (target_.window_handle != 0) {
            HWND hwnd = reinterpret_cast<HWND>(target_.window_handle);
            RECT cr{};
            if (IsWindow(hwnd) && GetClientRect(hwnd, &cr)) {
                POINT tl{cr.left, cr.top}, br{cr.right, cr.bottom};
                ClientToScreen(hwnd, &tl);
                ClientToScreen(hwnd, &br);
                RectI mon_r{output_desc_.DesktopCoordinates.left, output_desc_.DesktopCoordinates.top,
                            output_desc_.DesktopCoordinates.right, output_desc_.DesktopCoordinates.bottom};
                RectI win_r{tl.x, tl.y, br.x, br.y};
                auto c = WindowGeometryHelper::compute_monitor_crop(mon_r, win_r, 64);
                if (c.valid()) crop = c;
            }
        }

        bool alloc = !gpu_copy_tex_;
        if (!alloc) {
            D3D11_TEXTURE2D_DESC cd{}; gpu_copy_tex_->GetDesc(&cd);
            alloc = (cd.Width != crop.width || cd.Height != crop.height || cd.Format != d.Format);
        }
        if (alloc) {
            D3D11_TEXTURE2D_DESC cd = d;
            cd.Width = crop.width; cd.Height = crop.height;
            cd.Usage = D3D11_USAGE_DEFAULT; cd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            cd.CPUAccessFlags = 0; cd.MiscFlags = 0;
            device_->CreateTexture2D(&cd, nullptr, &gpu_copy_tex_);
            status_.width  = crop.width;
            status_.height = crop.height;
        }
        if (gpu_copy_tex_) {
            D3D11_BOX box{crop.x, crop.y, 0, crop.x + crop.width, crop.y + crop.height, 1};
            context_->CopySubresourceRegion(gpu_copy_tex_.Get(), 0, 0, 0, 0, acq.Get(), 0, &box);
            out_tex = gpu_copy_tex_;
        }
    }
    duplication_->ReleaseFrame();
    capture_ms_out = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ++frame_counter_;
    return out_tex != nullptr;
}
#endif

bool CaptureEngine::acquire_frame(FrameRGBA& out_frame, double& capture_ms_out, uint32_t timeout_ms) {
    capture_ms_out = 0.0;
#ifdef _WIN32
    Microsoft::WRL::ComPtr<ID3D11Texture2D> gtex;
    if (!acquire_gpu_texture(gtex, capture_ms_out, timeout_ms) || !gtex) return false;
    D3D11_TEXTURE2D_DESC d{}; gtex->GetDesc(&d);
    bool alloc = !staging_tex_;
    if (!alloc) { D3D11_TEXTURE2D_DESC sd{}; staging_tex_->GetDesc(&sd); alloc = (sd.Width != d.Width || sd.Height != d.Height); }
    if (alloc) {
        D3D11_TEXTURE2D_DESC sd = d; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; sd.MiscFlags = 0;
        if (FAILED(device_->CreateTexture2D(&sd, nullptr, &staging_tex_))) return false;
    }
    context_->CopyResource(staging_tex_.Get(), gtex.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    if (FAILED(context_->Map(staging_tex_.Get(), 0, D3D11_MAP_READ, 0, &m))) return false;
    const auto now_us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    out_frame = FrameRGBA::create(d.Width, d.Height, frame_counter_, now_us);
    const auto* base = static_cast<const uint8_t*>(m.pData);
    for (uint32_t y = 0; y < d.Height; ++y) {
        const uint8_t* sr = base + y * m.RowPitch;
        uint8_t* dr = &out_frame.pixels[static_cast<size_t>(y) * d.Width * 4];
        for (uint32_t x = 0; x < d.Width; ++x) {
            dr[x*4+0] = sr[x*4+2]; dr[x*4+1] = sr[x*4+1]; dr[x*4+2] = sr[x*4+0]; dr[x*4+3] = 255;
        }
    }
    context_->Unmap(staging_tex_.Get(), 0);
    return true;
#else
    (void)out_frame; (void)timeout_ms; return false;
#endif
}

} // namespace qfg
