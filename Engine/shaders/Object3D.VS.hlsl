#include "Object3d.hlsli"

struct TransformationMatrix
{
    float4x4 WVP;
    float4x4 World;
    float4x4 WorldInverseTranspose;
};
ConstantBuffer<TransformationMatrix> gTransformationMatrix : register(b0);

struct WellForGPU
{
    float4x4 skeletonSpaceMatrix;
    float4x4 skeletonSpaceInverseTransposeMatrix;
};

static const uint kMaxBones = 256;
struct SkinningBuffer
{
    uint useSkinning;
    uint3 padding;
    WellForGPU bones[kMaxBones];
};
ConstantBuffer<SkinningBuffer> gSkinning : register(b1);

VertexShaderOutput main(VertexShaderInput input)
{
    VertexShaderOutput output;

    float4 localPosition = input.position;
    float3 localNormal = input.normal;

    if (gSkinning.useSkinning != 0)
    {
        float weightSum = input.boneWeights.x + input.boneWeights.y + input.boneWeights.z + input.boneWeights.w;
        if (weightSum > 0.0f)
        {
            float4 w = input.boneWeights / weightSum;
            int indices[4] = { input.boneIndices.x, input.boneIndices.y, input.boneIndices.z, input.boneIndices.w };
            float weights[4] = { w.x, w.y, w.z, w.w };

            float4 skinnedPos = float4(0.0f, 0.0f, 0.0f, 0.0f);
            float3 skinnedNormal = float3(0.0f, 0.0f, 0.0f);

            [unroll]
            for (int i = 0; i < 4; ++i)
            {
                if (weights[i] > 0.0f)
                {
                    int idx = clamp(indices[i], 0, (int) kMaxBones - 1);
                    skinnedPos += mul(input.position, gSkinning.bones[idx].skeletonSpaceMatrix) * weights[i];
                    skinnedNormal += mul(input.normal, (float3x3) gSkinning.bones[idx].skeletonSpaceInverseTransposeMatrix) * weights[i];
                }
            }

            skinnedPos.w = 1.0f;
            localPosition = skinnedPos;
            localNormal = skinnedNormal;
        }
    }

    output.position = mul(localPosition, gTransformationMatrix.WVP);
    output.texcoord = input.texcoord;

    float3 worldNormal = mul(localNormal, (float3x3) gTransformationMatrix.WorldInverseTranspose);
    output.normal = (dot(worldNormal, worldNormal) > 1e-10f) ? normalize(worldNormal) : float3(0.0f, 1.0f, 0.0f);
    output.worldPosition = mul(localPosition, gTransformationMatrix.World).xyz;

    return output;
}