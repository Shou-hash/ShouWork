#include "Environment.hlsli"
#include "Effect.hlsli"

// 頂点バッファを使わず、粒の番号と経過時間だけから全ての粒の位置を計算する
ConstantBuffer<EffectData> gEffect : register(b0);

static const float kTau = 6.2831853f;
// 種類ごとの粒の数と寿命は EffectRenderer.cpp の kTypeInfos と揃える
static const float kWallSegments = 96.0f; // EffectRenderer.cpp の水の壁の粒数と同じ値

float Rand(float n)
{
    return frac(sin(n * 12.9898f) * 43758.5453f);
}

float3 RandomDirection(float a, float b)
{
    float y = a * 2.0f - 1.0f;
    float angle = b * kTau;
    float r = sqrt(saturate(1.0f - y * y));
    return float3(cos(angle) * r, y, sin(angle) * r);
}

// 粒1つ分の状態。half は面の半分の大きさ、axis は面の縦方向（0 ならカメラの上方向）
struct Particle
{
    float3 center;
    float2 halfSize;
    float3 axis;
    float4 color;
    uint shape;
    float softness;
    float roll;
};

// カメラの周りの箱の中を、世界に固定された位置で埋める
float3 WrapAroundCamera(float3 p, float3 box)
{
    return gEnv.cameraPosition + (frac((p - gEnv.cameraPosition) / box + 0.5f) - 0.5f) * box;
}

