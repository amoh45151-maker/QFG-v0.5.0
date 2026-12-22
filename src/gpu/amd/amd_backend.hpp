#pragma once
#include "gpu/common/gpu_hal.hpp"
namespace qfg {
class AmdVendorAdapter final : public IGpuVendorAdapter {
public:
    GpuVendor vendor() const noexcept override { return GpuVendor::AMD; }
    VendorBackendCapabilities query_capabilities(const GpuAdapterInfo& info) const override;
};
} // namespace qfg
