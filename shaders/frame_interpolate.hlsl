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
