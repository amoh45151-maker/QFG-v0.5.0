#include "gpu/common/d3d11_backend.hpp"
#include "gpu/common/hardware_detector.hpp"
#include "core/logger.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>

#ifdef _WIN32
  #include <d3d10.h>
  #include <d3dcompiler.h>
  #include <filesystem>
  #include <fstream>
  #include <sstream>
#endif

namespace qfg {
#ifdef _WIN32
namespace {
struct alignas(16) CBLuma { uint32_t width, height, pad0, pad1; };
struct alignas(16) CBDownsample { uint32_t sw, sh, dw, dh; };
struct alignas(16) CBSceneDiff { uint32_t w, h; float thresh; uint32_t pad0; };
struct alignas(16) CBSmooth { uint32_t w, h, pad0, pad1; };
struct alignas(16) CBFlow {
    uint32_t width, height; int32_t search_radius, block_radius; uint32_t preserve_ui; float alpha;
    uint32_t has_coarse, coarse_w, coarse_h; float step_size; uint32_t enable_subpixel; float pad0;
};
struct alignas(16) CBInterp {
    uint32_t width, height; float alpha, conf_thresh;
    uint32_t force_cut, preserve_ui; float flow_scale, pad0;
};
struct alignas(16) CBEnhance { uint32_t width, height; float sharpness; uint32_t edge_preserve; };

static_assert(sizeof(CBLuma)       % 16 == 0 && sizeof(CBLuma)       <= 64, "CBLuma alignment");
static_assert(sizeof(CBDownsample) % 16 == 0 && sizeof(CBDownsample) <= 64, "CBDownsample alignment");
static_assert(sizeof(CBSceneDiff)  % 16 == 0 && sizeof(CBSceneDiff)  <= 64, "CBSceneDiff alignment");
static_assert(sizeof(CBSmooth)     % 16 == 0 && sizeof(CBSmooth)     <= 64, "CBSmooth alignment");
static_assert(sizeof(CBFlow)       % 16 == 0 && sizeof(CBFlow)       <= 64, "CBFlow alignment");
static_assert(sizeof(CBInterp)     % 16 == 0 && sizeof(CBInterp)     <= 64, "CBInterp alignment");
static_assert(sizeof(CBEnhance)    % 16 == 0 && sizeof(CBEnhance)    <= 64, "CBEnhance alignment");

const char* kEmbLuma = R"QFG_HLSL(
// QFG — Frame Generation | Rec.709 Luma Extraction Compute Shader (CS 5.0)
Texture2D<float4> InputFrame : register(t0);
RWTexture2D<float> OutputLuma : register(u0);

cbuffer LumaParams : register(b0) {
    uint Width;
    uint Height;
    uint Pad0;
    uint Pad1;
};

[numthreads(8, 8, 1)]
void main(uint3 dtid : SV_DispatchThreadID) {
    if (dtid.x >= Width || dtid.y >= Height) return;
    float3 rgb = saturate(InputFrame.Load(int3(dtid.xy, 0)).rgb);
    OutputLuma[dtid.xy] = dot(rgb, float3(0.2126, 0.7152, 0.0722));
}
)QFG_HLSL";
const char* kEmbDownsample = R"QFG_HLSL(
// QFG — Frame Generation | 2x2 Box Downsample for 4-Level Pyramid (CS 5.0)
Texture2D<float> SrcLuma : register(t0);
RWTexture2D<float> DstLuma : register(u0);

cbuffer DownsampleParams : register(b0) {
    uint SrcWidth;
    uint SrcHeight;
    uint DstWidth;
    uint DstHeight;
};

[numthreads(8, 8, 1)]
void main(uint3 dtid : SV_DispatchThreadID) {
    if (dtid.x >= DstWidth || dtid.y >= DstHeight) return;
    uint x0 = min(dtid.x * 2, SrcWidth - 1);
    uint y0 = min(dtid.y * 2, SrcHeight - 1);
    uint x1 = min(x0 + 1, SrcWidth - 1);
    uint y1 = min(y0 + 1, SrcHeight - 1);
    DstLuma[dtid.xy] = 0.25 * (
        SrcLuma.Load(int3(x0, y0, 0)) + SrcLuma.Load(int3(x1, y0, 0)) +
        SrcLuma.Load(int3(x0, y1, 0)) + SrcLuma.Load(int3(x1, y1, 0))
    );
}
)QFG_HLSL";
const char* kEmbSceneDiff = R"QFG_HLSL(
// QFG — Frame Generation | Motion-Invariant 16-Bin Histogram + MAD Scene-Cut Detector (CS 5.0)
Texture2D<float> PrevCoarseLuma : register(t0);
Texture2D<float> CurrCoarseLuma : register(t1);
RWTexture2D<float2> OutSceneStat : register(u0);

cbuffer SceneDiffParams : register(b0) {
    uint Width;
    uint Height;
    float Threshold;
    uint Pad0;
};

groupshared uint gs_histA[16];
groupshared uint gs_histB[16];
groupshared float gs_mad[64];

