#ifndef ENVIRONMENT_HLSLI
#define ENVIRONMENT_HLSLI

static const uint kMaxRipples = 32;
static const uint kMaxSplashes = 16;
static const uint kMaxWaterContacts = 4;
static const uint kMaxEffectLights = 8;
static const uint kMaxShockwaves = 8;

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
    float3 desertCenter;
    float desertRadius;  // この半径まで砂漠が広がっている (0: 砂漠なし)
    float3 forestCenter;
    float forestRadius;  // この半径まで砂漠が森へ戻っている
    float3 stormCenter;
    float stormStrength; // 砂嵐の強さ (0〜1)
    float desertAmount;  // 空・霧など全体の砂漠らしさ (0〜1)
    float darkness;      // ボスの力で辺りが暗くなる度合い (0〜1)
    float worldScale;    // 宮殿が既定の何倍の大きさか
    float effectPadding;
    float4 whirlpool;    // xy: 中心XZ, z: 半径, w: 強さ
    float4 waterContacts[kMaxWaterContacts];      // xy: 水に浸かる物の中心XZ, z: 半径, w: 強さ
    float4 effectLightPosition[kMaxEffectLights]; // xyz: 位置, w: 届く距離
    float4 effectLightColor[kMaxEffectLights];    // rgb: 色 x 強さ
    float4 shockwaves[kMaxShockwaves];            // xyz: 中心, w: 今の半径
    float4 shockwaveParam[kMaxShockwaves];        // x: 強さ, y: 波の幅
    float3 lifeCenter;   // Skill1 の命の波の中心
    float lifeRadius;
    float lifeStrength;  // 0 なら波なし
    float lifeWidth;
    float wakeStrength;  // 突進で水面が裂ける強さ
    float wakeWidth;
    float4 wakeSegment;  // xy: 始点XZ, zw: 終点XZ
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

// center から広がる境目の内側なら 1。境目はノイズで不規則にする
float SpreadMask(float3 worldPos, float3 center, float radius)
{
    if (radius <= 0.0f)
    {
        return 0.0f;
    }
    // 宮殿の大きさに合わせて境目の幅と模様も変える
    worldPos /= gEnv.worldScale;
    center /= gEnv.worldScale;
    radius /= gEnv.worldScale;
    float dist = distance(worldPos.xz, center.xz) + max(worldPos.y - center.y, 0.0f) * 0.45f;
    dist += (EnvNoise(worldPos.xz * 0.45f + worldPos.y * 0.3f) - 0.5f) * 5.0f;
    return saturate((radius - dist) / 5.0f);
}

// その場所がどれだけ砂漠になっているか (0〜1)
float DesertMask(float3 worldPos)
{
    float desert = SpreadMask(worldPos, gEnv.desertCenter, gEnv.desertRadius);
    return (desert > 0.0f) ? desert * (1.0f - SpreadMask(worldPos, gEnv.forestCenter, gEnv.forestRadius)) : 0.0f;
}

// 枯れた葉を崩して消すための値。0 未満の画素を描かない
float WitherClip(float3 worldPos, float desert)
{
    float crumble = EnvNoise(worldPos.xz * 2.3f + worldPos.y * 1.7f) * 0.6f + EnvNoise(worldPos.zy * 7.1f) * 0.4f;
    return crumble - smoothstep(0.30f, 0.95f, desert) * 1.05f + 0.001f;
}

// 燃え尽きるように消える物の残り具合。0 未満の画素を描かない
float BurnRemain(float2 texcoord, float3 worldPos, float dissolve)
{
    float burn = EnvNoise(texcoord * 42.0f) * 0.55f + EnvNoise(texcoord * 130.0f) * 0.25f + EnvNoise(worldPos.xy * 0.9f) * 0.20f;
    return burn - dissolve * 1.05f + 0.02f;
}

// 砂の色
float3 SandAlbedo(float2 worldXZ)
{
    float grain = EnvNoise(worldXZ * 38.0f) * 0.5f + EnvNoise(worldXZ * 1.1f) * 0.5f;
    return lerp(float3(0.42f, 0.24f, 0.12f), float3(0.62f, 0.39f, 0.21f), grain);
}

// 砂嵐の濃さ。中心の周りを回る風を、位相の違う2枚の模様を混ぜて途切れなく見せる
float StormDensity(float3 p)
{
    float3 rel = (p - gEnv.stormCenter) / gEnv.worldScale;
    float r = length(rel.xz);
    float sum = 0.0f;
    [unroll]
    for (int i = 0; i < 2; ++i)
    {
        float phase = frac(gEnv.time * 0.28f + i * 0.5f);
        float angle = (phase - 0.5f) * 7.0f / (1.0f + r * 0.09f);
        float s, c;
        sincos(angle, s, c);
        float2 q = float2(rel.x * c - rel.z * s, rel.x * s + rel.z * c);
        sum += EnvNoise(float2(q.x * 0.17f + i * 19.1f, q.y * 0.17f + rel.y * 0.35f)) * (1.0f - abs(phase * 2.0f - 1.0f));
    }
    float height = exp(-max(p.y - gEnv.waterY, 0.0f) / gEnv.worldScale * 0.035f);
    return smoothstep(0.34f, 0.72f, sum) * height;
}

