// Shader sources for the voxel renderer.
//
// Extracted from Renderer.cpp so that HLSL and C++ are edited separately.
// These are compiled at runtime with D3DCompile; there are no .hlsl files
// on disk, so the executable stays self-contained.
#pragma once

namespace Shaders {

inline constexpr const char* kWorldVS = R"HLSL(
struct VSInput {
    float3 pos        : POSITION;
    float3 normal     : NORMAL;
    float3 color      : COLOR;
    float  ao         : TEXCOORD1;
    float  lightSky   : TEXCOORD2;
    float  lightBlock : TEXCOORD3;
    float  material   : TEXCOORD4;
    float  texId      : TEXCOORD5;
    float2 uv         : TEXCOORD6;
};
struct PSInput {
    float4 pos        : SV_POSITION;
    float3 normal     : NORMAL;
    float3 color      : COLOR;
    float3 worldPos   : TEXCOORD0;
    float  ao         : TEXCOORD1;
    float  lightSky   : TEXCOORD2;
    float  lightBlock : TEXCOORD3;
    float  material   : TEXCOORD4;
    float  texId      : TEXCOORD5;
    float2 uv         : TEXCOORD6;
};
cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
};
PSInput main(VSInput input) {
    PSInput output;
    output.worldPos = input.pos;
    output.pos      = mul(float4(input.pos, 1.0), viewProj);
    output.normal   = input.normal;
    output.color    = input.color;
    output.ao       = input.ao;
    output.lightSky = input.lightSky;
    output.lightBlock = input.lightBlock;
    output.material = input.material;
    output.texId    = input.texId;
    output.uv       = input.uv;
    return output;
}
)HLSL";

inline constexpr const char* kWorldPS = R"HLSL(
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
    float    padding;
    float4   fogColor;
    // x = night, y = time of day, z = twilight, w = skylight scale.
    float4   padding2;
    // xyz = block-light colour of the active preset.
    float4   padding3;
    // ---- Art preset (see Presets.h) ---------------------------------------
    // x = exposure, y = saturation, z = contrast, w = AO strength
    float4   grade;
    // x = sky-light exponent, y = block-light exponent,
    // z = sky-light colour weight, w = block-light intensity
    float4   lightShader;
    // x = grass-shade lift, y = unused, z = unused, w = unused
    float4   surface;
    // x = cloud light response, y = flat-colour switch, z = unused, w = unused
    float4   extra;
};
struct PSInput {
    float4 pos        : SV_POSITION;
    float3 normal     : NORMAL;
    float3 color      : COLOR;
    float3 worldPos   : TEXCOORD0;
    float  ao         : TEXCOORD1;
    float  lightSky   : TEXCOORD2;
    float  lightBlock : TEXCOORD3;
    float  material   : TEXCOORD4;
    float  texId      : TEXCOORD5;
    float2 uv         : TEXCOORD6;
};

Texture2DArray blockTex : register(t0);
SamplerState blockSampler : register(s0);

