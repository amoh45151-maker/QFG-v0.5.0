// QFG — Frame Generation | Zero-Copy Fullscreen Triangle Presentation Shader (VS 5.0 / PS 5.0)
Texture2D<float4> FrameTex : register(t0);
SamplerState LinearClamp   : register(s0);

struct VSOut {
    float4 pos : SV_Position;
    float2 uv  : TEXCOORD0;
};

VSOut VSMain(uint vid : SV_VertexID) {
    VSOut o;
    float2 uv = float2((vid << 1) & 2, vid & 2);
    o.uv = uv;
    o.pos = float4(uv * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

float4 PSMain(VSOut inp) : SV_Target {
    float3 col = FrameTex.Sample(LinearClamp, inp.uv).rgb;
    return float4(col, 1.0);
}
