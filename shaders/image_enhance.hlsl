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
