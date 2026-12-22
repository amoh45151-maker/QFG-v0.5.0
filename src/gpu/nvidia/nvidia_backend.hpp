#pragma once
#include "gpu/common/gpu_hal.hpp"
namespace qfg {
class NvidiaVendorAdapter final : public IGpuVendorAdapter {
public:
    GpuVendor vendor() const noexcept override { return GpuVendor::NVIDIA; }
    VendorBackendCapabilities query_capabilities(const GpuAdapterInfo& info) const override;
};
} // namespace qfg