[numthreads(8, 8, 1)]
void main(uint3 gtid : SV_GroupThreadID, uint gidx : SV_GroupIndex) {
    if (gidx < 16) { gs_histA[gidx] = 0; gs_histB[gidx] = 0; }
    gs_mad[gidx] = 0.0;
    GroupMemoryBarrierWithGroupSync();

    float localSum = 0.0, localCnt = 0.0;
    for (uint y = gtid.y; y < Height; y += 8) {
        for (uint x = gtid.x; x < Width; x += 8) {
            float a = saturate(PrevCoarseLuma.Load(int3(x, y, 0)));
            float b = saturate(CurrCoarseLuma.Load(int3(x, y, 0)));
            localSum += abs(a - b);
            localCnt += 1.0;
            InterlockedAdd(gs_histA[min(15u, uint(a * 15.999))], 1u);
            InterlockedAdd(gs_histB[min(15u, uint(b * 15.999))], 1u);
        }
    }
    gs_mad[gidx] = localSum / max(1.0, localCnt);
    GroupMemoryBarrierWithGroupSync();

    for (uint stride = 32; stride > 0; stride >>= 1) {
        if (gidx < stride) gs_mad[gidx] += gs_mad[gidx + stride];
        GroupMemoryBarrierWithGroupSync();
    }

    if (gidx == 0) {
        float totalPx = max(1.0, float(Width * Height));
        float histL1 = 0.0;
        [unroll]
        for (uint i = 0; i < 16; ++i) {
            histL1 += abs(float(gs_histA[i]) / totalPx - float(gs_histB[i]) / totalPx);
        }
        histL1 *= 0.5;
        float rawMad = gs_mad[0] / 64.0;
        float isCut = (histL1 >= max(Threshold, 0.28) && rawMad >= Threshold) ? 1.0 : 0.0;
        OutSceneStat[uint2(0, 0)] = float2(min(histL1, rawMad), isCut);
    }
}
)QFG_HLSL";
const char* kEmbFlow = R"QFG_HLSL(
// QFG — Frame Generation | Multi-Scale Bilateral Midpoint Optical Flow + Parabolic Sub-Pixel (CS 5.0)
Texture2D<float> PrevLuma    : register(t0);
Texture2D<float> CurrLuma    : register(t1);
Texture2D<float4> CoarseFlow : register(t2);
SamplerState LinearClamp     : register(s0);
RWTexture2D<float4> OutFlowConf : register(u0);

cbuffer FlowParams : register(b0) {
    uint Width;
    uint Height;
    int SearchRadius;
    int BlockRadius;
    uint PreserveStaticUI;
    float Alpha;
    uint HasCoarseFlow;
    uint CoarseWidth;
    uint CoarseHeight;
    float StepSize;
    uint EnableSubPixel;
    float Pad0;
};

float EvalCandidateCost(int2 pos, float2 cand, float2 invSize, float t, int br, float regW, out float outSad) {
    float sad = 0.0, validCnt = 0.0, oobCnt = 0.0;
    for (int py = -br; py <= br; ++py) {
        for (int px = -br; px <= br; ++px) {
            float2 mid = float2(pos + int2(px, py));
            float2 pA = mid - t * cand;
            float2 pB = mid + (1.0 - t) * cand;
            bool aIn = (pA.x >= 0.0 && pA.x <= float(Width - 1) && pA.y >= 0.0 && pA.y <= float(Height - 1));
            bool bIn = (pB.x >= 0.0 && pB.x <= float(Width - 1) && pB.y >= 0.0 && pB.y <= float(Height - 1));
            if (aIn && bIn) {
                sad += abs(PrevLuma.SampleLevel(LinearClamp, (pA + 0.5) * invSize, 0) -
                           CurrLuma.SampleLevel(LinearClamp, (pB + 0.5) * invSize, 0));
                validCnt += 1.0;
            } else { oobCnt += 1.0; }
        }
    }
    if (validCnt < 1.0) { outSad = 1.0; return 1e9; }
    outSad = sad / validCnt;
    return outSad + 0.004 * (oobCnt / (validCnt + oobCnt)) + regW * (abs(cand.x) + abs(cand.y));
}

[numthreads(8, 8, 1)]
void main(uint3 dtid : SV_DispatchThreadID) {
    if (dtid.x >= Width || dtid.y >= Height) return;
    int2 pos = int2(dtid.xy);
    float2 invSize = float2(1.0 / float(Width), 1.0 / float(Height));
    float t = clamp(Alpha, 0.05, 0.95);

    float2 baseMV = float2(0.0, 0.0);
    if (HasCoarseFlow != 0 && CoarseWidth > 0 && CoarseHeight > 0) {
        baseMV = CoarseFlow.SampleLevel(LinearClamp, (float2(dtid.xy) + 0.5) * invSize, 0).xy * 2.0;
    }

    int sr = clamp(SearchRadius, 1, 5);
    int br = clamp(BlockRadius, 1, 2);
    float stepSz = max(0.5, StepSize);
    int rSteps = int(round(float(sr) / stepSz));
    float regW = (HasCoarseFlow == 0) ? 0.0018 : 0.0002;

    float2 bestMV = baseMV;
    float bestCost = 1e9, bestSad = 1.0;

    for (int dy = -rSteps; dy <= rSteps; ++dy) {
        for (int dx = -rSteps; dx <= rSteps; ++dx) {
            float2 cand = baseMV + float2(float(dx), float(dy)) * stepSz;
            float sad = 1.0;
            float cost = EvalCandidateCost(pos, cand, invSize, t, br, regW, sad);
            if (cost < bestCost) { bestCost = cost; bestSad = sad; bestMV = cand; }
        }
    }

    if (EnableSubPixel != 0 && bestCost < 1e8) {
        float dummySad = 0.0;
        float h = 0.5 * stepSz;
        float cL = EvalCandidateCost(pos, bestMV + float2(-h, 0.0), invSize, t, br, regW, dummySad);
        float cR = EvalCandidateCost(pos, bestMV + float2( h, 0.0), invSize, t, br, regW, dummySad);
        float cU = EvalCandidateCost(pos, bestMV + float2(0.0, -h), invSize, t, br, regW, dummySad);
        float cD = EvalCandidateCost(pos, bestMV + float2(0.0,  h), invSize, t, br, regW, dummySad);
        float denomX = 2.0 * (cL - 2.0 * bestCost + cR);
        float denomY = 2.0 * (cU - 2.0 * bestCost + cD);
        if (denomX > 1e-5) bestMV.x += clamp((cL - cR) / denomX, -1.0, 1.0) * h;
        if (denomY > 1e-5) bestMV.y += clamp((cU - cD) / denomY, -1.0, 1.0) * h;
    }

    OutFlowConf[dtid.xy] = float4(bestMV.x, bestMV.y, saturate(exp(-bestSad * 7.5)), 0.0);
}
)QFG_HLSL";
const char* kEmbSmooth = R"QFG_HLSL(
// QFG — Frame Generation | Edge-Preserving 3x3 Vector Median + Divergence Occlusion Classifier (CS 5.0)
Texture2D<float4> InFlowConf  : register(t0);
RWTexture2D<float4> OutFlowConf : register(u0);