EffectVSOutput main(uint vertexId : SV_VertexID, uint id : SV_InstanceID)
{
    static const float2 kCorners[6] =
    {
        float2(-1, -1), float2(-1, 1), float2(1, -1),
        float2(1, -1), float2(-1, 1), float2(1, 1)
    };

    EffectVSOutput output;
    output.position = float4(0.0f, 0.0f, 0.0f, 0.0f); // 面積0 = 描かれない
    output.local = kCorners[vertexId];
    output.worldPosition = float3(0.0f, 0.0f, 0.0f);
    output.viewDepth = 1.0f;
    output.color = float4(0.0f, 0.0f, 0.0f, 0.0f);
    output.info = float4(0.0f, 0.0f, 0.0f, 0.1f);
    output.shape = kShapeGlow;

    const uint type = gEffect.type;
    const float S = gEffect.size;
    const float desert = DesertMask(gEffect.position);
    const float age = gEffect.age;

    // 水の壁: 円周を 96 枚の面でつなぐ
    if (type == kTypeWaterWall)
    {
        float radius = gEffect.direction.x * age;
        float fade = 1.0f - radius / max(gEffect.direction.y, 0.1f);
        if (fade <= 0.0f)
        {
            return output;
        }
        float angle = (id + (output.local.x * 0.5f + 0.5f)) / kWallSegments * kTau;
        float v = output.local.y * 0.5f + 0.5f;
        float2 dir = float2(cos(angle), sin(angle));
        float jag = EnvNoise(dir * 5.0f + gEffect.seed + age * 1.5f) * 0.9f + 0.55f;
        float height = S * jag * sqrt(fade) * saturate(age * 5.0f);
        float3 world = gEffect.position;
        world.xz += dir * (radius + v * v * height * 0.45f); // 上ほど進む向きへ倒れる
        world.y += v * height - 0.05f;
        output.position = mul(float4(world, 1.0f), gEnv.viewProj);
        output.viewDepth = output.position.w;
        output.worldPosition = world;
        output.local = float2(angle * max(radius, 1.0f), v);
        output.color = float4(gEffect.color, saturate(fade * 1.6f) * gEffect.strength);
        output.info = float4(gEffect.seed, 1.0f - fade, desert, 0.25f);
        output.shape = kShapeWall;
        return output;
    }

    // 蔓: 3本の細い蔓がねじれながら伸び、節の間から葉が開く
    static const uint kVineSegments = 40;
    if (type == kTypeVine && id < kVineSegments * 3)
    {
        if (age > gEffect.duration)
        {
            return output;
        }
        float vineLength = length(gEffect.direction);
        float3 dir = gEffect.direction / max(vineLength, 1e-3f);
        float3 sideA = normalize(cross(dir, float3(0.12f, 0.98f, 0.17f)));
        float3 sideB = cross(dir, sideA);
        uint strand = id / kVineSegments;
        float progress = saturate(gEffect.strength);
        float3 points[2];
        [unroll]
        for (int k = 0; k < 2; ++k)
        {
            float s = ((id % kVineSegments) + k) / (float) kVineSegments * progress;
            float turn = s * vineLength * 1.5f + strand * kTau / 3.0f;
            float spread = S * 0.11f * (0.25f + sin(s * 3.14159f));
            float whip = (1.0f - progress) * 0.5f * sin(s * 11.0f - age * 30.0f) * s; // 伸びる間は先端がしなる
            points[k] = gEffect.position + dir * (s * vineLength) + (sideA * cos(turn) + sideB * sin(turn)) * spread + sideB * whip;
        }
        float v = output.local.y * 0.5f + 0.5f;
        float3 center = lerp(points[0], points[1], v);
        float along = ((id % kVineSegments) + v) / (float) kVineSegments;
        float thickness = S * lerp(0.050f, 0.022f, along) * (strand == 0 ? 1.3f : 0.8f);
        float3 across = normalize(cross(points[1] - points[0] + dir * 1e-4f, gEnv.cameraPosition - center));
        float3 world = center + across * (output.local.x * thickness);
        output.position = mul(float4(world, 1.0f), gEnv.viewProj);
        output.viewDepth = output.position.w;
        output.worldPosition = world;
        output.local = float2(output.local.x, along * vineLength);
        output.color = float4(gEffect.color, 1.0f);
        output.info = float4(strand * 0.33f, along, 0.0f, 0.05f);
        output.shape = kShapeVine;
        return output;
    }

    // 風の輪: 進む向きに垂直な面に置く1枚の輪
    if (type == kTypeWindRing)
    {
        float n = age / 0.55f;
        if (n >= 1.0f)
        {
            return output;
        }
        float3 dir = normalize(gEffect.direction + float3(0.0f, 1e-4f, 0.0f));
        float3 sideA = normalize(cross(dir, abs(dir.y) > 0.9f ? float3(1.0f, 0.0f, 0.0f) : float3(0.0f, 1.0f, 0.0f)));
        float3 sideB = cross(dir, sideA);
        float radius = S * (0.25f + 1.0f * (1.0f - (1.0f - n) * (1.0f - n)));
        float3 world = gEffect.position + (sideA * output.local.x + sideB * output.local.y) * radius;
        output.position = mul(float4(world, 1.0f), gEnv.viewProj);
        output.viewDepth = output.position.w;
        output.worldPosition = world;
        output.color = float4(gEffect.color, gEffect.strength);
        output.info = float4(frac(gEffect.seed), n, desert, 0.15f);
        output.shape = kShapeRing;
        return output;
    }

    // 出し続ける種類は、粒ごとに生まれ直しながら一定の数を保つ
    float life = 1.0f;
    bool isContinuous = false;
    if (type == kTypeGather) { life = 0.75f; isContinuous = true; }
    else if (type == kTypeSandWind) { life = 1.3f; isContinuous = true; }
    else if (type == kTypeAura) { life = 1.7f; isContinuous = true; }
    else if (type == kTypeTrail) { life = 0.55f; isContinuous = true; }
    else if (type == kTypeBubbles) { life = 1.1f; isContinuous = true; }
    else if (type == kTypeEmbers) { life = 1.9f; isContinuous = true; }
    else if (type == kTypeLeaves) { life = 4.0f; isContinuous = true; }
    else if (type == kTypeLifeMotes) { life = 2.0f; isContinuous = true; }
    else if (type == kTypeLeafSpiral) { life = 0.6f; isContinuous = true; }

    float seed = gEffect.seed + id * 1.73f;
    float t = age;
    if (isContinuous)
    {
        float phase = age / life + Rand(seed + 5.1f);
        t = frac(phase) * life;
        float birth = age - t;
        if (birth < 0.0f || birth > gEffect.duration)
        {
            return output;
        }
        seed += floor(phase) * 7.31f;
    }
    float r0 = Rand(seed);
    float r1 = Rand(seed + 0.37f);
    float r2 = Rand(seed + 0.71f);
    float r3 = Rand(seed + 1.13f);

    Particle p;
    p.center = gEffect.position;
    p.halfSize = float2(0.05f, 0.05f);
    p.axis = float3(0.0f, 0.0f, 0.0f);
    p.color = float4(gEffect.color, 1.0f);
    p.shape = kShapeGlow;
    p.softness = 0.1f;
    p.roll = 0.0f;
    float n = saturate(t / life);

    if (type == kTypeWaterColumn)
    {
        bool isMist = id < 60;
        bool isSheet = id >= 60 && id < 190;
        float particleLife = isMist ? lerp(1.0f, 1.8f, r0) : lerp(0.9f, 2.0f, r0);
        n = t / particleLife;
        if (n >= 1.0f)
        {
            return output;
        }
        float angle = (id + r0) * 2.39996f;
        float2 outward = float2(cos(angle), sin(angle));
        float power = sqrt(S);
        float up = isMist ? lerp(1.0f, 4.0f, r1) : lerp(3.0f, 10.5f, r1 * r2 * 0.6f + r1 * 0.4f);
        float side = isMist ? lerp(0.8f, 3.2f, r2) : lerp(0.5f, 3.6f, r2 * r2) * (isSheet ? 0.7f : 1.0f);
        float3 velocity = float3(outward.x * side, up, outward.y * side) * power;
        float gravity = isMist ? 3.0f : 9.8f;
        p.center.xz += outward * lerp(0.1f, 0.9f, r3) * S;
        p.center += velocity * t;
        p.center.y -= 0.5f * gravity * t * t;
        if (p.center.y < gEffect.position.y - 0.15f)
        {
            return output;
        }
        float3 now = velocity - float3(0.0f, gravity * t, 0.0f);
        p.axis = now;
        if (isMist)
        {
            p.shape = kShapePuff;
            p.axis = float3(0.0f, 0.0f, 0.0f);
            p.roll = r3 * kTau + t * (r2 - 0.5f);
            p.halfSize = (0.45f + t * 1.5f) * power * lerp(0.7f, 1.3f, r3);
            p.color.a = 0.17f * (1.0f - n) * (1.0f - n) * saturate(t * 10.0f);
            p.color.rgb *= 0.8f;
            p.softness = 0.8f;
        }
        else if (isSheet)
        {
            p.shape = kShapeSheet;
            p.halfSize = float2(0.30f + t * 0.55f, 0.55f + t * 0.45f) * power * lerp(0.5f, 1.3f, r3);
            p.color.a = 0.85f * saturate((1.0f - n) * 1.5f);
            p.softness = 0.2f;
        }
        else
        {
            p.shape = kShapeDrop;
            float radius = lerp(0.010f, 0.055f, r3 * r3 * r3) * (0.6f + 0.4f * power);
            p.halfSize = float2(radius, radius * (1.0f + min(length(now), 9.0f) * 0.22f));
            p.color.a = 0.85f * saturate((1.0f - n) * 4.0f);
        }
    }
    else if (type == kTypeSparks)
    {
        float particleLife = lerp(0.35f, 1.0f, r0);
        n = t / particleLife;
        if (n >= 1.0f)
        {
            return output;
        }
        float3 velocity = normalize(RandomDirection(r1, r2) + gEffect.direction * 0.8f) * lerp(2.0f, 11.0f, r3 * r3) * S;
        float drag = (1.0f - exp(-3.0f * t)) / 3.0f;
        p.center += velocity * drag;
        p.center.y -= 2.6f * t * t;
        float3 now = velocity * exp(-3.0f * t) - float3(0.0f, 5.2f * t, 0.0f);
        p.axis = now;
        float radius = lerp(0.015f, 0.045f, r0) * (0.5f + 0.5f * S);
        p.halfSize = float2(radius, radius * (1.0f + length(now) * 0.55f));
        p.color.rgb *= 3.5f * (1.0f - n) * (1.0f - n);
    }
    else if (type == kTypeCotton)
    {
        float particleLife = lerp(0.9f, 2.0f, r0);
        n = t / particleLife;
        if (n >= 1.0f)
        {
            return output;
        }
        float3 velocity = normalize(RandomDirection(r1, r2) + gEffect.direction * 0.9f) * lerp(1.5f, 7.0f, r3) * S;
        p.center += velocity * (1.0f - exp(-4.0f * t)) / 4.0f;
        p.center.y -= 0.45f * t * t;
        p.center.xz += float2(sin(t * 3.0f + r0 * 9.0f), cos(t * 2.6f + r1 * 9.0f)) * 0.08f * t;
        p.shape = kShapePuff;
        p.roll = r2 * kTau + t * (r3 - 0.5f) * 3.0f;
        p.halfSize = lerp(0.07f, 0.24f, r2 * r2) * S * (0.6f + 0.4f * saturate(t * 6.0f));
        p.color.a = 0.95f * saturate((1.0f - n) * 2.5f);
        p.softness = 0.05f;
    }
    else if (type == kTypeGather)
    {
        float3 dir = RandomDirection(r0, r1);
        float spin = (1.0f - n) * 2.6f;
        float s, c;
        sincos(spin, s, c);
        dir = float3(dir.x * c - dir.z * s, dir.y, dir.x * s + dir.z * c);
        float pull = 1.0f - n * n;
        p.center += dir * (pull * S * lerp(0.7f, 1.3f, r2));
        p.axis = dir;
        float radius = lerp(0.012f, 0.035f, r3);
        p.halfSize = float2(radius, radius * (1.5f + n * 6.0f));
        p.color.rgb *= 2.8f * smoothstep(0.0f, 0.35f, n) * saturate((1.0f - n) * 6.0f);
    }
    else if (type == kTypeSandWind)
    {
        float3 toCamera = gEnv.cameraPosition - gEnv.stormCenter;
        float2 inward = -normalize(toCamera.xz + float2(1e-3f, 0.0f));
        float3 wind = normalize(float3(-inward.y + inward.x * 0.25f, 0.06f, inward.x + inward.y * 0.25f));
        float3 box = float3(22.0f, 9.0f, 22.0f);
        float3 start = float3(r0, r1 * r1, r2) * box * 7.0f;
        p.center = WrapAroundCamera(start + wind * (t * lerp(9.0f, 17.0f, r3)) + float3(0.0f, sin(t * 7.0f + r0 * 20.0f) * 0.25f, 0.0f), box);
        float distanceToCamera = length(p.center - gEnv.cameraPosition);
        float fade = smoothstep(0.6f, 2.5f, distanceToCamera) * smoothstep(10.5f, 7.5f, distanceToCamera) * step(gEnv.waterY, p.center.y);
        p.axis = wind;
        p.shape = kShapeGrain;
        float radius = lerp(0.004f, 0.013f, r3 * r3);
        p.halfSize = float2(radius, radius * lerp(7.0f, 18.0f, r1));
        // 一部は大きな砂の帯にする
        if (id % 24 == 0)
        {
            p.shape = kShapePuff;
            p.halfSize = float2(0.8f, 2.4f) * lerp(0.7f, 1.4f, r2);
            fade *= 0.16f;
            p.softness = 1.5f;
        }
        p.color.a = fade * sin(n * 3.14159f) * gEnv.stormStrength * gEffect.strength;
    }
    else if (type == kTypeDust)
    {
        float particleLife = lerp(1.0f, 2.2f, r0);
        n = t / particleLife;
        if (n >= 1.0f)
        {
            return output;
        }
        float angle = (id + r1) * 2.39996f;
        float travel = (1.0f - exp(-2.6f * t)) / 2.6f;
        p.center.xz += float2(cos(angle), sin(angle)) * (travel * lerp(2.5f, 6.0f, r2) * S);
        p.center.y += (0.25f + travel * lerp(0.3f, 1.6f, r3)) * S;
        p.shape = kShapePuff;
        p.roll = r3 * kTau + t * (r2 - 0.5f) * 0.8f;
        p.halfSize = lerp(0.35f, 1.35f, 1.0f - exp(-2.0f * t)) * S * lerp(0.7f, 1.3f, r3);
        p.color.a = gEffect.strength * 0.36f * (1.0f - n) * (1.0f - n) * saturate(t * 12.0f);
        p.softness = 0.7f * S;
    }
    else if (type == kTypeAura)
    {
        float angle = r0 * kTau + t * lerp(1.6f, 3.4f, r1);
        float radius = S * lerp(0.65f, 1.15f, r2) * (1.0f - 0.35f * n);
        p.center += float3(cos(angle) * radius, lerp(-0.1f, 0.3f, r3) * S + n * n * S * 2.0f, sin(angle) * radius);
        p.axis = float3(-sin(angle), 0.9f * n + 0.15f, cos(angle));
        float thickness = lerp(0.012f, 0.045f, r3 * r3) * (0.5f + 0.35f * S);
        p.halfSize = float2(thickness, thickness * 4.5f);
        p.color.rgb *= 2.6f * sin(n * 3.14159f) * gEffect.strength;
    }
    else if (type == kTypeTrail)
    {
        float3 spread = RandomDirection(r0, r1);
        p.center += -gEffect.direction * t + spread * (S * (0.25f + n * 0.75f));
        p.halfSize = S * lerp(0.10f, 0.34f, r2) * (1.0f - n * 0.8f);
        p.color.rgb *= 1.6f * (1.0f - n) * (1.0f - n);
        if (id % 3 == 0)
        {
            // 黒ずんだ煙を混ぜて、光だけの尾より重く見せる
            p.shape = kShapePuff;
            p.roll = r3 * kTau + t * 3.0f;
            p.halfSize *= 1.9f;
            p.color = float4(gEffect.color * 0.10f + 0.02f, 0.30f * (1.0f - n));
        }
    }
    else if (type == kTypeBubbles)
    {
        float angle = r0 * kTau;
        float radius = sqrt(r1) * S;
        p.center.xz += float2(cos(angle), sin(angle)) * radius;
        p.center.y += lerp(-0.05f, 0.08f, n);
        p.shape = kShapeDrop;
        p.halfSize = lerp(0.03f, 0.15f, r2 * r2) * smoothstep(0.0f, 0.6f, n) * (n > 0.94f ? 1.5f : 1.0f);
        p.color.a = 0.75f * saturate((1.0f - n) * 9.0f) * gEffect.strength;
    }
    else if (type == kTypeEmbers)
    {
        float3 start = float3(r0 * 2.0f - 1.0f, r1 * 1.7f, r2 * 2.0f - 1.0f) * S;
        start.xz *= 0.75f;
        p.center += start;
        p.center.y += t * lerp(0.7f, 2.3f, r3);
        p.center.xz += float2(sin(t * 2.3f + r1 * 20.0f), cos(t * 1.9f + r0 * 20.0f)) * 0.35f * n;
        if (id % 5 == 0)
        {
            p.shape = kShapePuff;
            p.roll = r3 * kTau + t;
            p.halfSize = lerp(0.25f, 0.9f, n) * (0.4f + 0.3f * S);
            p.color = float4(0.03f, 0.022f, 0.03f, 0.30f * sin(n * 3.14159f) * gEffect.strength);
            p.softness = 0.5f;
        }
        else
        {
            p.halfSize = lerp(0.015f, 0.055f, r3 * r3);
            float flicker = 0.6f + 0.4f * sin(age * 21.0f + r0 * 40.0f);
            p.color.rgb *= 4.0f * (1.0f - n) * flicker * saturate(n * 8.0f) * gEffect.strength;
        }
    }
    else if (type == kTypeLeaves)
    {
        float3 box = float3(26.0f, 11.0f, 26.0f);
        float2 away = normalize(gEnv.cameraPosition.xz - gEffect.position.xz + float2(1e-3f, 0.0f));
        float3 drift = float3(away.x * 1.6f, -lerp(0.8f, 1.8f, r3), away.y * 1.6f);
        float3 start = float3(r0, r1, r2) * box * 5.0f;
        p.center = WrapAroundCamera(start + drift * t + float3(sin(t * 2.7f + r0 * 30.0f), 0.0f, cos(t * 2.2f + r1 * 30.0f)) * 0.45f, box);
        float distanceToCamera = length(p.center - gEnv.cameraPosition);
        p.shape = kShapeLeaf;
        p.roll = r2 * kTau + t * lerp(-4.0f, 4.0f, r1);
        float flip = abs(cos(t * lerp(2.0f, 5.0f, r0) + r1 * 9.0f));
        p.halfSize = float2(0.05f * (0.25f + 0.75f * flip), 0.085f) * lerp(0.7f, 1.5f, r3);
        p.color.a = sin(n * 3.14159f) * smoothstep(0.5f, 1.5f, distanceToCamera) * smoothstep(13.0f, 9.0f, distanceToCamera)
            * step(gEnv.waterY, p.center.y) * DesertMask(p.center);
    }
    else if (type == kTypeLifeMotes)
    {
        float angle = r0 * kTau;
        float radius = sqrt(r1) * S * saturate(0.25f + age * 1.4f);
        p.center.xz += float2(cos(angle), sin(angle)) * radius;
        p.center.y += n * lerp(0.5f, 3.2f, r2 * r2);
        p.center.xz += float2(sin(t * 2.1f + r3 * 20.0f), cos(t * 1.7f + r0 * 20.0f)) * 0.25f * n;
        p.halfSize = lerp(0.014f, 0.050f, r3 * r3);
        float twinkle = 0.65f + 0.35f * sin(age * 9.0f + r1 * 40.0f);
        p.color.rgb = lerp(gEffect.color, float3(0.45f, 1.0f, 0.35f), step(0.5f, r2)) * (3.0f * sin(n * 3.14159f) * twinkle * gEffect.strength);
    }
    else if (type == kTypeSprouts)
    {
        // 中心から外へ順に芽吹き、しばらく揺れてから光に溶ける
        float radius = (0.35f + sqrt(r1) * 2.3f) * S;
        float angle = r0 * kTau;
        float growTime = t - radius * 0.16f;
        float particleLife = lerp(1.9f, 2.5f, r2);
        if (growTime <= 0.0f || growTime > particleLife)
        {
            return output;
        }
        n = growTime / particleLife;
        float2 outward = float2(cos(angle), sin(angle));
        float grow = 1.0f - exp(-growTime * 7.0f) * cos(growTime * 9.0f); // 勢い余って少し伸びすぎてから戻る
        float height = lerp(0.07f, 0.27f, r3 * r3) * S * grow;
        float sway = sin(gEnv.time * 3.0f + r0 * 20.0f) * 0.12f;
        p.axis = normalize(float3(outward.x * (0.35f + sway), 1.0f, outward.y * (0.35f + sway)));
        p.center.xz += outward * radius;
        p.center += p.axis * height;
        p.halfSize = float2(0.016f + height * 0.07f, height);
        p.shape = kShapeBlade;
        p.color = float4(gEffect.color, saturate((1.0f - n) * 3.0f));
        p.softness = 0.04f;
        if (id % 5 == 0)
        {
            // 先に小さな光の花を付ける
            p.center += p.axis * height;
            p.axis = float3(0.0f, 0.0f, 0.0f);
            p.shape = kShapeGlow;
            p.halfSize = 0.055f * S * saturate(growTime * 2.0f - 0.5f);
            p.color = float4(lerp(float3(1.0f, 0.5f, 0.65f), float3(1.0f, 0.85f, 0.4f), r2) * (1.8f * (1.0f - n)), 1.0f);
        }
    }
    else if (type == kTypeLeafSpiral)
    {
        float3 dir = normalize(gEffect.direction + float3(0.0f, 1e-4f, 0.0f));
        float3 sideA = normalize(cross(dir, abs(dir.y) > 0.9f ? float3(1.0f, 0.0f, 0.0f) : float3(0.0f, 1.0f, 0.0f)));
        float3 sideB = cross(dir, sideA);
        float turn = (id % 3) * kTau / 3.0f + age * 13.0f - t * 8.0f + r0 * 0.9f;
        float radius = S * lerp(0.75f, 1.1f, r1) * (0.55f + 0.75f * n);
        p.center += -gEffect.direction * (t * 7.0f) + (sideA * cos(turn) + sideB * sin(turn)) * radius;
        p.shape = kShapeFreshLeaf;
        p.roll = r2 * kTau + t * 9.0f;
        float flip = abs(cos(t * 11.0f + r1 * 9.0f));
        p.halfSize = float2(0.045f * (0.3f + 0.7f * flip), 0.085f) * lerp(0.6f, 1.3f, r3);
        p.color = float4(gEffect.color * lerp(0.7f, 1.6f, r1), saturate(sin(n * 3.14159f) * 2.0f) * saturate(gEffect.strength));
        if (id % 4 == 0)
        {
            p.shape = kShapeGlow;
            p.axis = dir;
            p.halfSize = float2(0.022f, 0.16f);
            p.color = float4(float3(0.42f, 1.0f, 0.34f) * (2.4f * (1.0f - n)), 1.0f);
        }
    }
    else if (type == kTypeLeafBurst)
    {
        float particleLife = lerp(0.8f, 1.7f, r0);
        n = t / particleLife;
        if (n >= 1.0f)
        {
            return output;
        }
        float3 velocity = normalize(RandomDirection(r1, r2) + gEffect.direction * 0.9f) * lerp(1.5f, 6.5f, r3) * S;
        p.center += velocity * (1.0f - exp(-3.5f * t)) / 3.5f;
        p.center.y -= 0.9f * t * t;
        p.center.xz += float2(sin(t * 5.0f + r0 * 9.0f), cos(t * 4.3f + r1 * 9.0f)) * 0.10f * t;
        p.shape = kShapeFreshLeaf;
        p.roll = r2 * kTau + t * lerp(-9.0f, 9.0f, r1);
        float flip = abs(cos(t * lerp(5.0f, 10.0f, r0) + r1 * 9.0f));
        p.halfSize = float2(0.055f * (0.3f + 0.7f * flip), 0.10f) * lerp(0.6f, 1.4f, r3);
        p.color = float4(gEffect.color * lerp(0.7f, 1.7f, r2), saturate((1.0f - n) * 3.0f));
    }
    else if (type == kTypeVine)
    {
        // 蔓の葉: 蔓の先が通り過ぎた所から順に開く
        float s = r0 * 0.96f;
        float open = saturate((saturate(gEffect.strength) - s) * 6.0f);
        if (age > gEffect.duration || open <= 0.0f)
        {
            return output;
        }
        float vineLength = length(gEffect.direction);
        float3 dir = gEffect.direction / max(vineLength, 1e-3f);
        float3 outward = normalize(cross(dir, RandomDirection(r1, r2)));
        p.center += dir * (s * vineLength) + outward * (S * 0.13f);
        p.axis = outward + dir * 0.6f;
        p.shape = kShapeFreshLeaf;
        p.halfSize = float2(0.07f, 0.12f) * (S * open * lerp(0.7f, 1.3f, r3));
        p.color = float4(float3(0.16f, 0.42f, 0.09f) * lerp(0.8f, 1.6f, r3), 1.0f);
    }
    else if (type == kTypeOrb)
    {
        if (age > gEffect.duration)
        {
            return output;
        }
        p.shape = kShapeOrb;
        p.halfSize = S * 2.4f;
        p.color.a = gEffect.strength;
        p.softness = 0.6f * S;
    }
    else // kTypeFlash
    {
        n = t / 0.38f;
        if (n >= 1.0f)
        {
            return output;
        }
        p.shape = kShapeFlash;
        p.roll = gEffect.seed;
        p.halfSize = S * (1.0f + 1.6f * sqrt(n));
        p.color.rgb *= 3.0f;
        p.softness = 0.5f * S;
    }

    if (p.color.a <= 0.002f)
    {
        return output;
    }

    // 面をカメラへ向ける。axis があれば縦をその向きに合わせる
    float3 toCamera = normalize(gEnv.cameraPosition - p.center);
    float3 axisY;
    if (dot(p.axis, p.axis) > 1e-6f)
    {
        float3 along = p.axis - toCamera * dot(p.axis, toCamera);
        axisY = normalize(along + cross(toCamera, float3(0.3f, 0.5f, 0.1f)) * 1e-3f);
    }
    else
    {
        float3 right = normalize(cross(float3(0.0f, 1.0f, 0.001f), toCamera));
        float3 up = cross(toCamera, right);
        float s, c;
        sincos(p.roll, s, c);
        axisY = up * c + right * s;
    }
    float3 axisX = normalize(cross(axisY, toCamera));
    float3 world = p.center + axisX * (output.local.x * p.halfSize.x) + axisY * (output.local.y * p.halfSize.y);
    output.position = mul(float4(world, 1.0f), gEnv.viewProj);
    output.viewDepth = output.position.w;
    output.worldPosition = world;
    output.color = p.color;
    output.info = float4(r3, n, desert, p.softness);
    output.shape = p.shape;
    return output;
}
