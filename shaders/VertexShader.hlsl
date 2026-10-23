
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