cbuffer SmoothParams : register(b0) { uint Width; uint Height; uint Pad0; uint Pad1; };

float Median9(float v[9]) {
    [unroll] for (int i = 1; i < 9; ++i) {
        float key = v[i]; int j = i - 1;
        while (j >= 0 && v[j] > key) { v[j + 1] = v[j]; --j; }
        v[j + 1] = key;
    }
    return v[4];
}

[numthreads(8, 8, 1)]
void main(uint3 dtid : SV_DispatchThreadID) {
    if (dtid.x >= Width || dtid.y >= Height) return;
    int2 p = int2(dtid.xy), maxP = int2(int(Width) - 1, int(Height) - 1);
    float4 center = InFlowConf.Load(int3(p, 0));
    float xs[9], ys[9]; float confSum = 0.0; int k = 0;
    [unroll] for (int dy = -1; dy <= 1; ++dy) [unroll] for (int dx = -1; dx <= 1; ++dx) {
        float4 s = InFlowConf.Load(int3(clamp(p + int2(dx, dy), int2(0, 0), maxP), 0));
        xs[k] = s.x; ys[k] = s.y; confSum += s.z; ++k;
    }
    float2 medMV = float2(Median9(xs), Median9(ys));
    float finalConf = saturate(min(center.z, confSum / 9.0) * exp(-length(center.xy - medMV) * 0.25));
    float div = 0.5 * ((xs[5] - xs[3]) + (ys[7] - ys[1]));
    float occFlag = (div < -0.75) ? 1.0 : ((div > 0.75) ? 2.0 : 0.0);
    OutFlowConf[dtid.xy] = float4(medMV.x, medMV.y, finalConf, occFlag);
}
)QFG_HLSL";
const char* kEmbInterp = R"QFG_HLSL(
// QFG — Frame Generation | 2-Tap Midpoint-Advected Synthesis + Full-Res HUD Protection + RGB Ghost Guard (CS 5.0)
Texture2D<float4> PrevFrame    : register(t0);
Texture2D<float4> CurrFrame    : register(t1);
Texture2D<float4> FlowConfTex  : register(t2);
Texture2D<float2> SceneStatTex : register(t3);
SamplerState LinearClamp       : register(s0);
RWTexture2D<float4> OutFrame   : register(u0);

cbuffer InterpParams : register(b0) {
    uint Width; uint Height; float Alpha; float ConfidenceThreshold;
    uint ForceSceneCut; uint PreserveStaticUI; float FlowScale; float Pad0;
};

float Luma(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }

[numthreads(8, 8, 1)]
void main(uint3 dtid : SV_DispatchThreadID) {
    if (dtid.x >= Width || dtid.y >= Height) return;
    int2 p = int2(dtid.xy), maxP = int2(int(Width) - 1, int(Height) - 1);
    float2 invSize = float2(1.0 / float(Width), 1.0 / float(Height));
    float2 uv = (float2(dtid.xy) + 0.5) * invSize;

    float3 origPrev = PrevFrame.Load(int3(p, 0)).rgb;
    float3 origCurr = CurrFrame.Load(int3(p, 0)).rgb;
    float3 nearestOrig = (Alpha < 0.5) ? origPrev : origCurr;

    float2 sceneStat = SceneStatTex.Load(int3(0, 0, 0));
    if (ForceSceneCut != 0 || sceneStat.y > 0.5) { OutFrame[dtid.xy] = float4(saturate(nearestOrig), 1.0); return; }

    if (PreserveStaticUI != 0) {
        float directDiff = max(abs(origPrev.r - origCurr.r), max(abs(origPrev.g - origCurr.g), abs(origPrev.b - origCurr.b)));
        if (directDiff < 0.014) {
            float lL = Luma(PrevFrame.Load(int3(clamp(p + int2(-1, 0), int2(0, 0), maxP), 0)).rgb);
            float lR = Luma(PrevFrame.Load(int3(clamp(p + int2( 1, 0), int2(0, 0), maxP), 0)).rgb);
            float lU = Luma(PrevFrame.Load(int3(clamp(p + int2( 0,-1), int2(0, 0), maxP), 0)).rgb);
            float lD = Luma(PrevFrame.Load(int3(clamp(p + int2( 0, 1), int2(0, 0), maxP), 0)).rgb);
            if ((abs(lR - lL) + abs(lD - lU)) > 0.22) { OutFrame[dtid.xy] = float4(saturate(nearestOrig), 1.0); return; }
        }
    }

    float scale = max(1.0, FlowScale);
    float4 fc0 = FlowConfTex.SampleLevel(LinearClamp, uv, 0);
    float2 uvMid = uv;
    if (abs(Alpha - 0.5) > 0.02) {
        float2 v0 = fc0.xy * scale;
        uvMid = saturate(uv + (0.5 - Alpha) * v0 * invSize);
        float2 v1 = FlowConfTex.SampleLevel(LinearClamp, uvMid, 0).xy * scale;
        uvMid = saturate(uv + (0.5 - Alpha) * v1 * invSize);
    }
    float4 fc = FlowConfTex.SampleLevel(LinearClamp, uvMid, 0);
    float2 mv = fc.xy * scale; float conf = fc.z; float occ = fc.w;

    float2 pPrev = float2(dtid.xy) - Alpha * mv;
    float2 pCurr = float2(dtid.xy) + (1.0 - Alpha) * mv;
    bool prevOob = (pPrev.x < 0.0 || pPrev.x > float(Width - 1) || pPrev.y < 0.0 || pPrev.y > float(Height - 1));
    bool currOob = (pCurr.x < 0.0 || pCurr.x > float(Width - 1) || pCurr.y < 0.0 || pCurr.y > float(Height - 1));

    float3 cPrev = PrevFrame.SampleLevel(LinearClamp, saturate((pPrev + 0.5) * invSize), 0).rgb;
    float3 cCurr = CurrFrame.SampleLevel(LinearClamp, saturate((pCurr + 0.5) * invSize), 0).rgb;

    float wCurr = Alpha;
    if (prevOob && !currOob) wCurr = 1.0;
    else if (currOob && !prevOob) wCurr = 0.0;
    else if (occ > 0.5 && occ < 1.5) wCurr = Alpha * 0.15;
    else if (occ >= 1.5 && occ < 2.5) wCurr = 1.0 - (1.0 - Alpha) * 0.15;

    float rgbErr = length(cPrev - cCurr);
    float ghostConf = saturate(exp(-rgbErr * 3.8));
    float effConf = (prevOob != currOob) ? conf : min(conf, ghostConf);

    float3 warped = lerp(cPrev, cCurr, wCurr);
    if (effConf < ConfidenceThreshold) {
        float blend = saturate(effConf / max(0.01, ConfidenceThreshold));
        float3 singleFallback = (occ > 0.5 && occ < 1.5) ? cPrev : ((occ >= 1.5 && occ < 2.5) ? cCurr : nearestOrig);
        warped = lerp(singleFallback, warped, blend);
    }
    OutFrame[dtid.xy] = float4(saturate(warped), 1.0);
}
)QFG_HLSL";
const char* kEmbEnhance = R"QFG_HLSL(
Texture2D<float4> InputFrame  : register(t0);
RWTexture2D<float4> OutputFrame : register(u0);
cbuffer EnhanceParams : register(b0) { uint Width; uint Height; float Sharpness; uint EdgePreserve; };
[numthreads(8, 8, 1)]
void main(uint3 dtid : SV_DispatchThreadID) {
    if (dtid.x >= Width || dtid.y >= Height) return;
    int2 p = int2(dtid.xy); int2 maxP = int2(int(Width) - 1, int(Height) - 1);
    float3 e = InputFrame.Load(int3(p, 0)).rgb;
    if (Sharpness <= 0.001) { OutputFrame[dtid.xy] = float4(e, 1.0); return; }
    float3 b = InputFrame.Load(int3(clamp(p + int2(0, -1), int2(0, 0), maxP), 0)).rgb;
    float3 d = InputFrame.Load(int3(clamp(p + int2(-1, 0), int2(0, 0), maxP), 0)).rgb;
    float3 f = InputFrame.Load(int3(clamp(p + int2( 1, 0), int2(0, 0), maxP), 0)).rgb;
    float3 h = InputFrame.Load(int3(clamp(p + int2( 0, 1), int2(0, 0), maxP), 0)).rgb;
    float3 mn = min(e, min(min(b, d), min(f, h)));
    float3 mx = max(e, max(max(b, d), max(f, h)));
    float peak = -1.0 / (8.0 - 3.0 * saturate(Sharpness));
    float3 amp = sqrt(saturate(min(mn, 1.0 - mx) / max(mx, 1e-4)));
    float3 w = (EdgePreserve != 0 ? amp : float3(1.0, 1.0, 1.0)) * peak;
    float3 sharp = ((b + d + f + h) * w + e) / (1.0 + 4.0 * w);
    float3 outCol = (EdgePreserve != 0) ? clamp(sharp, max(0.0, mn - 0.03), min(1.0, mx + 0.03)) : saturate(sharp);
    OutputFrame[dtid.xy] = float4(outCol, 1.0);
}
)QFG_HLSL";

bool compile_cs(ID3D11Device* dev, const std::string& disk_path, const char* fallback_src,
                Microsoft::WRL::ComPtr<ID3D11ComputeShader>& out_cs, std::string* err) {
    std::string src;
    if (std::filesystem::exists(disk_path)) {
        std::ifstream f(disk_path); std::ostringstream ss; ss << f.rdbuf(); src = ss.str();
    } else { src = fallback_src; }
    Microsoft::WRL::ComPtr<ID3DBlob> blob, err_blob;
    HRESULT hr = D3DCompile(src.data(), src.size(), disk_path.c_str(), nullptr, nullptr,
                            "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &blob, &err_blob);
    if (FAILED(hr) || !blob) {
        std::string msg = "HLSL compile failed (" + disk_path + ")";
        if (err_blob) msg += ": " + std::string(static_cast<const char*>(err_blob->GetBufferPointer()), err_blob->GetBufferSize());
        QFG_LOG_ERROR("Shaders", msg);
        if (err) *err = msg;
        return false;
    }
    return SUCCEEDED(dev->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, &out_cs));
}
} // namespace
#endif

