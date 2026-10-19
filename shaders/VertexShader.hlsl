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

struct VSInput {
    float3 pos      : POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
};

struct PSInput {
    float4 pos      : SV_POSITION;
    float3 normal   : NORMAL;
    float3 color    : COLOR;
    float3 worldPos : TEXCOORD0;
    float  ao       : TEXCOORD1;
    float  skylight : TEXCOORD2;
};

PSInput main(VSInput input) {
    PSInput output;
    output.worldPos = input.pos;
    output.pos      = mul(float4(input.pos, 1.0), viewProj);
    output.normal   = input.normal;
    output.color    = input.color;
    output.ao       = input.ao;
    output.skylight = input.skylight;
    return output;
}
