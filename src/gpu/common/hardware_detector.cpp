#include "gpu/common/hardware_detector.hpp"
#include "gpu/nvidia/nvidia_backend.hpp"
#include "gpu/amd/amd_backend.hpp"
#include "gpu/intel/intel_backend.hpp"
#include <thread>
#include <sstream>

#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <windows.h>
  #include <dxgi1_6.h>
  #include <d3d11.h>
  #include <wrl/client.h>
  #include <intrin.h>
#else
  #include <fstream>
  #include <sys/utsname.h>
#endif

namespace qfg {

GpuVendor HardwareDetector::classify_vendor(uint32_t pci_vendor_id) noexcept {
    switch (pci_vendor_id) {
        case 0x10DE: return GpuVendor::NVIDIA;
        case 0x1002: return GpuVendor::AMD;
        case 0x8086: return GpuVendor::Intel;
        default:     return GpuVendor::Unknown;
    }
}

std::unique_ptr<IGpuVendorAdapter> HardwareDetector::create_vendor_adapter(GpuVendor vendor) {
    switch (vendor) {
        case GpuVendor::NVIDIA: return std::make_unique<NvidiaVendorAdapter>();
        case GpuVendor::AMD:    return std::make_unique<AmdVendorAdapter>();
        case GpuVendor::Intel:  return std::make_unique<IntelVendorAdapter>();
        default:                return nullptr;
    }
}

VendorBackendCapabilities HardwareDetector::evaluate_adapter_capabilities(const GpuAdapterInfo& info) {
    auto adapter = create_vendor_adapter(info.vendor);
    if (adapter) return adapter->query_capabilities(info);
    VendorBackendCapabilities fb;
    fb.vendor = info.vendor;
    fb.backend_name = "Generic / Unverified Adapter";
    fb.compute_shader_fg_supported = info.supports_d3d11 && info.supports_compute_cs50;
    fb.validated_on_real_hardware = false;
    fb.limitation_summary = "Unknown GPU vendor; generic compute fallback only.";
    return fb;
}

#ifdef _WIN32
namespace {
std::string wide_to_utf8(const wchar_t* ws) {
    if (!ws || !*ws) return "";
    int sz = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
    if (sz <= 1) return "";
    std::string out(static_cast<size_t>(sz - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), sz, nullptr, nullptr);
    return out;
}
std::string detect_cpu_brand_win32() {
    int cpu_info[4] = {0};
    char brand[49] = {0};
    __cpuid(cpu_info, 0x80000000);
    if (static_cast<unsigned int>(cpu_info[0]) >= 0x80000004) {
        __cpuid(reinterpret_cast<int*>(brand),      0x80000002);
        __cpuid(reinterpret_cast<int*>(brand + 16), 0x80000003);
        __cpuid(reinterpret_cast<int*>(brand + 32), 0x80000004);
        std::string s(brand);
        auto first = s.find_first_not_of(' ');
        return (first == std::string::npos) ? "Unavailable" : s.substr(first);
    }
    return "Unavailable";
}
std::string detect_windows_version() {
    HKEY key = nullptr;
    std::string product = "Windows", build, display;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        char buf[128] = {0}; DWORD sz = sizeof(buf);
        if (RegQueryValueExA(key, "ProductName", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) product = buf;
        sz = sizeof(buf);
        if (RegQueryValueExA(key, "CurrentBuildNumber", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) build = buf;
        sz = sizeof(buf);
        if (RegQueryValueExA(key, "DisplayVersion", nullptr, nullptr, reinterpret_cast<LPBYTE>(buf), &sz) == ERROR_SUCCESS) display = buf;
        RegCloseKey(key);
    }
    if (!build.empty() && std::atoi(build.c_str()) >= 22000 && product.find("Windows 10") != std::string::npos) {
        product.replace(product.find("Windows 10"), 10, "Windows 11");
    }
    std::ostringstream oss;
    oss << product;
    if (!display.empty()) oss << " " << display;
    if (!build.empty()) oss << " (Build " << build << ")";
    return oss.str();
}
} // namespace
#endif

SystemHardwareInfo HardwareDetector::detect() {
    SystemHardwareInfo hw;
    hw.logical_cores = std::thread::hardware_concurrency();
#ifdef _WIN32
    hw.cpu_model  = detect_cpu_brand_win32();
    hw.os_version = detect_windows_version();
    MEMORYSTATUSEX ms{}; ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) hw.total_ram_mb = ms.ullTotalPhys / (1024ULL * 1024ULL);

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        for (UINT idx = 0; factory->EnumAdapters1(idx, &adapter) != DXGI_ERROR_NOT_FOUND; ++idx) {
            DXGI_ADAPTER_DESC1 desc{};
            if (FAILED(adapter->GetDesc1(&desc)) || (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) { adapter.Reset(); continue; }
            GpuAdapterInfo gi;
            gi.index = idx; gi.vendor_id = desc.VendorId; gi.device_id = desc.DeviceId;
            gi.vendor = classify_vendor(desc.VendorId);
            gi.name = wide_to_utf8(desc.Description);
            gi.dedicated_vram_mb = static_cast<uint64_t>(desc.DedicatedVideoMemory) / (1024ULL * 1024ULL);
            gi.shared_mem_mb = static_cast<uint64_t>(desc.SharedSystemMemory) / (1024ULL * 1024ULL);

            LARGE_INTEGER umd_ver{};
            if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &umd_ver))) {
                const uint64_t v = static_cast<uint64_t>(umd_ver.QuadPart);
                std::ostringstream dv;
                dv << ((v >> 48) & 0xFFFF) << "." << ((v >> 32) & 0xFFFF) << "." << ((v >> 16) & 0xFFFF) << "." << (v & 0xFFFF);
                gi.driver_version = dv.str();
            }

