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

    // Cube World Sun & Sky Lighting
    float3 sunDir = normalize(-lightDir);
    float  ndotl  = max(dot(norm, sunDir), 0.0);

    // Warm vibrant sunlight
    float3 sunColor = float3(1.0, 0.96, 0.88);

    // Hemisphere sky & ground ambient
    float3 skyColor    = float3(0.42, 0.60, 0.82); // Soft blue skylight
    float3 groundColor = float3(0.20, 0.24, 0.20); // Subtle warm earth bounce
    float3 ambient     = lerp(groundColor, skyColor, norm.y * 0.5 + 0.5);

    // Direct diffuse + subtle wrap-around light for voxel faces
    float3 diffuse = sunColor * (ndotl * 0.70);

    // Vertex Ambient Occlusion (input.ao is in [0.45..1.0])
    float aoFactor = input.ao;

    // Combine lighting with stylized contrast
    float3 totalLight = (ambient * 1.1 + diffuse) * aoFactor;
    float3 lit = input.color * totalLight;

    // Distance fog
    float dist      = length(input.worldPos - cameraPos);
    float fogFactor = saturate((dist - fogStart) / (fogEnd - fogStart));
    float3 final_c  = lerp(lit, fogColor.rgb, fogFactor);

    return float4(final_c, 1.0);
}
