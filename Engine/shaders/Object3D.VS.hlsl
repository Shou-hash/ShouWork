#include "Object3d.hlsli"
#ifdef SHADOW_PASS
#include "Environment.hlsli"
#endif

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

float FoliageEaseOutCubic(float t)
{
    float u = 1.0f - saturate(t);
    return 1.0f - u * u * u;
}

float FoliageEaseOutBack(float t)
{
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    float x = saturate(t) - 1.0f;
    return 1.0f + c3 * x * x * x + c1 * x * x;
}

VertexShaderOutput main(VertexShaderInput input)
{
    VertexShaderOutput output;

    float4 localPosition = input.position;
    float3 localNormal = input.normal;

    if (gSkinning.useSkinning == 1)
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
    else if (gSkinning.useSkinning == 2 && input.boneWeights.w > 0.5f)
    {
        float progress = asfloat(gSkinning.padding.x);
        float waveSpread = asfloat(gSkinning.padding.y);
        uint role = gSkinning.padding.z;

        float3 waveOrigin = float3(
            gSkinning.bones[0].skeletonSpaceMatrix[0][0],
            gSkinning.bones[0].skeletonSpaceMatrix[1][1],
            gSkinning.bones[0].skeletonSpaceMatrix[2][2]
        );
        float invMaxDist = gSkinning.bones[0].skeletonSpaceMatrix[3][3];

        float3 pivot = input.boneWeights.xyz;
        float waveFactor = saturate(length(pivot.xz - waveOrigin.xz) * invMaxDist);

        float start = 0.0f;
        float span = 0.45f;
        if (role == 0)
        {
            start = 0.00f;
            span = 0.45f;
        } // Trunk
        else if (role == 1)
        {
            start = 0.14f;
            span = 0.42f;
        } // Bush
        else if (role == 2)
        {
            start = 0.28f;
            span = 0.40f;
        } // LeafCore
        else if (role == 3)
        {
            start = 0.36f;
            span = 0.38f;
        } // Canopy
        else if (role == 4)
        {
            start = 0.48f;
            span = 0.32f;
        } // Hanging

        start = min(start + waveFactor * waveSpread, 0.90f);
        span = max(min(span, 1.0f - start), 0.05f);

        float localT = saturate((progress - start) / span);
        if (localT <= 0.001f)
        {
            // 出現前の島はピボット1点へ潰して面積0にし、ラスタライズをスキップさせる
            localPosition = float4(pivot, 1.0f);
        }
        else
        {
            float3 s = float3(1.0f, 1.0f, 1.0f);
            if (role == 0)
            {
                float sy = FoliageEaseOutBack(localT);
                float sxz = FoliageEaseOutCubic(localT);
                s = float3(sxz, sy, sxz);
            }
            else if (role == 1 || role == 2)
            {
                float e = FoliageEaseOutBack(localT);
                s = float3(e, e, e);
            }
            else if (role == 3)
            {
                float sxz = FoliageEaseOutBack(localT);
                float sy = FoliageEaseOutCubic(localT);
                s = float3(sxz, sy, sxz);
            }
            else if (role == 4)
            {
                float sxz = FoliageEaseOutCubic(saturate(localT * 1.4f));
                float sy = FoliageEaseOutCubic(localT);
                s = float3(sxz, sy, sxz);
            }

            s = max(s, float3(0.001f, 0.001f, 0.001f));
            localPosition = float4(pivot + (input.position.xyz - pivot) * s, 1.0f);
            localNormal = input.normal / s;
        }
    }

#ifdef SHADOW_PASS
    output.position = mul(mul(localPosition, gTransformationMatrix.World), gEnv.lightViewProj);
#else
    output.position = mul(localPosition, gTransformationMatrix.WVP);
#endif
    output.texcoord = input.texcoord;

    float3 worldNormal = mul(localNormal, (float3x3) gTransformationMatrix.WorldInverseTranspose);
    output.normal = (dot(worldNormal, worldNormal) > 1e-10f) ? normalize(worldNormal) : float3(0.0f, 1.0f, 0.0f);
    output.worldPosition = mul(localPosition, gTransformationMatrix.World).xyz;

    return output;
}