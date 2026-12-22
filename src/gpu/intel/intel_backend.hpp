#pragma once
#include "gpu/common/gpu_hal.hpp"
namespace qfg {
class IntelVendorAdapter final : public IGpuVendorAdapter {
public:
    GpuVendor vendor() const noexcept override { return GpuVendor::Intel; }
    VendorBackendCapabilities query_capabilities(const GpuAdapterInfo& info) const override;
};
} // namespace qfg
