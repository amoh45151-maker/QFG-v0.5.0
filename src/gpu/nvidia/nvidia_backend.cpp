#include "gpu/nvidia/nvidia_backend.hpp"
namespace qfg {
VendorBackendCapabilities NvidiaVendorAdapter::query_capabilities(const GpuAdapterInfo& info) const {
    VendorBackendCapabilities caps;
    caps.vendor = GpuVendor::NVIDIA;
    caps.backend_name = "NVIDIA Direct3D 11 HLSL Compute Path";
    caps.compute_shader_fg_supported = info.supports_d3d11 && info.supports_compute_cs50;
    caps.vendor_optical_flow_sdk = false;
    caps.validated_on_real_hardware = false;
    caps.limitation_summary =
        "Uses vendor-neutral HLSL Compute Shaders (CS 5.0). Optional NVIDIA Optical Flow SDK (NVOFA) integration is planned for a future phase. Physical GPU validation pending.";
    return caps;
}
} // namespace qfg
