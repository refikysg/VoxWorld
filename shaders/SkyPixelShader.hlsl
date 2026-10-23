cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
    float4x4 invViewProj;
    float3   cameraPos;
    float    time;
    float3   sunDir;
    float    fogStart;
    float3   sunColor;
    float    fogEnd;
    float3   skyColor;
    float    ambientStrength;
    float3   groundColor;
    float    padding;
    float4   fogColor;
    float4   lightPos[20];
    float4   lightColor[20];
    int      lightCount;
    float3   padding2;
};
struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float3 ACESFilm(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float4 main(VSOut input) : SV_TARGET {
    float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
    float4 world = mul(float4(ndc, 1.0, 1.0), invViewProj);
    world.xyz /= world.w;
    float3 dir = normalize(world.xyz - cameraPos);

    float up = saturate(dir.y);
    float3 zenith  = float3(0.14, 0.35, 0.70);
    float3 horizon = float3(0.62, 0.78, 0.92);
    float3 col = lerp(zenith, horizon, pow(1.0 - up, 3.0));
    col = lerp(col, horizon * 0.94, saturate(-dir.y * 4.0));

    float sunDot = saturate(dot(dir, sunDir));
    col += sunColor * pow(sunDot, 900.0) * 3.2;  // sun disc
    col += sunColor * pow(sunDot, 18.0) * 0.22;  // tight glow
    col += sunColor * pow(sunDot, 4.0)  * 0.05;  // atmospheric haze

    return float4(ACESFilm(col * 0.95), 1.0);
}
