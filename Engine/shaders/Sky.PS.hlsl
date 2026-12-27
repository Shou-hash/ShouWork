#include "Environment.hlsli"

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

float4 main(VSOutput input) : SV_TARGET0
{
    float2 ndc = float2(input.texcoord.x * 2.0f - 1.0f, 1.0f - input.texcoord.y * 2.0f);
    float4 world = mul(float4(ndc, 1.0f, 1.0f), gEnv.invViewProj);
    float3 dir = normalize(world.xyz / world.w - gEnv.cameraPosition);
    return float4(SampleBackdrop(dir), 1.0f);
}