bool D3D11ComputeBackend::initialize(uint32_t adapter_index, std::string* error_out) {
    shutdown(); adapter_index_ = adapter_index;
#ifdef _WIN32
    const auto hw = HardwareDetector::detect();
    if (hw.gpus.empty()) { if (error_out) *error_out = "No DXGI hardware GPUs found."; return false; }
    adapter_info_ = hw.gpus[(adapter_index < hw.gpus.size()) ? adapter_index : 0];
    Microsoft::WRL::ComPtr<IDXGIFactory1> factory; Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))) || FAILED(factory->EnumAdapters1(adapter_info_.index, &adapter))) {
        if (error_out) *error_out = "Failed enumerating selected DXGI adapter."; return false;
    }
    D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 }; D3D_FEATURE_LEVEL fl_out{};
    if (FAILED(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 fls, 2, D3D11_SDK_VERSION, &device_, &fl_out, &context_)) || !device_) {
        if (error_out) *error_out = "D3D11CreateDevice failed."; return false;
    }
    Microsoft::WRL::ComPtr<ID3D10Multithread> mt;
    if (SUCCEEDED(device_.As(&mt)) && mt) { mt->SetMultithreadProtected(TRUE); QFG_LOG_INFO("GPU", "Enabled ID3D10Multithread protection on shared D3D11 device."); }
    if (!compile_shaders(error_out)) { shutdown(); return false; }

    D3D11_SAMPLER_DESC sdesc{}; sdesc.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sdesc.AddressU = sdesc.AddressV = sdesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    device_->CreateSamplerState(&sdesc, &linear_sampler_);

    D3D11_BUFFER_DESC cbdesc{}; cbdesc.ByteWidth = 64; cbdesc.Usage = D3D11_USAGE_DYNAMIC;
    cbdesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER; cbdesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    device_->CreateBuffer(&cbdesc, nullptr, &cb_params_);

    for (int i = 0; i < 2; ++i) {
        D3D11_QUERY_DESC qd{}; qd.Query = D3D11_QUERY_TIMESTAMP_DISJOINT; device_->CreateQuery(&qd, &q_disjoint_[i]);
        qd.Query = D3D11_QUERY_TIMESTAMP; device_->CreateQuery(&qd, &q_ts_start_[i]); device_->CreateQuery(&qd, &q_ts_end_[i]);
        q_pending_[i] = false;
    }
    q_slot_ = 0;

    D3D11_TEXTURE2D_DESC sd{}; sd.Width = 1; sd.Height = 1; sd.MipLevels = 1; sd.ArraySize = 1;
    sd.Format = DXGI_FORMAT_R32G32_FLOAT; sd.SampleDesc.Count = 1;
    sd.Usage = D3D11_USAGE_DEFAULT; sd.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
    device_->CreateTexture2D(&sd, nullptr, &tex_scene_stat_);
    device_->CreateShaderResourceView(tex_scene_stat_.Get(), nullptr, &srv_scene_stat_);
    device_->CreateUnorderedAccessView(tex_scene_stat_.Get(), nullptr, &uav_scene_stat_);

    initialized_ = true;
    QFG_LOG_INFO("GPU", "Initialized Direct3D 11 Decoupled Multi-Scale Compute Backend on " + adapter_info_.name);
    return true;
#else
    if (error_out) *error_out = "Direct3D 11 backend is Windows-only.";
    return false;
#endif
}

#ifdef _WIN32
bool D3D11ComputeBackend::compile_shaders(std::string* error_out) {
    return compile_cs(device_.Get(), "shaders/luma_extract.hlsl",      kEmbLuma,       cs_luma_,        error_out) &&
           compile_cs(device_.Get(), "shaders/downsample_luma.hlsl",   kEmbDownsample, cs_downsample_,  error_out) &&
           compile_cs(device_.Get(), "shaders/scene_diff.hlsl",        kEmbSceneDiff,  cs_scene_diff_,  error_out) &&
           compile_cs(device_.Get(), "shaders/optical_flow.hlsl",      kEmbFlow,       cs_flow_,        error_out) &&
           compile_cs(device_.Get(), "shaders/flow_smooth.hlsl",       kEmbSmooth,     cs_flow_smooth_, error_out) &&
           compile_cs(device_.Get(), "shaders/frame_interpolate.hlsl", kEmbInterp,     cs_interp_,      error_out) &&
           compile_cs(device_.Get(), "shaders/image_enhance.hlsl",     kEmbEnhance,    cs_enhance_,     error_out);
}

bool D3D11ComputeBackend::ensure_working_resources(uint32_t w, uint32_t h, DXGI_FORMAT input_fmt) {
    if (res_w_ == w && res_h_ == h && res_fmt_ == input_fmt && tex_flow_[0]) return true;
    if (input_fmt == DXGI_FORMAT_R16G16B16A16_FLOAT || input_fmt == DXGI_FORMAT_R10G10B10A2_UNORM)
        QFG_LOG_WARN("GPU", "HDR capture surface detected; disable Windows HDR for accurate SDR output colors.");
    auto mk = [&](uint32_t tw, uint32_t th, DXGI_FORMAT fmt, UINT bind,
                  Microsoft::WRL::ComPtr<ID3D11Texture2D>& tex,
                  Microsoft::WRL::ComPtr<ID3D11ShaderResourceView>* srv,
                  Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView>* uav) -> bool {
        D3D11_TEXTURE2D_DESC td{}; td.Width = tw; td.Height = th; td.MipLevels = 1; td.ArraySize = 1;
        td.Format = fmt; td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = bind;
        if (FAILED(device_->CreateTexture2D(&td, nullptr, &tex))) return false;
        if (srv && FAILED(device_->CreateShaderResourceView(tex.Get(), nullptr, srv->GetAddressOf()))) return false;
        if (uav && FAILED(device_->CreateUnorderedAccessView(tex.Get(), nullptr, uav->GetAddressOf()))) return false;
        return true;
    };
    if (!mk(w, h, input_fmt, D3D11_BIND_SHADER_RESOURCE, tex_prev_, &srv_prev_, nullptr)) return false;
    if (!mk(w, h, input_fmt, D3D11_BIND_SHADER_RESOURCE, tex_curr_, &srv_curr_, nullptr)) return false;
    if (!mk(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, tex_interp_, &srv_interp_, &uav_interp_)) return false;
    if (!mk(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, tex_enhanced_, &srv_enhanced_, &uav_enhanced_)) return false;
    if (!mk(w, h, DXGI_FORMAT_R8G8B8A8_UNORM, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, tex_native_enh_, &srv_native_enh_, &uav_native_enh_)) return false;

    pyr_plan_ = GpuDispatchPlanner::build_pyramid_plan(w, h, kMaxPyramid, 8);
    for (size_t i = 0; i < pyr_plan_.size(); ++i) {
        const uint32_t lw = pyr_plan_[i].width, lh = pyr_plan_[i].height;
        if (!mk(lw, lh, DXGI_FORMAT_R16_FLOAT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, tex_luma_prev_[i], &srv_luma_prev_[i], &uav_luma_prev_[i])) return false;
        if (!mk(lw, lh, DXGI_FORMAT_R16_FLOAT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, tex_luma_curr_[i], &srv_luma_curr_[i], &uav_luma_curr_[i])) return false;
        if (!mk(lw, lh, DXGI_FORMAT_R16G16B16A16_FLOAT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, tex_flow_[i], &srv_flow_[i], &uav_flow_[i])) return false;
        if (!mk(lw, lh, DXGI_FORMAT_R16G16B16A16_FLOAT, D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS, tex_flow_smooth_[i], &srv_flow_smooth_[i], &uav_flow_smooth_[i])) return false;
    }
    D3D11_TEXTURE2D_DESC rbd{}; rbd.Width = w; rbd.Height = h; rbd.MipLevels = 1; rbd.ArraySize = 1;
    rbd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; rbd.SampleDesc.Count = 1; rbd.Usage = D3D11_USAGE_STAGING; rbd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device_->CreateTexture2D(&rbd, nullptr, &tex_readback_))) return false;
    res_w_ = w; res_h_ = h; res_fmt_ = input_fmt;
    return true;
}

