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
