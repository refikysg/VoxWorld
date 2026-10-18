cbuffer CBPerFrame : register(b0) {
    float4x4 viewProj;
    float3   cameraPos;
    float    fogStart;
    float3   lightDir;
    float    fogEnd;
    float4   fogColor;
};

struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
};

float4 main(PSInput input) : SV_TARGET {
    float3 norm = normalize(input.normal);

    // Directional sunlight vector
    float3 sunDir = normalize(-lightDir);
    float  ndotl  = max(dot(norm, sunDir), 0.0);

    // Cube World & Minecraft Directional Face Shading
    // Gives every block orientation distinct brightness for instant 3D volume & depth
    float faceShade = 1.0;
    if (norm.y > 0.5) {
        faceShade = 1.00; // Top face (+Y): fully lit by open sky
    } else if (norm.y < -0.5) {
        faceShade = 0.50; // Underside face (-Y): in deep shadow
    } else if (abs(norm.z) > 0.5) {
        faceShade = 0.82; // North / South faces
    } else {
        faceShade = 0.68; // East / West faces
    }

    // Warm vibrant sunlight (only on faces angled toward the sun)
    float3 sunColor = float3(1.0, 0.96, 0.88);
    float3 directLight = sunColor * (ndotl * 0.85);

    // Cool skylight ambient for faces in shadow
    float3 skyColor    = float3(0.42, 0.58, 0.78); // Cool blue sky shadow
    float3 groundColor = float3(0.22, 0.22, 0.20); // Warm earth bounce
    float3 ambient     = lerp(groundColor, skyColor, norm.y * 0.5 + 0.5) * 0.65;

    // Total light combines sun + ambient shadow, multiplied by face shading and vertex AO
    float3 totalLight = (ambient + directLight) * faceShade * input.ao;
    float3 lit = input.color * totalLight;

    // Distance fog
    float dist      = length(input.worldPos - cameraPos);
    float fogFactor = saturate((dist - fogStart) / (fogEnd - fogStart));
    float3 final_c  = lerp(lit, fogColor.rgb, fogFactor);

    return float4(final_c, 1.0);
}
