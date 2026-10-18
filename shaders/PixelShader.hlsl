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
};

float4 main(PSInput input) : SV_TARGET {
    // Directional lighting
    float3 norm  = normalize(input.normal);
    float3 ldir  = normalize(-lightDir);
    float  ndotl = max(dot(norm, ldir), 0.0);

    float ambient = 0.35;
    float diffuse = 0.65 * ndotl;
    float3 lit    = input.color * (ambient + diffuse);

    // Distance fog
    float dist      = length(input.worldPos - cameraPos);
    float fogFactor = saturate((dist - fogStart) / (fogEnd - fogStart));
    float3 final_c  = lerp(lit, fogColor.rgb, fogFactor);

    return float4(final_c, 1.0);
}