bool D3D11ComputeBackend::prepare_motion_field_gpu(ID3D11Texture2D* prev_tex, ID3D11Texture2D* curr_tex,
                                                   const FrameGenConfig& fg_cfg, double& gpu_ms_out) {
    gpu_ms_out = last_gpu_ms_;
    if (!initialized_ || !prev_tex || !curr_tex) return false;
    const auto cpu_t0 = std::chrono::steady_clock::now();
    D3D11_TEXTURE2D_DESC td{}; curr_tex->GetDesc(&td);
    if (!ensure_working_resources(td.Width, td.Height, td.Format)) return false;

    const int prev_slot = 1 - q_slot_;
    if (q_pending_[prev_slot]) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disj{};
        if (context_->GetData(q_disjoint_[prev_slot].Get(), &disj, sizeof(disj), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK) {
            uint64_t ts0 = 0, ts1 = 0;
            if (!disj.Disjoint && disj.Frequency > 0 &&
                context_->GetData(q_ts_start_[prev_slot].Get(), &ts0, sizeof(ts0), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK &&
                context_->GetData(q_ts_end_[prev_slot].Get(),   &ts1, sizeof(ts1), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK && ts1 >= ts0) {
                last_gpu_ms_ = double(ts1 - ts0) * 1000.0 / double(disj.Frequency); gpu_ms_out = last_gpu_ms_;
            }
            q_pending_[prev_slot] = false;
        }
    }

    auto upd = [&](const void* data, size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE m{};
        if (SUCCEEDED(context_->Map(cb_params_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { std::memcpy(m.pData, data, bytes); context_->Unmap(cb_params_.Get(), 0); }
    };
    ID3D11UnorderedAccessView* nu[1] = {nullptr}; ID3D11ShaderResourceView* ns[4] = {nullptr, nullptr, nullptr, nullptr};

    const bool record_ts = !q_pending_[q_slot_];
    if (record_ts) { context_->Begin(q_disjoint_[q_slot_].Get()); context_->End(q_ts_start_[q_slot_].Get()); }

    context_->CopyResource(tex_prev_.Get(), prev_tex); context_->CopyResource(tex_curr_.Get(), curr_tex);

    const auto& L0 = pyr_plan_[0];
    CBLuma cbl{L0.width, L0.height, 0, 0}; upd(&cbl, sizeof(cbl));
    context_->CSSetConstantBuffers(0, 1, cb_params_.GetAddressOf()); context_->CSSetShader(cs_luma_.Get(), nullptr, 0);
    context_->CSSetShaderResources(0, 1, srv_prev_.GetAddressOf()); context_->CSSetUnorderedAccessViews(0, 1, uav_luma_prev_[0].GetAddressOf(), nullptr); context_->Dispatch(L0.groups_x, L0.groups_y, 1);
    context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr);
    context_->CSSetShaderResources(0, 1, srv_curr_.GetAddressOf()); context_->CSSetUnorderedAccessViews(0, 1, uav_luma_curr_[0].GetAddressOf(), nullptr); context_->Dispatch(L0.groups_x, L0.groups_y, 1);
    context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 4, ns);

    context_->CSSetShader(cs_downsample_.Get(), nullptr, 0);
    for (size_t i = 1; i < pyr_plan_.size(); ++i) {
        CBDownsample cbd{pyr_plan_[i-1].width, pyr_plan_[i-1].height, pyr_plan_[i].width, pyr_plan_[i].height}; upd(&cbd, sizeof(cbd));
        context_->CSSetShaderResources(0, 1, srv_luma_prev_[i-1].GetAddressOf()); context_->CSSetUnorderedAccessViews(0, 1, uav_luma_prev_[i].GetAddressOf(), nullptr); context_->Dispatch(pyr_plan_[i].groups_x, pyr_plan_[i].groups_y, 1);
        context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr);
        context_->CSSetShaderResources(0, 1, srv_luma_curr_[i-1].GetAddressOf()); context_->CSSetUnorderedAccessViews(0, 1, uav_luma_curr_[i].GetAddressOf(), nullptr); context_->Dispatch(pyr_plan_[i].groups_x, pyr_plan_[i].groups_y, 1);
        context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 4, ns);
    }

    const size_t coarsest = pyr_plan_.size() - 1;
    CBSceneDiff cbs{pyr_plan_[coarsest].width, pyr_plan_[coarsest].height, fg_cfg.scene_cut_threshold, 0u}; upd(&cbs, sizeof(cbs));
    ID3D11ShaderResourceView* sdsrvs[2] = {srv_luma_prev_[coarsest].Get(), srv_luma_curr_[coarsest].Get()};
    context_->CSSetShader(cs_scene_diff_.Get(), nullptr, 0); context_->CSSetShaderResources(0, 2, sdsrvs);
    context_->CSSetUnorderedAccessViews(0, 1, uav_scene_stat_.GetAddressOf(), nullptr); context_->Dispatch(1, 1, 1);
    context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 4, ns);

    finest_flow_lvl_ = (L0.width >= 960 && pyr_plan_.size() >= 3) ? 1 : 0;
    active_flow_scale_ = static_cast<float>(1 << finest_flow_lvl_);

    context_->CSSetSamplers(0, 1, linear_sampler_.GetAddressOf());
    for (int lvl = static_cast<int>(coarsest); lvl >= finest_flow_lvl_; --lvl) {
        const bool is_coarsest = (lvl == static_cast<int>(coarsest));
        const bool is_finest   = (lvl == finest_flow_lvl_);
        const int sr = is_coarsest ? 4 : (is_finest ? 1 : 2);
        const int br = (fg_cfg.latency_mode == LatencyMode::Quality && !is_finest) ? 2 : 1;
        CBFlow cbf{pyr_plan_[lvl].width, pyr_plan_[lvl].height, sr, br, fg_cfg.preserve_static_ui ? 1u : 0u, 0.5f,
                   is_coarsest ? 0u : 1u, is_coarsest ? 0u : pyr_plan_[lvl+1].width, is_coarsest ? 0u : pyr_plan_[lvl+1].height, 1.0f, 1u, 0.f};
        upd(&cbf, sizeof(cbf));
        ID3D11ShaderResourceView* fsrvs[3] = {srv_luma_prev_[lvl].Get(), srv_luma_curr_[lvl].Get(), is_coarsest ? nullptr : srv_flow_smooth_[lvl+1].Get()};
        context_->CSSetShader(cs_flow_.Get(), nullptr, 0); context_->CSSetShaderResources(0, 3, fsrvs);
        context_->CSSetUnorderedAccessViews(0, 1, uav_flow_[lvl].GetAddressOf(), nullptr); context_->Dispatch(pyr_plan_[lvl].groups_x, pyr_plan_[lvl].groups_y, 1);
        context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 4, ns);

        CBSmooth cbsm{pyr_plan_[lvl].width, pyr_plan_[lvl].height, 0, 0}; upd(&cbsm, sizeof(cbsm));
        context_->CSSetShader(cs_flow_smooth_.Get(), nullptr, 0); context_->CSSetShaderResources(0, 1, srv_flow_[lvl].GetAddressOf());
        context_->CSSetUnorderedAccessViews(0, 1, uav_flow_smooth_[lvl].GetAddressOf(), nullptr); context_->Dispatch(pyr_plan_[lvl].groups_x, pyr_plan_[lvl].groups_y, 1);
        context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 4, ns);
    }

    if (record_ts) { context_->End(q_ts_end_[q_slot_].Get()); context_->End(q_disjoint_[q_slot_].Get()); q_pending_[q_slot_] = true; q_slot_ = 1 - q_slot_; }
    if (gpu_ms_out <= 0.0) gpu_ms_out = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - cpu_t0).count();
    return true;
}

