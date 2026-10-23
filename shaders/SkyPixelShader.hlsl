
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
    // The whole palette is driven from the CPU: zenith and horizon shift from
    // noon blue through sunset copper to a deep moonlit navy.
    float3 zenith  = float3(skyColor.r * 0.22, skyColor.g * 0.52, skyColor.b * 1.18);
    float3 horizon = float3(skyColor.r * 0.95, skyColor.g * 1.30, skyColor.b * 1.55) +
                     sunColor * 0.20;
    float3 col = lerp(zenith, horizon, pow(1.0 - up, 3.0));
    col = lerp(col, horizon * 0.92, saturate(-dir.y * 4.0));

    float sunDot = saturate(dot(dir, sunDir));
    col += sunColor * pow(sunDot, 900.0) * 3.2;  // sun disc
    col += sunColor * pow(sunDot, 18.0) * 0.22;  // tight glow
    col += sunColor * pow(sunDot, 4.0)  * 0.05;  // atmospheric haze

    // ---- Night sky -------------------------------------------------------
    // At night sunDir/sunColor are the moon (see BeginFrame), so the main disc
    // above already draws it.  Only the stars are added here.
    float night = saturate(padding2.x);

    // Sparse, gently twinkling stars.  The grid hash keeps them stable as the
    // camera turns, and the horizon fade stops them from swimming in fog.
    float3 starCell = floor(dir * 260.0);
    float starHash = frac(sin(dot(starCell, float3(12.9898, 78.233, 37.719))) * 43758.5453);
    float star = smoothstep(0.9974, 0.9994, starHash) * night * saturate(dir.y * 3.0);
    float twinkle = 0.78 + 0.22 * sin(time * 3.0 + starHash * 60.0);
    // Stars fade behind cloud cover.
    float3 cloudCol = float3(0.0, 0.0, 0.0);
    float cloud = 0.0;
    if (dir.y > 0.01) {
        float2 cp = dir.xz / max(dir.y, 0.06);
        cp = cp * 1.35 + float2(time * 0.004, time * 0.002);
        float n = 0.0;
        float amp = 0.55;
        for (int o = 0; o < 3; ++o) {
            float2 ii = floor(cp);
            float2 ff = frac(cp);
            ff = ff * ff * (3.0 - 2.0 * ff);
            float a = frac(sin(dot(ii, float2(127.1, 311.7))) * 43758.5453);
            float b = frac(sin(dot(ii + float2(1,0), float2(127.1, 311.7))) * 43758.5453);
            float c = frac(sin(dot(ii + float2(0,1), float2(127.1, 311.7))) * 43758.5453);
            float d = frac(sin(dot(ii + float2(1,1), float2(127.1, 311.7))) * 43758.5453);
            n += amp * lerp(lerp(a, b, ff.x), lerp(c, d, ff.x), ff.y);
            cp *= 2.03;
            amp *= 0.5;
        }
        n = floor(n * 6.0) / 6.0;
        cloud = smoothstep(0.50, 0.520, n) * smoothstep(0.04, 0.20, dir.y);
        float cloudT = smoothstep(0.50, 0.64, n);
        float3 litCloud = lerp(float3(0.58, 0.69, 0.86), float3(1.00, 1.00, 1.00), cloudT);
        litCloud = lerp(litCloud, litCloud + sunColor * 0.10, 0.5);
        litCloud *= (1.0 - night * 0.82);
        cloudCol = litCloud;
    }
    col = lerp(col, cloudCol, cloud * 0.86);
    col += float3(0.82, 0.88, 1.00) * star * twinkle * 0.95 * (1.0 - cloud);

    return float4(ACESFilm(col * 0.95), 1.0);
}
