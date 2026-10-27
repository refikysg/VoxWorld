// Shader sources for the voxel renderer.
//
// Extracted from Renderer.cpp so that HLSL and C++ are edited separately.
// These are compiled at runtime with D3DCompile; there are no .hlsl files
// on disk, so the executable stays self-contained.
#pragma once

namespace Shaders {

inline constexpr const char* kWorldVS = R"HLSL(
struct VSInput {
    float3 pos      : POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
    float  material : TEXCOORD3;
    float  texId    : TEXCOORD4;
    float2 uv       : TEXCOORD5;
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
    output.skylight = input.skylight;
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

// Final grade, applied AFTER tone mapping.  Cube World's palette is punchy:
// measuring its screenshots gives saturation ~0.63-0.70 and a luminance
// standard deviation around 53, while an ungraded ACES render of this world
// measured 0.56 / 32 - too bright, too pastel, too flat.  This restores the
// contrast and chroma the reference has.
float3 Grade(float3 c) {
    // Saturation, applied post-tonemap because ACES compresses chroma.
    // Kept modest: the base palette is already saturated, and pushing harder
    // tipped yellow-green grass over into pure yellow.
    float l = dot(c, float3(0.299, 0.587, 0.114));
    c = lerp(float3(l, l, l), c, 0.86);

    // Gentle S-curve: a little more punch in the shadows and highlights
    // without crushing either end.
    c = saturate(c);
    c = c * c * (3.0 - 2.0 * c) * 0.80 + c * 0.20;

    // Very slight split-tone: warm highlights, cool shadows.  Enough to break
    // the uniform blue-green cast, not enough to recolour the greens.
    float lum = dot(c, float3(0.299, 0.587, 0.114));
    c *= lerp(float3(1.00, 0.99, 1.06), float3(1.12, 1.02, 0.84), lum);

    return saturate(c);
}

float3 Finish(float3 lit, float3 worldPos) {
    float dist      = length(worldPos - cameraPos);
    float fogFactor = smoothstep(fogStart, fogEnd, dist);
    float3 viewDir  = normalize(worldPos - cameraPos);
    // padding is the underground flag: caves should not pick up a warm
    // sun-haze tint on their fog.
    float sunHaze = (padding < 0.5) ? pow(saturate(dot(viewDir, sunDir)), 6.0) : 0.0;
    float3 fogTint  = lerp(fogColor.rgb, sunColor * 0.80, sunHaze * 0.45);
    return Grade(ACESFilm(lerp(lit, fogTint, fogFactor) * 0.74));
}

float4 main(PSInput input) : SV_TARGET {
    float3 norm  = normalize(input.normal);
    float3 toEye = normalize(cameraPos - input.worldPos);

    // ---- Emissive blocks (glow crystals, lava) ---------------------------
    if (input.material > 1.5 && input.material < 2.5) {
        float pulse = 0.90 + 0.10 * sin(time * 2.4 + input.worldPos.x * 0.7 +
                                         input.worldPos.y * 1.3 + input.worldPos.z * 0.4);
        float3 emission = input.color * (1.35 * pulse);
        return float4(Finish(emission, input.worldPos), 1.0);
    }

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
        cloud += sunColor * (0.04 + 0.06 * saturate(dot(n, sunDir)));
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

        return float4(Grade(ACESFilm(cloud)), 1.0);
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
        //
        // Water also has to follow the key light, or it stays a bright blue
        // sheet while the terrain goes dark at night.  Sun elevation drives
        // the albedo strength; moonlight keeps a faint sheen.
        float sunAmount = saturate(sunColor.r * 0.55 + sunColor.g * 0.45);
        float dayLit = 0.30 + 0.70 * sunAmount;
        float3 water = input.color * (0.58 + 0.34 * sky) * dayLit;
        water += skyColor * 0.10 * dayLit * (1.0 - 0.50 * night);

        float shimmer = sin(q.x * 0.90 + q.y * 1.10 + time * 1.2) * 0.5 + 0.5;
        water += float3(0.012, 0.020, 0.032) * shimmer * (1.0 - 0.6 * night);
        float wave = sin(wp.x * 0.34 + time * 0.65) * sin(wp.y * 0.41 - time * 0.48);
        water += float3(0.020, 0.045, 0.060) * wave * sky * (1.0 - 0.55 * night);

        float3 r    = reflect(-sunDir, float3(0.0, 1.0, 0.0));
        float  spec = pow(saturate(dot(r, toEye)), 90.0);
        water += sunColor * spec * 0.18 * sky * (1.0 - 0.65 * night);

        return float4(Finish(water, input.worldPos), 1.0);
    }

