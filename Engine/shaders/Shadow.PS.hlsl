#include "Object3d.hlsli"
#include "Environment.hlsli"

// 影用: 葉の透明部分を抜き、木漏れ日の隙間を空ける（色は出力しない）
ConstantBuffer<Material> gMaterial : register(b0);
Texture2D<float4> gTexture : register(t0);
SamplerState gSampler : register(s0);

void main(VertexShaderOutput input)
{
    float2 uv = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform).xy;
    clip(gTexture.Sample(gSampler, uv).a - 0.5f);

    // 葉の塊は実際より隙間が少ないため、光を通す素材ほど多くの穴を空けて木漏れ日を作る
    if (gMaterial.translucency > 0.0f)
    {
        // 太陽から見た平面上の模様にして、重なった葉の穴を揃える（揃わないと光が地面まで届かない）
        float4x4 m = gEnv.lightViewProj;
        float metersPerUnit = 1.0f / length(float3(m._11, m._21, m._31));
        float2 p = mul(float4(input.worldPosition, 1.0f), m).xy * metersPerUnit;
        float hole = EnvNoise(p * 0.75f + 11.3f) * 0.65f + EnvNoise(p * 2.1f) * 0.35f;
        clip(lerp(0.80f, 0.54f, gMaterial.translucency) - hole);

        // 砂漠になった場所の葉は枯れて消えている
        clip(WitherClip(input.worldPosition, DesertMask(input.worldPosition)));
    }
    if (gMaterial.dissolve > 0.0f)
    {
        clip(BurnRemain(input.texcoord, input.worldPosition, gMaterial.dissolve));
    }
}