// Narkowicz ACES approximation: keeps highlights under control and gives the
// palette a slightly cinematic richness.
float3 ACESFilm(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

// Final grade, applied AFTER tone mapping.  Saturation and an S-curve are
// driven by the active preset so each style keeps its own identity.
float3 Grade(float3 c) {
    float sat = grade.y;
    float sCurve = grade.z;

    // Saturation, applied post-tonemap because ACES compresses chroma.
    float l = dot(c, float3(0.299, 0.587, 0.114));
    c = lerp(float3(l, l, l), c, sat);

    // Gentle S-curve: a little more punch in the shadows and highlights
    // without crushing either end.
    c = saturate(c);
    float3 curved = c * c * (3.0 - 2.0 * c);
    c = lerp(c, curved, sCurve);

    // Split-tone: cool shadows, warm highlights, or the reverse.
    float lum = dot(c, float3(0.299, 0.587, 0.114));
    c *= lerp(float3(1.00, 0.99, 1.06), float3(1.12, 1.02, 0.84), lum);

    return saturate(c);
}

float3 Finish(float3 lit, float3 worldPos) {
    float dist      = length(worldPos - cameraPos);
    float fogFactor = smoothstep(fogStart, fogEnd, dist);
    // The sky shader grades its horizon with the same ACES + exposure.  Fog
    // therefore has to use that exposure too, or fully fogged terrain lands a
    // few percent darker than the sky it is supposed to disappear into.
    return Grade(ACESFilm(lerp(lit, fogColor.rgb, fogFactor) * grade.x));
}

float4 main(PSInput input) : SV_TARGET {
    float3 norm  = normalize(input.normal);

    // ---- Voxel clouds -----------------------------------------------------
    // Vertex colour.x carries the face tone (1.0 top, 0.66 sides, 0.52
    // underside) and ao carries crevice occlusion from the mesher.
    if (input.material > 2.5) {
        float tone      = input.color.x;
        float tt        = saturate((tone - 0.52) / 0.48);   // 0 underside .. 1 top
        float3 blueGrey = float3(0.60, 0.72, 0.92);
        float3 chalk    = float3(1.55, 1.56, 1.58);
        float3 cloud    = lerp(blueGrey, chalk, tt);

        float3 n = normalize(input.normal);
        cloud += sunColor * extra.x * (0.04 + 0.06 * saturate(dot(n, sunDir)));
        cloud *= input.ao;
        cloud *= (1.0 - saturate(padding2.x) * 0.74);

        // Clouds must pick up the same twilight warmth as the land, or a
        // chalk-white cloud sits in a pink sky at sunset.
        float twilightAmt = saturate(padding2.z);
        cloud = lerp(cloud, cloud * float3(1.32f, 0.82f, 0.62f), twilightAmt * 0.85f);

        // Aerial perspective.  Clouds used to be drawn with no fog at all, so
        // they stayed chalk-white and hard-edged against a hazy landscape and
        // the edge of the cloud ring was obvious.  The fade is measured
        // *horizontally* and over a long range: using 3D distance erased every
        // cloud near the horizon, because clouds sit far overhead.
        float2 dxz     = input.worldPos.xz - cameraPos.xz;
        float  dist    = length(dxz);
        // Track the ground fog so clouds soften at the same horizon as the
        // land, just over a longer range because they sit far overhead.
        float  fade    = smoothstep(fogEnd * 1.1, fogEnd * 2.4, dist);
        float3 viewDir = normalize(input.worldPos - cameraPos);
        float  sunHaze = pow(saturate(dot(viewDir, sunDir)), 6.0);
        float3 haze    = lerp(fogColor.rgb, sunColor * 0.90, sunHaze * 0.45);
        cloud = lerp(cloud, haze, fade * 0.90);

        return float4(Grade(ACESFilm(cloud * grade.x)), 1.0);
    }

    // ---- Voxel foliage ----------------------------------------------------
    // The MagicaVoxel palette is authored as *final* display colour, so the
    // authored hue is preserved and only the voxel brightness is applied.
    // Foliage is not part of the block grid: it takes the light of the air
    // cell just above its base (see Chunk::BuildFoliageMesh).
    if (input.material < -0.5) {
        float3 albedo = input.color;
        float faceShade = input.ao;

        float skyLight   = pow(saturate(input.lightSky), lightShader.x) * padding2.w;
        float blockLight = pow(saturate(input.lightBlock), lightShader.y);
        float light      = max(skyLight, blockLight * lightShader.w);

        return float4(Finish(albedo * light * faceShade, input.worldPos), 1.0);
    }

    // ---- Solid terrain ----------------------------------------------------
    // ---- Minecraft-style voxel light -------------------------------------
    // Two 0..15 channels arrive as 0..1 vertex values.  Skylight is worth less
    // at night (padding2.w) while block light is never scaled, so a torch is
    // exactly as bright at midnight as at noon.  Effective brightness is the
    // larger of the two channels.  Exponents and the block-light colour come
    // from the active preset.
    float skyLight   = pow(saturate(input.lightSky), lightShader.x) * padding2.w;
    float blockLight = pow(saturate(input.lightBlock), lightShader.y);

    // The sky channel picks up the key light's colour (warm at sunset,
    // moon-blue at night); the block channel is the preset's emitter colour
    // baked at its intensity.  Block light deliberately exceeds 1 for the
    // presets that want a torch to read as a light source, not just as
    // "slightly brighter than night".
    float3 keyTint = sunColor /
        max(dot(sunColor, float3(0.3333, 0.3333, 0.3333)), 0.001);
    float3 skyLightColor   = lerp(float3(1.0, 1.0, 1.0), saturate(keyTint),
                                  lightShader.z);
    // lightShader.w is the block-light intensity; its colour is padding3.xyz.
    float3 lightColor = max(skyLightColor * skyLight,
                            padding3.rgb * lightShader.w * blockLight);

    // Classic per-face shaping.  It multiplies the voxel light so boxes keep
    // their form even when every face has the same light level.
    float faceShade = 1.0;
    if (norm.y > 0.5) {
        faceShade = 1.00;       // sky-facing
    } else if (norm.y < -0.5) {
        faceShade = 0.50;       // underside
    } else if (abs(norm.z) > 0.5) {
        faceShade = 0.80;       // north / south
    } else {
        faceShade = 0.62;       // east / west
    }

    // Grassy terrace lips are only one block tall.  Full side shading turns
    // every riser into a dark notch when seen from above, so lift them toward
    // the top surface (texId 2 is the grass side tile).
    if (abs(input.texId - 2.0) < 0.1) {
        faceShade = max(faceShade, saturate(surface.x));
    }

    float4 tex = blockTex.Sample(blockSampler, float3(input.uv, input.texId));
    clip(tex.a - 0.45);
    // The block tiles are near-white (flat colour, see CreateTextureAtlas),
    // so this multiplier is purely an exposure trim.
    float3 albedo = input.color * tex.rgb * 0.96;
    // The palette is deliberately saturated: keep the lush greens
    // vivid instead of letting ACES and fog wash them into olive grey.
    float luma = dot(albedo, float3(0.299, 0.587, 0.114));
    albedo = lerp(float3(luma, luma, luma), albedo, 1.16);

    // AO multiplies everything: crevices read as contact shadow.  The preset
    // decides how deep the crease goes (grade.w = 0 disables it).
    float ao = lerp(1.0, input.ao, grade.w);
    float3 lit = albedo * lightColor * faceShade * ao;
    return float4(Finish(lit, input.worldPos), 1.0);
}
)HLSL";

