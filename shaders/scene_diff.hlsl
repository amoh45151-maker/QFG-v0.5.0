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
