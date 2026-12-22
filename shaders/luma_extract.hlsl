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
