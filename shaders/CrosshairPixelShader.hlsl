
struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};
float4 main(VSOut input) : SV_TARGET {
    // Cube World's small white crosshair with a dark rim.  The fullscreen
    // triangle is discarded everywhere except the two tiny arms.
    float2 p = input.uv - 0.5;
    p.x *= 1.7778;                    // 16:9 pixel-square correction
    float2 a = abs(p);
    bool core = (a.y < 0.0012 && a.x < 0.0090) ||
                (a.x < 0.0012 && a.y < 0.0090);
    bool rim  = (a.y < 0.0021 && a.x < 0.0100) ||
                (a.x < 0.0021 && a.y < 0.0100);
    if (core) return float4(1.0, 1.0, 1.0, 1.0);
    if (rim)  return float4(0.04, 0.05, 0.06, 1.0);
    discard;
    return float4(0, 0, 0, 0);
}
