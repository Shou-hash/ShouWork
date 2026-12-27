#include "Environment.hlsli"
#include "Splash.hlsli"

// 頂点バッファを使わず、粒の番号と経過時間だけから放物運動を計算する
static const uint kParticles = 320; // SceneEnvironment.cpp の kSplashParticles と同じ値
static const uint kMistParticles = 36;
static const float kGravity = 9.0f;

float Rand(float n)
{
    return frac(sin(n * 12.9898f) * 43758.5453f);
}

SplashVSOutput main(uint vertexId : SV_VertexID, uint instanceId : SV_InstanceID)
{
    static const float2 kCorners[6] =
    {
        float2(-1, -1), float2(-1, 1), float2(1, -1),
        float2(1, -1), float2(-1, 1), float2(1, 1)
    };

    SplashVSOutput output;
    output.position = float4(0.0f, 0.0f, 0.0f, 0.0f); // 面積0 = 描かれない
    output.local = kCorners[vertexId];
    output.alphaAndType = float2(0.0f, 0.0f);

    uint splash = instanceId / kParticles;
    uint id = instanceId % kParticles;
    float age = gEnv.splashPosition[splash].w;
    float strength = gEnv.splashParam[splash].z;
    if (age > 1.4f || strength <= 0.0f)
    {
        return output;
    }
    // 弱いしぶきは粒の数も減らす
    if ((float) (id % 20) / 20.0f > saturate(0.25f + strength))
    {
        return output;
    }

    float seed = gEnv.splashParam[splash].w + id * 1.73f;
    float r0 = Rand(seed);
    float r1 = Rand(seed + 0.37f);
    float r2 = Rand(seed + 0.71f);
    float r3 = Rand(seed + 1.13f);

    bool isMist = id < kMistParticles;
    float angle = (id + r0) * 2.39996f; // 黄金角で円周へ均等に散らす
    float2 outward = float2(cos(angle), sin(angle));
    float scale = sqrt(strength);

    float up = isMist ? lerp(0.5f, 1.3f, r1) : lerp(1.4f, 4.6f, r1 * r1 * 0.6f + r2 * 0.4f);
    float side = isMist ? lerp(0.2f, 0.7f, r2) : lerp(0.35f, 1.5f, r2);
    float3 velocity = float3(outward.x * side, up, outward.y * side) * scale;
    velocity.xz += gEnv.splashParam[splash].xy * lerp(0.05f, 0.25f, r3); // 進む向きへ少し流れる

    float gravity = isMist ? kGravity * 0.35f : kGravity;
    float3 center = gEnv.splashPosition[splash].xyz;
    center.xz += outward * lerp(0.05f, 0.20f, r3) * scale;
    center += velocity * age;
    center.y -= 0.5f * gravity * age * age;
    if (center.y < gEnv.splashPosition[splash].y - 0.02f)
    {
        return output; // 水面へ戻った粒は消える
    }

    float3 nowVelocity = velocity - float3(0.0f, gravity * age, 0.0f);
    float3 toCamera = normalize(gEnv.cameraPosition - center);
    float3 axisY;
    float2 size;
    if (isMist)
    {
        axisY = normalize(cross(toCamera, float3(1.0f, 0.0f, 0.001f)));
        size = (0.07f + age * 0.35f) * scale * lerp(0.7f, 1.3f, r3);
        output.alphaAndType = float2(0.22f * saturate(1.0f - age / 0.8f), 1.0f);
    }
    else
    {
        // 水滴は飛ぶ向きへ伸ばす
        axisY = normalize(nowVelocity - toCamera * dot(nowVelocity, toCamera) + float3(0.0f, 1e-4f, 0.0f));
        float radius = lerp(0.004f, 0.015f, r3 * r3) * (0.7f + 0.4f * scale);
        size = float2(radius, radius * (1.0f + min(length(nowVelocity), 4.0f) * 0.7f));
        output.alphaAndType = float2(0.75f * saturate((1.3f - age) * 3.0f), 0.0f);
    }
    float3 axisX = normalize(cross(axisY, toCamera));
    float3 world = center + axisX * (output.local.x * size.x) + axisY * (output.local.y * size.y);
    output.position = mul(float4(world, 1.0f), gEnv.viewProj);
    return output;
}
