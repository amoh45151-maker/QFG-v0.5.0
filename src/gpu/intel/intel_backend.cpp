#include "gpu/intel/intel_backend.hpp"
namespace qfg {
VendorBackendCapabilities IntelVendorAdapter::query_capabilities(const GpuAdapterInfo& info) const {
    VendorBackendCapabilities caps;
    caps.vendor = GpuVendor::Intel;
    caps.backend_name = "Intel Direct3D 11 HLSL Compute Path";
    caps.compute_shader_fg_supported = info.supports_d3d11 && info.supports_compute_cs50;
    caps.vendor_optical_flow_sdk = false;
    caps.validated_on_real_hardware = false;
    caps.limitation_summary =
        "Uses vendor-neutral HLSL Compute Shaders (CS 5.0). Adaptive mode recommended for integrated Intel GPUs. Physical Intel Arc/iGPU validation pending.";
    return caps;
}
} // namespace qfg