inline constexpr const char* kCrosshairPS = R"HLSL(
struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};
float4 main(VSOut input) : SV_TARGET {
    // The small white crosshair with a dark rim.  The fullscreen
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
)HLSL";

inline constexpr const char* kUiVS = R"HLSL(
struct VSIn {
    float2 pos : POSITION;
    float2 uv  : TEXCOORD0;
};
struct PSIn {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};
PSIn main(VSIn input) {
    PSIn output;
    output.pos = float4(input.pos, 0.0, 1.0);
    output.uv  = input.uv;
    return output;
}
)HLSL";

inline constexpr const char* kUiPS = R"HLSL(
Texture2D    uiTex     : register(t0);
SamplerState uiSampler : register(s0);

struct PSIn {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float4 main(PSIn input) : SV_TARGET {
    return uiTex.Sample(uiSampler, input.uv);
}
)HLSL";

inline constexpr const char* kSkyVS = R"HLSL(
struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};
VSOut main(uint id : SV_VertexID) {
    // Fullscreen triangle.
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut output;
    output.uv  = uv;
    output.pos = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    return output;
}
)HLSL";

inline constexpr const char* kSkyPS = R"HLSL(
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
    float    padding;
    float4   fogColor;
    // x = night, y = time of day, z = twilight, w = skylight scale.
    float4   padding2;
    float4   padding3;
    // ---- Art preset (see Presets.h) ---------------------------------------
    // x = exposure, y = saturation, z = contrast, w = AO strength
    float4   grade;
    float4   lightShader;
    float4   surface;
    float4   extra;
};
struct VSOut {
    float4 pos : SV_POSITION;
    float2 uv  : TEXCOORD0;
};

float3 ACESFilm(float3 x) {
    return saturate((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14));
}

// Must match the world shader's grade exactly: the sky and the land are
// tonemapped separately, so an identical curve keeps them consistent.  The
// per-preset constants arrive in the same cbuffer, so the two can never drift.
float3 Grade(float3 c) {
    float l = dot(c, float3(0.299, 0.587, 0.114));
    c = lerp(float3(l, l, l), c, grade.y);
    c = saturate(c);
    float3 curved = c * c * (3.0 - 2.0 * c);
    c = lerp(c, curved, grade.z);
    float lum = dot(c, float3(0.299, 0.587, 0.114));
    c *= lerp(float3(1.00, 0.99, 1.06), float3(1.12, 1.02, 0.84), lum);
    return saturate(c);
}

float4 main(VSOut input) : SV_TARGET {
    float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
    float4 world = mul(float4(ndc, 1.0, 1.0), invViewProj);
    world.xyz /= world.w;
    float3 dir = normalize(world.xyz - cameraPos);

    float up = saturate(dir.y);
    // The whole palette is driven from the CPU: zenith and horizon shift from
    // noon blue through sunset copper to a deep moonlit navy.  The sky is a
    // deeper, more saturated azure than a plain horizon wash, so the
    // multipliers stay away from white.
    float3 zenith  = float3(skyColor.r * 0.20, skyColor.g * 0.46, skyColor.b * 1.10);
    float3 horizon = float3(skyColor.r * 0.86, skyColor.g * 1.08, skyColor.b * 1.28) +
                     sunColor * 0.18;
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
    // Clouds are real voxel geometry (see Renderer::BuildCloudMesh) and are
    // drawn after the sky, so the sky shader only has to handle the gradient,
    // sun/moon and stars.
    col += float3(0.82, 0.88, 1.00) * star * twinkle * 0.95;

    // Sky is graded with the same curve as the world, otherwise the ground
    // gets punchy while the sky stays pastel and the two stop matching.
    return float4(Grade(ACESFilm(col * grade.x)), 1.0);
}
)HLSL";

} // namespace Shaders
