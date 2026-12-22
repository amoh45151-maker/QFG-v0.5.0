#include "gpu/amd/amd_backend.hpp"
namespace qfg {
VendorBackendCapabilities AmdVendorAdapter::query_capabilities(const GpuAdapterInfo& info) const {
    VendorBackendCapabilities caps;
    caps.vendor = GpuVendor::AMD;
    caps.backend_name = "AMD Direct3D 11 HLSL Compute Path";
    caps.compute_shader_fg_supported = info.supports_d3d11 && info.supports_compute_cs50;
    caps.vendor_optical_flow_sdk = false;
    caps.validated_on_real_hardware = false;
    caps.limitation_summary =
        "Uses vendor-neutral HLSL Compute Shaders (CS 5.0) sized in 8x8 threadgroups suited for RDNA Wave32/Wave64. Physical GPU validation on Windows pending.";
    return caps;
}
} // namespace qfg