// 攻撃の光が周りを照らす明るさ
float3 EffectLighting(float3 worldPos, float3 normal)
{
    float3 sum = float3(0.0f, 0.0f, 0.0f);
    [loop]
    for (uint i = 0; i < kMaxEffectLights; ++i)
    {
        float range = gEnv.effectLightPosition[i].w;
        if (range <= 0.0f)
        {
            continue;
        }
        float3 toLight = gEnv.effectLightPosition[i].xyz - worldPos;
        float dist = length(toLight);
        float fade = saturate(1.0f - dist / range);
        float facing = saturate(dot(normal, toLight / max(dist, 1e-3f))) * 0.75f + 0.25f;
        sum += gEnv.effectLightColor[i].rgb * (fade * fade * facing);
    }
    return sum;
}

// 命の波: 走る光の帯と、通った後に浮かぶ葉脈の模様、上を向いた面に咲く光の花
float3 LifeWaveLight(float3 worldPos, float3 normal)
{
    if (gEnv.lifeStrength <= 0.0f)
    {
        return float3(0.0f, 0.0f, 0.0f);
    }
    float2 xz = worldPos.xz;
    float dist = length(xz - gEnv.lifeCenter.xz) + abs(worldPos.y - gEnv.lifeCenter.y) * 0.5f;
    dist += (EnvNoise(xz * 0.9f) - 0.5f) * gEnv.lifeWidth;
    float passed = gEnv.lifeRadius - dist; // 正なら波が通った後
    float x = passed / gEnv.lifeWidth;
    float front = exp(-x * x);
    float glow = saturate(x) * exp(-max(passed, 0.0f) / (13.0f * gEnv.worldScale)) * gEnv.lifeStrength;

    // 葉脈: ノイズの尾根を細い線として取り出す
    float2 q = float2(xz.x + worldPos.y * 0.7f, xz.y - worldPos.y * 0.7f);
    float vein = pow(1.0f - abs(EnvNoise(q * 1.3f) * 2.0f - 1.0f), 14.0f) + 0.6f * pow(1.0f - abs(EnvNoise(q * 3.1f + 7.0f) * 2.0f - 1.0f), 16.0f);

    // 花: 格子ごとに1輪、波が通ってから開く
    float3 flowerColor = float3(0.0f, 0.0f, 0.0f);
    float flatness = smoothstep(0.6f, 0.85f, normal.y);
    if (flatness > 0.0f && glow > 0.01f)
    {
        float2 cell = floor(xz * 1.5f);
        float random = EnvHash(cell + 31.0f);
        if (random > 0.45f)
        {
            float2 center = (cell + 0.3f + 0.4f * float2(EnvHash(cell + 3.0f), EnvHash(cell + 11.0f))) / 1.5f;
            float2 rel = xz - center;
            float size = lerp(0.07f, 0.17f, EnvHash(cell + 19.0f)) * saturate(passed * 0.7f - random);
            float petals = 0.62f + 0.38f * cos(atan2(rel.y, rel.x) * 5.0f + random * 20.0f);
            float r = length(rel) / max(size * petals, 1e-4f);
            float petal = smoothstep(1.0f, 0.75f, r);
            float core = smoothstep(0.35f, 0.15f, r);
            float3 tint = lerp(float3(1.0f, 0.45f, 0.60f), float3(1.0f, 0.85f, 0.45f), EnvHash(cell + 23.0f));
            flowerColor = (tint * petal * 0.9f + float3(1.0f, 0.9f, 0.4f) * core * 1.4f) * flatness * saturate(glow * 2.5f);
        }
    }
    float3 green = float3(0.30f, 1.0f, 0.26f);
    return green * (front * 0.85f * saturate(gEnv.lifeStrength * 1.5f) + vein * glow * 0.9f + glow * 0.05f) + flowerColor;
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
        // 砂漠では、なだらかな砂丘の稜線に変わる
        float dune = lerp(0.20f, 0.05f, near) + (EnvNoise(flatDir * (2.2f + i * 1.3f) + i * 5.7f) - 0.3f) * 0.16f;
        height = lerp(height, dune, gEnv.desertAmount);
        float mask = smoothstep(0.05f, -0.02f, elevation - height);
        // 葉のかたまりの濃淡
        float leaf = EnvNoise(float2(atan2(flatDir.y, flatDir.x) * 26.0f, elevation * 24.0f) + i * 9.1f);
        leaf = lerp(leaf, 0.5f, gEnv.desertAmount);
        float3 forest = gEnv.forestColor * (0.65f + leaf * 0.7f);
        float haze = lerp(0.62f, 0.25f, near);
        float3 layer = lerp(forest, gEnv.hazeColor * 0.75f + sunTint * 0.35f, haze);
        color = lerp(color, layer, mask);
    }
    return lerp(color, gEnv.hazeColor * 1.3f, gEnv.stormStrength * 0.85f);
}

#endif