    // ---- Voxel foliage ----------------------------------------------------
    // The MagicaVoxel palette is authored as *final* display colour: those
    // models look right on a flat neutral background.  Lighting them like
    // terrain therefore changed their hues, because the sky ambient is very
    // blue (0.24, 0.53, 0.96) - green foliage read cyan and grey rock read
    // periwinkle.  Instead we keep the authored colour and apply only a
    // neutral brightness term: sun-facing faces slightly brighter, shaded
    // ones slightly darker, which preserves the original palette.
    if (input.material < -0.5) {
        float3 albedo = input.color;
        float faceShade = input.ao;

        // Neutral form shading: no colour is introduced, so the authored hue
        // survives.  Kept in a narrow band so props never wash out or go
        // black, matching how they look on the reference sheet.
        float ndl = max(dot(norm, sunDir), 0.0);
        float facing = 0.92 + 0.10 * ndl;          // sun-facing a touch brighter

        // Daylight level: full by day, dim at night so props fall into the
        // same darkness as the terrain without losing their authored hue.
        // Uses the actual key-light intensity, so sunset dims them too.
        float keyLight = saturate(sunColor.r * 0.55 + sunColor.g * 0.45);
        float daylight = 0.22 + 0.78 * keyLight;

        float brightness = facing * (0.86 + 0.14 * faceShade) * daylight;

        // Point lights still warm nearby props (braziers, glow crystals).
        float3 glow = float3(0.0, 0.0, 0.0);
        for (int i = 0; i < lightCount; ++i) {
            float3 toLight = lightPos[i].xyz - input.worldPos;
            float  dist    = length(toLight);
            float  radius  = max(lightPos[i].w, 0.001);
            float  atten   = saturate(1.0 - dist / radius);
            atten *= atten;
            float  ndlP    = saturate(dot(norm, toLight / max(dist, 0.001)) * 0.78 + 0.22);
            glow += lightColor[i].rgb * lightColor[i].a * atten * ndlP;
        }

        // Very light atmospheric tint, so distant props do not look pasted on.
        float3 base = albedo * brightness + albedo * glow * 0.6;
        return float4(Finish(base, input.worldPos), 1.0);
    }

    // ---- Solid terrain ----------------------------------------------------
    // Grassy terrace risers are only one block tall and would otherwise
    // read as dark triangular shards.  Light their side pixels like the top
    // surface while keeping the side texture.
    if (abs(input.texId - 2.0) < 0.1) {
        norm = float3(0.0, 1.0, 0.0);
    }
    // ---- Shape the light so surfaces read as solid, not flat -------------
    // The old balance had ambient nearly equal to the sun, so every face was
    // bright regardless of orientation and the world looked uniformly lit.
    // Now the sun is the key light, ambient is a modest cool shadow term, and
    // a warm/cool split (sun vs sky) separates lit faces from shaded ones.
    float ndotl = max(dot(norm, sunDir), 0.0);
    float skyExposure = saturate(norm.y * 0.5 + 0.5);
    float skylightFactor = pow(max(input.skylight, 0.0), 1.35);

    // Per-face shaping: tops catch the sky, undersides and walls fall away.
    // This multiplies ambient too, which is what gives boxes their form.
    float faceShade = 1.0;
    if (norm.y > 0.5) {
        faceShade = 1.00;       // sky-facing
    } else if (norm.y < -0.5) {
        faceShade = 0.45;       // underside
    } else if (abs(norm.z) > 0.5) {
        faceShade = 0.78;       // north / south
    } else {
        faceShade = 0.68;       // east / west
    }

    // Key light: warm sunlight, strong falloff away from the sun direction.
    // Wrapped slightly so faces grazing the sun still catch some light.
    float sunWrap = saturate((dot(norm, sunDir) + 0.18) / 1.18);
    float3 directSun = sunColor * pow(sunWrap, 1.35) * 1.05 * skylightFactor;

    // Shadow term: cool sky from above, warm bounce from the ground below.
    // The sky colour is strongly blue (0.24, 0.53, 0.96); used raw it tints
    // every lit surface cyan, so it is pulled toward neutral first.  Cube
    // World's greens stay green, not teal.
    float skyLuma = dot(skyColor, float3(0.299, 0.587, 0.114));
    float3 skyTint = lerp(skyColor, float3(skyLuma, skyLuma, skyLuma), 0.45);
    float3 skyAmbient = skyTint * 0.30;
    float3 bounce     = groundColor * 0.55;
    float3 ambient = lerp(bounce, skyAmbient, skyExposure) * ambientStrength;

    // A little of the shadow side is still lit by the sky itself (this is the
    // "fill" that stops shaded faces going pure black) - but small now.
    float3 fill = lerp(skyColor * 0.10, skyColor * 0.16, skyExposure) *
                  skylightFactor;

    // Deep caves have no sky light at all.  A faint, cool "stone glow" keeps
    // their shadows blue-grey while the warm braziers carve out the shapes.
    float3 caveAmbient = float3(0.045, 0.052, 0.070) * (1.0 - skylightFactor);
    caveAmbient *= (1.0 + padding * 0.55);

    // AO multiplies everything: crevices read as contact shadow.
    float3 total = (directSun + ambient * faceShade + fill) * input.ao +
                   caveAmbient;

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
    // The block tiles are near-white now (flat colour, see CreateTextureAtlas),
    // so this multiplier is purely an exposure trim.  It replaces the old
    // 1.18 boost that used to compensate for the dark patterned textures.
    float3 albedo = input.color * tex.rgb * 0.96;
    // Cube World's palette is deliberately saturated: keep the lush greens
    // vivid instead of letting ACES and fog wash them into olive grey.
    float luma = dot(albedo, float3(0.299, 0.587, 0.114));
    albedo = lerp(float3(luma, luma, luma), albedo, 1.16);
    return float4(Finish(albedo * total, input.worldPos), 1.0);
}
)HLSL";

inline constexpr const char* kCrosshairPS = R"HLSL(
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

// Must match the world shader's grade exactly: the sky and the land are
// tonemapped separately, so an identical curve keeps them consistent.
float3 Grade(float3 c) {
    float l = dot(c, float3(0.299, 0.587, 0.114));
    c = lerp(float3(l, l, l), c, 0.86);
    c = saturate(c);
    c = c * c * (3.0 - 2.0 * c) * 0.80 + c * 0.20;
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
    // noon blue through sunset copper to a deep moonlit navy.  Cube World's
    // sky is a deeper, more saturated azure than a plain horizon wash, so the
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
    return float4(Grade(ACESFilm(col * 0.76)), 1.0);
}
)HLSL";

} // namespace Shaders