            D3D_FEATURE_LEVEL fl_req[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
            D3D_FEATURE_LEVEL fl_out{};
            Microsoft::WRL::ComPtr<ID3D11Device> probe_dev;
            if (SUCCEEDED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                                            fl_req, 2, D3D11_SDK_VERSION, &probe_dev, &fl_out, nullptr)) && probe_dev) {
                gi.supports_d3d11 = true;
                gi.supports_compute_cs50 = (fl_out >= D3D_FEATURE_LEVEL_11_0);
                D3D11_FEATURE_DATA_SHADER_MIN_PRECISION_SUPPORT prec{};
                if (SUCCEEDED(probe_dev->CheckFeatureSupport(D3D11_FEATURE_SHADER_MIN_PRECISION_SUPPORT, &prec, sizeof(prec))))
                    gi.supports_fp16 = (prec.AllOtherShaderStagesMinPrecision & D3D11_SHADER_MIN_PRECISION_16_BIT) != 0;
            }
            gi.capability_notes = evaluate_adapter_capabilities(gi).limitation_summary;
            hw.gpus.push_back(gi);

            Microsoft::WRL::ComPtr<IDXGIOutput> output;
            for (UINT oi = 0; adapter->EnumOutputs(oi, &output) != DXGI_ERROR_NOT_FOUND; ++oi) {
                DXGI_OUTPUT_DESC od{};
                if (SUCCEEDED(output->GetDesc(&od)) && od.AttachedToDesktop) {
                    DisplayInfo di;
                    di.name = wide_to_utf8(od.DeviceName);
                    di.width = static_cast<uint32_t>(od.DesktopCoordinates.right - od.DesktopCoordinates.left);
                    di.height = static_cast<uint32_t>(od.DesktopCoordinates.bottom - od.DesktopCoordinates.top);
                    di.primary = (od.DesktopCoordinates.left == 0 && od.DesktopCoordinates.top == 0);
                    DEVMODEW dm{}; dm.dmSize = sizeof(dm);
                    if (EnumDisplaySettingsW(od.DeviceName, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 0)
                        di.refresh_hz = static_cast<double>(dm.dmDisplayFrequency);
                    hw.displays.push_back(di);
                }
                output.Reset();
            }
            adapter.Reset();
        }
    }
#else
    struct utsname u{};
    if (uname(&u) == 0) hw.os_version = std::string(u.sysname) + " " + u.release + " (" + u.machine + ")";
    std::ifstream cpuinfo("/proc/cpuinfo");
    std::string line;
    while (std::getline(cpuinfo, line)) {
        if (line.rfind("model name", 0) == 0) {
            auto pos = line.find(':');
            if (pos != std::string::npos) { hw.cpu_model = line.substr(pos + 2); break; }
        }
    }
    std::ifstream meminfo("/proc/meminfo");
    while (std::getline(meminfo, line)) {
        if (line.rfind("MemTotal:", 0) == 0) {
            std::istringstream iss(line.substr(9));
            uint64_t kb = 0;
            if (iss >> kb) hw.total_ram_mb = kb / 1024ULL;
            break;
        }
    }
#endif
    return hw;
}

} // namespace qfg
