#pragma once
#include "core/types.hpp"
#include <string>
#include <vector>
#include <memory>

namespace qfg {
struct GpuAdapterInfo {
    uint32_t index = 0;
    GpuVendor vendor = GpuVendor::Unknown;
    uint32_t vendor_id = 0;
    uint32_t device_id = 0;
    std::string name = "Unavailable";
    std::string driver_version = "Unavailable";
    uint64_t dedicated_vram_mb = 0;
    uint64_t shared_mem_mb = 0;
    bool supports_d3d11 = false;
    bool supports_d3d12 = false;
    bool supports_compute_cs50 = false;
    bool supports_fp16 = false;
    bool hardware_validated = false;
    std::string capability_notes;
};

struct DisplayInfo {
    std::string name = "Primary Display";
    uint32_t width = 0;
    uint32_t height = 0;
    double refresh_hz = 0.0;
    bool primary = true;
};

struct SystemHardwareInfo {
    std::string cpu_model = "Unavailable";
    uint32_t logical_cores = 0;
    uint64_t total_ram_mb = 0;
    std::string os_version = "Unavailable";
    std::vector<GpuAdapterInfo> gpus;
    std::vector<DisplayInfo> displays;
};

struct VendorBackendCapabilities {
    GpuVendor vendor = GpuVendor::Unknown;
    std::string backend_name;
    bool compute_shader_fg_supported = false;
    bool vendor_optical_flow_sdk = false;
    bool validated_on_real_hardware = false;
    std::string limitation_summary;
};

class IGpuVendorAdapter {
public:
    virtual ~IGpuVendorAdapter() = default;
    virtual GpuVendor vendor() const noexcept = 0;
    virtual VendorBackendCapabilities query_capabilities(const GpuAdapterInfo& info) const = 0;
};

class IGpuComputeBackend {
public:
    virtual ~IGpuComputeBackend() = default;
    virtual GpuBackendType type() const noexcept = 0;
    virtual std::string name() const = 0;
    virtual bool initialize(uint32_t adapter_index, std::string* error_out) = 0;
    virtual void shutdown() = 0;
    virtual bool is_initialized() const noexcept = 0;
    virtual bool handle_device_lost(std::string* error_out) = 0;
    virtual GpuAdapterInfo active_adapter() const = 0;
    virtual bool process_frame_pair_rgba(const FrameRGBA& prev, const FrameRGBA& curr,
                                         const FrameGenConfig& fg_cfg, const EnhancementConfig& enh_cfg,
                                         std::vector<FrameRGBA>& generated_out,
                                         double& gpu_processing_ms_out, bool& scene_cut_out) = 0;
};
} // namespace qfg
