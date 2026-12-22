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
