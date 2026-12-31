#ifndef ENVIRONMENT_HLSLI
#define ENVIRONMENT_HLSLI

static const uint kMaxRipples = 32;
static const uint kMaxSplashes = 16;

// SceneEnvironment.h の EnvironmentData と同じ並び
struct EnvironmentData
{
    float4x4 lightViewProj;
    float4x4 viewProj;
    float4x4 invViewProj;
    float3 cameraPosition;
    float time;
    float3 sunDirection;
    float enabled;
    float3 sunColor;
    float shadowStrength;
    float3 ambientSky;
    float fogDensity;
    float3 ambientGround;
    float fogHeightFalloff;
    float3 hazeColor;
    float shaftIntensity;
    float3 skyZenith;
    float shadowTexelSize;
    float3 skyHorizon;
    float waterY;
    float3 forestColor;
    float shadowNormalBias;
    float4 ripples[kMaxRipples];
    float4 splashPosition[kMaxSplashes];
    float4 splashParam[kMaxSplashes];
    float3 leafClearCenter;
    float leafClearRadius;
    float3 leafViewTarget;
    float leafViewRadius;
};
ConstantBuffer<EnvironmentData> gEnv : register(b5);
Texture2D<float> gShadowMap : register(t1);
SamplerComparisonState gShadowSampler : register(s1);

float3 ToShadowSpace(float3 worldPos)
{
    float4 p = mul(float4(worldPos, 1.0f), gEnv.lightViewProj);
    return float3(p.x * 0.5f + 0.5f, 0.5f - p.y * 0.5f, p.z);
}

// 1点だけの影判定（霧の中の光の筋用）
float SampleShadowOnce(float3 worldPos)
{
    float3 s = ToShadowSpace(worldPos);
    return gShadowMap.SampleCmpLevelZero(gShadowSampler, s.xy, s.z);
}

// 物体表面用: 周囲 5x5 を平均して輪郭をぼかす
float SampleShadowSoft(float3 worldPos, float3 normal)
{
    float3 s = ToShadowSpace(worldPos + normal * gEnv.shadowNormalBias);
    float sum = 0.0f;
    [unroll]
    for (int y = -2; y <= 2; ++y)
    {
        [unroll]
        for (int x = -2; x <= 2; ++x)
        {
            sum += gShadowMap.SampleCmpLevelZero(gShadowSampler, s.xy + float2(x, y) * gEnv.shadowTexelSize * 1.3f, s.z);
        }
    }
    return lerp(1.0f, sum / 25.0f, gEnv.shadowStrength);
}

float EnvHash(float2 p)
{
    // 整数で計算する。実数の frac だと隣のマスと値がずれ、模様に継ぎ目が出ることがある
    uint2 q = asuint(int2(p));
    uint h = q.x * 374761393u + q.y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f;
}

float EnvNoise(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);
    return lerp(
        lerp(EnvHash(i), EnvHash(i + float2(1, 0)), f.x),
        lerp(EnvHash(i + float2(0, 1)), EnvHash(i + float2(1, 1)), f.x), f.y);
}

// 森の梢の高さ（方位ごとに凹凸を付ける）
float TreeLine(float2 dirXZ, float scale, float seed)
{
    float2 p = dirXZ * scale + seed;
    return EnvNoise(p) * 0.55f + EnvNoise(p * 2.7f) * 0.28f + EnvNoise(p * 7.3f) * 0.17f;
}

// 建物の隙間から見える背景: 霞んだ空と、奥へ重なる森
float3 SampleBackdrop(float3 dir)
{
    float up = saturate(dir.y);
    float3 color = lerp(gEnv.skyHorizon, gEnv.skyZenith, pow(up, 0.6f));

    // 太陽の周りの強い光
    float sun = saturate(dot(dir, -gEnv.sunDirection));
    float3 sunTint = gEnv.sunColor * (pow(sun, 6.0f) * 0.30f + pow(sun, 40.0f) * 0.60f);
    color += sunTint;

    // 森の層（奥ほど霞に溶ける）
    float2 flatDir = dir.xz / max(length(dir.xz), 1e-4f);
    float elevation = dir.y / max(length(dir.xz), 0.05f);
    [unroll]
    for (int i = 0; i < 3; ++i)
    {
        float near = (float) i / 2.0f;
        float height = lerp(0.62f, 0.20f, near) + (TreeLine(flatDir, 4.0f + i * 3.0f, i * 17.3f) - 0.5f) * 0.55f;
        float mask = smoothstep(0.05f, -0.02f, elevation - height);
        // 葉のかたまりの濃淡
        float leaf = EnvNoise(float2(atan2(flatDir.y, flatDir.x) * 26.0f, elevation * 24.0f) + i * 9.1f);
        float3 forest = gEnv.forestColor * (0.65f + leaf * 0.7f);
        float haze = lerp(0.62f, 0.25f, near);
        float3 layer = lerp(forest, gEnv.hazeColor * 0.75f + sunTint * 0.35f, haze);
        color = lerp(color, layer, mask);
    }
    return color;
}

#endif
