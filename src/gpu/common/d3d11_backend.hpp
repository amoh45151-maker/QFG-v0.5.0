#pragma once
#include "gpu/common/gpu_hal.hpp"
#include "core/geometry.hpp"
#include "frame_generation/frame_generation_engine.hpp"
#ifdef _WIN32
  #ifndef NOMINMAX
    #define NOMINMAX
  #endif
  #include <d3d11.h>
  #include <dxgi1_4.h>
  #include <wrl/client.h>
#endif

namespace qfg {
class D3D11ComputeBackend final : public IGpuComputeBackend {
public:
    D3D11ComputeBackend() = default;
    ~D3D11ComputeBackend() override { shutdown(); }
    GpuBackendType type() const noexcept override { return GpuBackendType::Direct3D11; }
    std::string name() const override { return "Direct3D 11 Multi-Scale HLSL Compute Backend"; }
    bool initialize(uint32_t adapter_index, std::string* error_out) override;
    void shutdown() override;
    bool is_initialized() const noexcept override { return initialized_; }
    bool handle_device_lost(std::string* error_out) override;
    GpuAdapterInfo active_adapter() const override { return adapter_info_; }
    bool process_frame_pair_rgba(const FrameRGBA& prev, const FrameRGBA& curr,
                                 const FrameGenConfig& fg_cfg, const EnhancementConfig& enh_cfg,
                                 std::vector<FrameRGBA>& generated_out,
                                 double& gpu_processing_ms_out, bool& scene_cut_out) override;
#ifdef _WIN32
    bool prepare_motion_field_gpu(ID3D11Texture2D* prev_tex, ID3D11Texture2D* curr_tex,
                                  const FrameGenConfig& fg_cfg, double& gpu_ms_out);
    bool synthesize_intermediate_gpu(float alpha, const FrameGenConfig& fg_cfg, const EnhancementConfig& enh_cfg,
                                     ID3D11ShaderResourceView** out_generated_srv, double& gpu_ms_out);
    bool enhance_native_gpu_texture(ID3D11Texture2D* native_tex, const EnhancementConfig& enh_cfg,
                                    ID3D11ShaderResourceView** out_native_srv);
    ID3D11Device* device() const noexcept { return device_.Get(); }
    ID3D11DeviceContext* context() const noexcept { return context_.Get(); }
#endif
private:
    bool initialized_ = false;
    uint32_t adapter_index_ = 0;
    GpuAdapterInfo adapter_info_{};
    double last_gpu_ms_ = 0.0;
    int finest_flow_lvl_ = 0;
    float active_flow_scale_ = 1.0f;
#ifdef _WIN32
    bool compile_shaders(std::string* error_out);
    bool ensure_working_resources(uint32_t width, uint32_t height, DXGI_FORMAT input_fmt);
    static constexpr int kMaxPyramid = 4;
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> cs_luma_, cs_downsample_, cs_scene_diff_, cs_flow_, cs_flow_smooth_, cs_interp_, cs_enhance_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> linear_sampler_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> cb_params_;
    uint32_t res_w_ = 0, res_h_ = 0;
    DXGI_FORMAT res_fmt_ = DXGI_FORMAT_UNKNOWN;
    std::vector<PyramidLevelDesc> pyr_plan_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex_prev_, tex_curr_, tex_interp_, tex_enhanced_, tex_native_enh_, tex_readback_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_prev_, srv_curr_, srv_interp_, srv_enhanced_, srv_native_enh_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav_interp_, uav_enhanced_, uav_native_enh_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex_luma_prev_[kMaxPyramid], tex_luma_curr_[kMaxPyramid], tex_flow_[kMaxPyramid], tex_flow_smooth_[kMaxPyramid];
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_luma_prev_[kMaxPyramid], srv_luma_curr_[kMaxPyramid], srv_flow_[kMaxPyramid], srv_flow_smooth_[kMaxPyramid];
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav_luma_prev_[kMaxPyramid], uav_luma_curr_[kMaxPyramid], uav_flow_[kMaxPyramid], uav_flow_smooth_[kMaxPyramid];
    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex_scene_stat_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_scene_stat_;
    Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> uav_scene_stat_;
    Microsoft::WRL::ComPtr<ID3D11Query> q_disjoint_[2], q_ts_start_[2], q_ts_end_[2];
    bool q_pending_[2] = {false, false};
    int q_slot_ = 0;
#endif
};
} // namespace qfg
