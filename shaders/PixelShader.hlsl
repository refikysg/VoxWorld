cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
    float3   cameraPos;
    float    fogStart;
    float3   lightDir;
    float    fogEnd;
    float4   fogColor;
    float3   torchPos;
    float    torchRadius;
    float3   torchColor;
    float    padding;
};

struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
};

float4 main(PSInput input) : SV_TARGET {
    float3 norm = normalize(input.normal);

    // Directional sunlight vector (pointing toward sun)
    float3 sunDir = normalize(-lightDir);
    float  ndotl  = max(dot(norm, sunDir), 0.0);

    // Veloren-style Atmospheric Lighting & Rayleigh Scattering
    // Warm golden sunlight
    float3 sunColor    = float3(1.22, 1.08, 0.88);
    // Cool atmospheric blue skylight (MU_SCATTER) for rich sky shadows
    float3 skyColor    = float3(0.28, 0.46, 0.76);
    // Warm earth bounce
    float3 groundColor = float3(0.18, 0.16, 0.12);

    // Veloren diffuse sky model (Rd from sky dome, Rr from ground bounce):
    float skyExposure = saturate(norm.y * 0.5 + 0.5);
    float3 ambientSky = lerp(groundColor, skyColor, skyExposure) * 0.52;

    // --- Minecraft-style skylight ---
    // skylight=1.0 → open sky, skylight~0 → deep cave
    // Non-linear falloff to match Minecraft's gamma-corrected lightmap
    float skylightFactor = pow(max(input.skylight, 0.0), 1.5);

    // Direct sun is fully blocked underground; dim ambient replaces it
    float3 directSun = sunColor * (ndotl * 1.15) * skylightFactor;

    // Sky ambient also dims underground (cave has only tiny residual)
    float3 ambientSky_lit = ambientSky * lerp(0.15, 1.0, skylightFactor);

    // Cube World & Veloren Directional Block Face Shading
    // Gives every block orientation distinct brightness for instant 3D volume & depth
    float faceShade = 1.0;
    if (norm.y > 0.5) {
        faceShade = 1.00; // Top face (+Y): fully lit by open sky
    } else if (norm.y < -0.5) {
        faceShade = 0.42; // Underside face (-Y): in deep shadow
    } else if (abs(norm.z) > 0.5) {
        faceShade = 0.85; // North / South faces
    } else {
        faceShade = 0.70; // East / West faces
    }

    // --- Player Torch / Handheld Point Light ---
    float3 toTorch = torchPos - input.worldPos;
    float distToTorch = length(toTorch);
    float torchAttenuation = saturate(1.0 - (distToTorch / torchRadius));
    torchAttenuation = torchAttenuation * torchAttenuation; // smooth quadratic falloff
    float torchNdotL = max(dot(norm, normalize(toTorch)), 0.15); // soft wrap lighting on voxels
    float3 torchLight = torchColor * torchAttenuation * torchNdotL * 2.2;

    // Total light combines direct sun + atmospheric sky + handheld torch, multiplied by face shading and vertex AO
    float3 totalLight = (ambientSky_lit + directSun) * (faceShade * input.ao) + torchLight;
    float3 lit = input.color * totalLight;

    // Distance fog with Veloren aerial perspective
    float dist      = length(input.worldPos - cameraPos);
    float fogFactor = saturate((dist - fogStart) / (fogEnd - fogStart));
    float3 final_c  = lerp(lit, fogColor.rgb, fogFactor);
    return float4(final_c, 1.0);
}