bool D3D11ComputeBackend::synthesize_intermediate_gpu(float alpha, const FrameGenConfig& fg_cfg, const EnhancementConfig& enh_cfg,
                                                      ID3D11ShaderResourceView** out_generated_srv, double& gpu_ms_out) {
    if (!initialized_ || pyr_plan_.empty()) return false;
    const auto t0 = std::chrono::steady_clock::now();
    auto upd = [&](const void* data, size_t bytes) {
        D3D11_MAPPED_SUBRESOURCE m{};
        if (SUCCEEDED(context_->Map(cb_params_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { std::memcpy(m.pData, data, bytes); context_->Unmap(cb_params_.Get(), 0); }
    };
    ID3D11UnorderedAccessView* nu[1] = {nullptr}; ID3D11ShaderResourceView* ns[4] = {nullptr, nullptr, nullptr, nullptr};
    const auto& L0 = pyr_plan_[0];

    CBInterp cbi{L0.width, L0.height, alpha, fg_cfg.confidence_threshold, 0u, fg_cfg.preserve_static_ui ? 1u : 0u, active_flow_scale_, 0.f}; upd(&cbi, sizeof(cbi));
    ID3D11ShaderResourceView* isrvs[4] = {srv_prev_.Get(), srv_curr_.Get(), srv_flow_smooth_[finest_flow_lvl_].Get(), srv_scene_stat_.Get()};
    context_->CSSetConstantBuffers(0, 1, cb_params_.GetAddressOf()); context_->CSSetShader(cs_interp_.Get(), nullptr, 0);
    context_->CSSetSamplers(0, 1, linear_sampler_.GetAddressOf()); context_->CSSetShaderResources(0, 4, isrvs);
    context_->CSSetUnorderedAccessViews(0, 1, uav_interp_.GetAddressOf(), nullptr); context_->Dispatch(L0.groups_x, L0.groups_y, 1);
    context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 4, ns);

    CBEnhance cbe{L0.width, L0.height, enh_cfg.enable_sharpening ? enh_cfg.sharpening_amount : 0.0f, enh_cfg.enable_edge_preserve ? 1u : 0u}; upd(&cbe, sizeof(cbe));
    context_->CSSetShader(cs_enhance_.Get(), nullptr, 0); context_->CSSetShaderResources(0, 1, srv_interp_.GetAddressOf());
    context_->CSSetUnorderedAccessViews(0, 1, uav_enhanced_.GetAddressOf(), nullptr); context_->Dispatch(L0.groups_x, L0.groups_y, 1);
    context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 4, ns);

    gpu_ms_out = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (out_generated_srv) *out_generated_srv = srv_enhanced_.Get();
    return true;
}

bool D3D11ComputeBackend::enhance_native_gpu_texture(ID3D11Texture2D* native_tex, const EnhancementConfig& enh_cfg,
                                                     ID3D11ShaderResourceView** out_native_srv) {
    if (!initialized_ || !native_tex) return false;
    D3D11_TEXTURE2D_DESC td{}; native_tex->GetDesc(&td);
    if (!ensure_working_resources(td.Width, td.Height, td.Format)) return false;
    context_->CopyResource(tex_curr_.Get(), native_tex);
    CBEnhance cbe{td.Width, td.Height, enh_cfg.enable_sharpening ? enh_cfg.sharpening_amount : 0.0f, enh_cfg.enable_edge_preserve ? 1u : 0u};
    D3D11_MAPPED_SUBRESOURCE m{};
    if (SUCCEEDED(context_->Map(cb_params_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &m))) { std::memcpy(m.pData, &cbe, sizeof(cbe)); context_->Unmap(cb_params_.Get(), 0); }
    ID3D11UnorderedAccessView* nu[1] = {nullptr}; ID3D11ShaderResourceView* ns[1] = {nullptr};
    context_->CSSetConstantBuffers(0, 1, cb_params_.GetAddressOf()); context_->CSSetShader(cs_enhance_.Get(), nullptr, 0);
    context_->CSSetShaderResources(0, 1, srv_curr_.GetAddressOf()); context_->CSSetUnorderedAccessViews(0, 1, uav_native_enh_.GetAddressOf(), nullptr);
    context_->Dispatch(GpuDispatchPlanner::ceil_div(td.Width, 8), GpuDispatchPlanner::ceil_div(td.Height, 8), 1);
    context_->CSSetUnorderedAccessViews(0, 1, nu, nullptr); context_->CSSetShaderResources(0, 1, ns);
    if (out_native_srv) *out_native_srv = srv_native_enh_.Get();
    return true;
}
#endif

bool D3D11ComputeBackend::handle_device_lost(std::string* error_out) {
    QFG_LOG_WARN("GPU", "Attempting D3D11 device-loss recovery...");
    shutdown(); return initialize(adapter_index_, error_out);
}

void D3D11ComputeBackend::shutdown() {
#ifdef _WIN32
    for (int i = 0; i < 2; ++i) { q_ts_end_[i].Reset(); q_ts_start_[i].Reset(); q_disjoint_[i].Reset(); q_pending_[i] = false; }
    uav_scene_stat_.Reset(); srv_scene_stat_.Reset(); tex_scene_stat_.Reset(); tex_readback_.Reset();
    uav_native_enh_.Reset(); srv_native_enh_.Reset(); tex_native_enh_.Reset();
    uav_enhanced_.Reset(); srv_enhanced_.Reset(); tex_enhanced_.Reset();
    uav_interp_.Reset(); srv_interp_.Reset(); tex_interp_.Reset();
    for (int i = 0; i < kMaxPyramid; ++i) {
        uav_flow_smooth_[i].Reset(); srv_flow_smooth_[i].Reset(); tex_flow_smooth_[i].Reset();
        uav_flow_[i].Reset(); srv_flow_[i].Reset(); tex_flow_[i].Reset();
        uav_luma_curr_[i].Reset(); srv_luma_curr_[i].Reset(); tex_luma_curr_[i].Reset();
        uav_luma_prev_[i].Reset(); srv_luma_prev_[i].Reset(); tex_luma_prev_[i].Reset();
    }
    srv_curr_.Reset(); tex_curr_.Reset(); srv_prev_.Reset(); tex_prev_.Reset();
    cb_params_.Reset(); linear_sampler_.Reset();
    cs_enhance_.Reset(); cs_interp_.Reset(); cs_flow_smooth_.Reset(); cs_flow_.Reset(); cs_scene_diff_.Reset(); cs_downsample_.Reset(); cs_luma_.Reset();
    context_.Reset(); device_.Reset(); res_w_ = res_h_ = 0; res_fmt_ = DXGI_FORMAT_UNKNOWN;
#endif
    last_gpu_ms_ = 0.0; initialized_ = false;
}

bool D3D11ComputeBackend::process_frame_pair_rgba(const FrameRGBA& prev, const FrameRGBA& curr,
                                                  const FrameGenConfig& fg_cfg, const EnhancementConfig& enh_cfg,
                                                  std::vector<FrameRGBA>& generated_out,
                                                  double& gpu_processing_ms_out, bool& scene_cut_out) {
    generated_out.clear(); gpu_processing_ms_out = 0.0; scene_cut_out = false;
#ifdef _WIN32
    if (!initialized_ || !prev.valid() || !curr.valid() || prev.width != curr.width || prev.height != curr.height) return false;
    if (!ensure_working_resources(curr.width, curr.height, DXGI_FORMAT_R8G8B8A8_UNORM)) return false;
    context_->UpdateSubresource(tex_prev_.Get(), 0, nullptr, prev.pixels.data(), curr.width * 4, 0);
    context_->UpdateSubresource(tex_curr_.Get(), 0, nullptr, curr.pixels.data(), curr.width * 4, 0);
    double flow_ms = 0.0;
    if (!prepare_motion_field_gpu(tex_prev_.Get(), tex_curr_.Get(), fg_cfg, flow_ms)) return false;
    gpu_processing_ms_out += flow_ms;
    const int mult = static_cast<int>(fg_cfg.ratio);
    for (int k = 1; k < mult; ++k) {
        const float alpha = float(k) / float(mult);
        ID3D11ShaderResourceView* out_srv = nullptr; double synth_ms = 0.0;
        if (!synthesize_intermediate_gpu(alpha, fg_cfg, enh_cfg, &out_srv, synth_ms)) return false;
        gpu_processing_ms_out += synth_ms;
        context_->CopyResource(tex_readback_.Get(), tex_enhanced_.Get());
        D3D11_MAPPED_SUBRESOURCE m{};
        if (SUCCEEDED(context_->Map(tex_readback_.Get(), 0, D3D11_MAP_READ, 0, &m))) {
            FrameRGBA gen = FrameRGBA::create(curr.width, curr.height, curr.frame_index,
                prev.timestamp_us + int64_t((curr.timestamp_us - prev.timestamp_us) * alpha));
            gen.origin = FrameOrigin::Generated;
            const auto* src = static_cast<const uint8_t*>(m.pData);
            for (uint32_t y = 0; y < curr.height; ++y)
                std::memcpy(&gen.pixels[size_t(y) * curr.width * 4], src + y * m.RowPitch, curr.width * 4);
            context_->Unmap(tex_readback_.Get(), 0);
            generated_out.push_back(std::move(gen));
        }
    }
    return true;
#else
    (void)prev; (void)curr; (void)fg_cfg; (void)enh_cfg; return false;
#endif
}
} // namespace qfg
