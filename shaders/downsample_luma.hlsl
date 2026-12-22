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
