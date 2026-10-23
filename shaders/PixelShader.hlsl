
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
struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
    float  material : TEXCOORD3;
    float  texId    : TEXCOORD4;
    float2 uv       : TEXCOORD5;
};

Texture2DArray blockTex : register(t0);
SamplerState blockSampler : register(s0);

float3 ACESFilm(float3 x) {
    // Narkowicz ACES approximation: keeps highlights under control and gives
    // the palette a slightly cinematic, Cube-World-ish richness.
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

float3 Finish(float3 lit, float3 worldPos) {
    float dist      = length(worldPos - cameraPos);
    float fogFactor = smoothstep(fogStart, fogEnd, dist);
    float3 viewDir  = normalize(worldPos - cameraPos);
    // padding is the underground flag: caves should not pick up a warm
    // sun-haze tint on their fog.
    float sunHaze = (padding < 0.5) ? pow(saturate(dot(viewDir, sunDir)), 6.0) : 0.0;
    float3 fogTint  = lerp(fogColor.rgb, sunColor * 0.80, sunHaze * 0.45);
    return ACESFilm(lerp(lit, fogTint, fogFactor) * 0.95);
}

float4 main(PSInput input) : SV_TARGET {
    float3 norm  = normalize(input.normal);
    float3 toEye = normalize(cameraPos - input.worldPos);

    // ---- Emissive blocks (glow crystals, lava) ---------------------------
    if (input.material > 1.5) {
        float pulse = 0.90 + 0.10 * sin(time * 2.4 + input.worldPos.x * 0.7 +
                                         input.worldPos.y * 1.3 + input.worldPos.z * 0.4);
        float3 emission = input.color * (1.35 * pulse);
        return float4(Finish(emission, input.worldPos), 1.0);
    }

    // ---- Water ------------------------------------------------------------
    if (input.material > 0.5) {
        float2 wp = input.worldPos.xz;
        // A gentle domain warp keeps the wave pattern from forming perfectly
        // straight highlight bands across large rivers and lakes.
        float2 q = wp + float2(sin(wp.y * 0.15) * 2.5, cos(wp.x * 0.13) * 2.5);
        float  sky = input.skylight;
        float  night = saturate(padding2.x);

        // Water is shaded from a constant up-facing normal.  The 1-block
        // steps between nearby water columns then blend into the surface
        // instead of catching the sky reflection as bright contour lines.
        float3 water = input.color * (0.58 + 0.34 * sky) * (1.0 - 0.62 * night);
        water += skyColor * 0.10 * (1.0 - 0.50 * night);

        float shimmer = sin(q.x * 0.90 + q.y * 1.10 + time * 1.2) * 0.5 + 0.5;
        water += float3(0.012, 0.020, 0.032) * shimmer * (1.0 - 0.6 * night);
        float wave = sin(wp.x * 0.34 + time * 0.65) * sin(wp.y * 0.41 - time * 0.48);
        water += float3(0.020, 0.045, 0.060) * wave * sky * (1.0 - 0.55 * night);

        float3 r    = reflect(-sunDir, float3(0.0, 1.0, 0.0));
        float  spec = pow(saturate(dot(r, toEye)), 90.0);
        water += sunColor * spec * 0.18 * sky * (1.0 - 0.65 * night);

        return float4(Finish(water, input.worldPos), 1.0);
    }

    // ---- Solid terrain ----------------------------------------------------
    float ndotl = max(dot(norm, sunDir), 0.0);
    float skyExposure = saturate(norm.y * 0.5 + 0.5);
    float3 ambient = lerp(groundColor, skyColor, skyExposure) * ambientStrength;

    float skylightFactor = pow(max(input.skylight, 0.0), 1.35);
    float3 directSun = sunColor * ndotl * 0.85 * skylightFactor;
    float3 ambientLit = ambient * lerp(0.18, 1.0, skylightFactor);

    // Cube World / Veloren style per-face shaping.
    float faceShade = 1.0;
    if (norm.y > 0.5) {
        faceShade = 1.00;       // sky-facing
    } else if (norm.y < -0.5) {
        faceShade = 0.50;       // underside
    } else if (abs(norm.z) > 0.5) {
        faceShade = 0.93;       // north / south
    } else {
        faceShade = 0.88;       // east / west
    }

    // A soft hemispheric fill keeps shaded cliffs readable instead of black.
    float3 fill = skyColor * (0.55 + 0.12 * saturate(norm.y)) * skylightFactor;

    // Deep caves have no sky light at all.  A faint, cool "stone glow" keeps
    // their shadows blue-grey while the warm braziers carve out the shapes.
    float3 caveAmbient = float3(0.105, 0.115, 0.135) * (1.0 - skylightFactor);
    // Underground, add a little local stone visibility so dungeon shapes and
    // brickwork remain readable away from the warm brazier pools.  Neutral
    // grey rather than blue keeps the stone from reading as underwater.
    caveAmbient *= (1.0 + padding * 0.65);

    // Ambient sky light is hemispheric: do not multiply it by the harsh
    // directional face shade, or every wall facing away from the sun turns
    // black.  Only the direct sun term gets the strong per-face shaping.
    float ambientFace = lerp(0.84, 1.0, skyExposure);
    float3 total = (ambientLit * ambientFace + directSun * faceShade) * input.ao +
                   fill * input.ao + caveAmbient * input.ao;

    // ---- Procedural point lights -----------------------------------------
    for (int i = 0; i < lightCount; ++i) {
        float3 toLight = lightPos[i].xyz - input.worldPos;
        float  dist    = length(toLight);
        float  radius  = max(lightPos[i].w, 0.001);
        float  atten   = saturate(1.0 - dist / radius);
        atten *= atten;

        float3 L   = toLight / max(dist, 0.001);
        float  ndl = saturate(dot(norm, L) * 0.78 + 0.22);
        float  flicker = 0.92 + 0.08 * sin(time * 7.0 + i * 2.1);

        total += lightColor[i].rgb * lightColor[i].a * atten * ndl * flicker * input.ao;
    }

    float4 tex = blockTex.Sample(blockSampler, float3(input.uv, input.texId));
    clip(tex.a - 0.45);
    float3 albedo = input.color * tex.rgb * 1.16;
    return float4(Finish(albedo * total, input.worldPos), 1.0);
}
