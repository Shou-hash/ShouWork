#include "Particle.hlsli"

struct ParticleCSConstant
{
    float4x4 viewProjection;
    float4x4 billboard;
    float3 emitterPos;
    float deltaTime;
    float3 acceleration;
    uint maxParticles;
    float3 fieldMin;
    float pad0;
    float3 fieldMax;
    float pad1;

    // ---- ここから追加(C++側 ParticleCSConstant と同じ並び) ----
    uint mode;
    uint frame;
    uint activeCount;
    uint reset;
    float screenW;
    float screenH;
    float mouseX;
    float mouseY;
    float mouseRadius;
    float mouseForce;
    float mouseDown;
    float time;
    float4 colorA;
    float4 colorB;
    float sizeMin;
    float sizeMax;
    float lifeMin;
    float lifeMax;
    float speedMin;
    float speedMax;
    float wind;
    float turbulence;
    float stretch;
    float tornado;
    float mouseVelX;
    float mouseVelY;

   // ---- 3Dモデル化後の当たり判定用パラメータ ----
    float3 colliderSphereCenter;
    float colliderSphereRadius;
    float3 colliderAABBMin;
    float particleRadius;
    float3 colliderAABBMax;
    float restitution;
    float groundY;
    uint collisionFlags; // bit0: Sphere, bit1: AABB, bit2: Ground
    float2 pad2;

   // ---- 砂漠モードの3Dモデル当たり判定用パラメータ ----
    float2 modelColliderCenter;
    float modelColliderRadius;
    uint modelColliderActive;

    // ---- 砂漠モードの3D空間マウス用パラメータ ----
    float3 desertMouseWorldPos;
    float desertMouseActive;
};

ConstantBuffer<ParticleCSConstant> gCSConstant : register(b0);
RWStructuredBuffer<ParticleForGPU> gParticles : register(u0);
RWStructuredBuffer<uint> gHitCounter : register(u1);

// GPU用の簡易ハッシュ（疑似乱数）関数
float Hash(uint seed)
{
    seed = (seed ^ 61) ^ (seed >> 16);
    seed *= 9;
    seed = seed ^ (seed >> 4);
    seed *= 0x27d4eb2d;
    seed = seed ^ (seed >> 15);
    return float(seed) / 4294967295.0f;
}

// 粒ごと・フレームごとに変わる乱数 (0~1)
float Rand(uint index, uint salt)
{
    return Hash(index * 7919u + salt * 104729u + gCSConstant.frame * 2654435761u);
}

// 粒固有の固定乱数 (0~1)
float FixedRand(uint index, uint salt)
{
    return Hash(index * 16127u + salt * 31337u + 1337u);
}

// 2D空間バリューノイズ（気流のうねり生成用）
float Hash2D(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

float Noise2D(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0f - 2.0f * f);

    float a = Hash2D(i);
    float b = Hash2D(i + float2(1.0f, 0.0f));
    float c = Hash2D(i + float2(0.0f, 1.0f));
    float d = Hash2D(i + float2(1.0f, 1.0f));

    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

// 空気の渦・気流ベクトル（空間的に連続したうねりを作る）
float2 SampleAirFlow(float2 pos, float t)
{
    float2 uv = float2(pos.x * 0.0028f - t * 0.55f, pos.y * 0.0042f);
    float n1 = Noise2D(uv) * 2.0f - 1.0f;
    float n2 = Noise2D(uv * 2.15f + float2(13.7f, -7.3f)) * 2.0f - 1.0f;
    return float2(n1 * 0.6f + n2 * 0.4f, n1 * 0.8f - n2 * 0.5f);
}

// 砂丘の地表高さ（画面下部に緩やかな起伏を作る）
float GetDuneSurfaceY(float x, float W, float H)
{
    float nx = x / max(W, 1.0f);
    float dune1 = sin(nx * 6.283185f * 1.35f + 0.6f) * 18.0f;
    float dune2 = sin(nx * 6.283185f * 3.1f - 1.1f) * 7.0f;
    return H - 62.0f - dune1 - dune2;
}

// 粒ごとの目標堆積Y座標
float GetParticleDepositY(uint index, float x, float W, float H)
{
    float surfaceY = GetDuneSurfaceY(x, W, H);
    float depth = FixedRand(index, 13) * 58.0f;
    return min(surfaceY + depth, H - 3.0f);
}

// 砂漠パーティクルの層判定 (0:巨大砂煙, 1:中層砂塵の帯, 2:飛翔砂粒, 3:地面の堆積砂)
uint GetDesertLayer(uint index)
{
    float r = float(index) / max(float(gCSConstant.activeCount), 1.0f);
    if (r < 0.16f)
        return 0u;
    if (r < 0.40f)
        return 1u;
    if (r < 0.74f)
        return 2u;
    return 3u;
}

// 3D空気の渦・気流ベクトル（空間的に連続したうねりを作る）
float3 SampleAirFlow3D(float3 pos, float t)
{
    float2 uvXY = float2(pos.x * 0.16f - t * 0.55f, pos.y * 0.24f + pos.z * 0.11f);
    float2 uvZY = float2(pos.z * 0.16f - t * 0.35f, pos.y * 0.22f - pos.x * 0.09f);
    float n1 = Noise2D(uvXY) * 2.0f - 1.0f;
    float n2 = Noise2D(uvXY * 2.15f + float2(13.7f, -7.3f)) * 2.0f - 1.0f;
    float n3 = Noise2D(uvZY) * 2.0f - 1.0f;
    return float3(n1 * 0.6f + n2 * 0.4f, n1 * 0.7f - n2 * 0.45f, n3 * 0.65f + n2 * 0.35f);
}

// 3D砂丘の地表高さ（XZ平面に緩やかな砂丘の起伏を作る）
float GetDuneSurfaceY3D(float x, float z)
{
    float dune1 = sin(x * 0.24f + z * 0.12f + 0.6f) * 0.75f;
    float dune2 = cos(z * 0.31f - x * 0.09f - 0.8f) * 0.45f;
    float ripple = sin(x * 1.15f + z * 0.65f) * 0.08f;
    return gCSConstant.groundY + 0.65f + dune1 + dune2 + ripple;
}

// 粒ごとの目標堆積Y座標（3D空間用）
float GetParticleDepositY3D(uint index, float x, float z)
{
    float surfaceY = GetDuneSurfaceY3D(x, z);
    float depth = FixedRand(index, 13) * 0.85f;
    return max(surfaceY - depth, gCSConstant.groundY - 0.4f);
}

// 花びらパーティクルの層判定 (0:遠景のぼかし・光の粒, 1:空中を舞う花びら, 2:地面に積もる花びら)
uint GetPetalLayer(uint index)
{
    float r = float(index) / max(float(gCSConstant.activeCount), 1.0f);
    if (r < 0.16f)
        return 0u;
    if (r < 0.72f)
        return 1u;
    return 2u;
}

// 花びらの地表高さ（画面下部に緩やかな花びらの絨毯を作る）
float GetPetalGroundY(uint index, float x, float W, float H)
{
    float nx = x / max(W, 1.0f);
    float wave = sin(nx * 6.283185f * 1.8f + 0.4f) * 8.0f + cos(nx * 6.283185f * 4.2f) * 4.0f;
    float surfaceY = H - 34.0f - wave;
    float depth = FixedRand(index, 31) * 32.0f;
    return min(surfaceY + depth, H - 3.0f);
}

// 嵐パーティクルの層判定 (0:低空の霧・雨雲, 1:奥の細かい霧雨, 2:手前の豪雨・波紋)
uint GetStormLayer(uint index)
{
    float r = float(index) / max(float(gCSConstant.activeCount), 1.0f);
    if (r < 0.10f)
        return 0u;
    if (r < 0.45f)
        return 1u;
    return 2u;
}

// 雪景色パーティクルの層判定 (0:遠景のボケ雪・冷気, 1:空中を舞う雪の結晶・綿雪, 2:地面に積もる雪原)
uint GetSnowLayer(uint index)
{
    float r = float(index) / max(float(gCSConstant.activeCount), 1.0f);
    if (r < 0.15f)
        return 0u;
    if (r < 0.74f)
        return 1u;
    return 2u;
}

// 雪原の地表高さ（画面下部に緩やかな雪の起伏を作る）
float GetSnowGroundY(uint index, float x, float W, float H)
{
    float nx = x / max(W, 1.0f);
    float drift1 = sin(nx * 6.283185f * 1.2f + 0.3f) * 14.0f;
    float drift2 = cos(nx * 6.283185f * 2.8f - 0.7f) * 6.0f;
    float surfaceY = H - 46.0f - drift1 - drift2;
    float depth = FixedRand(index, 51) * 44.0f;
    return min(surfaceY + depth, H - 3.0f);
}

// サイバーパンクパーティクルの層判定 (0:遠景ネオンオーブ・走査光, 1:デジタルコードレイン, 2:サイバーHUDレティクル)
uint GetCyberLayer(uint index)
{
    float r = float(index) / max(float(gCSConstant.activeCount), 1.0f);
    if (r < 0.14f)
        return 0u;
    if (r < 0.72f)
        return 1u;
    return 2u;
}

// サイバーパンク用のネオンカラー生成（シアン・マゼンタ・サイバーライム・エレクトリックゴールド）
float3 GetCyberNeonColor(uint index, float r)
{
    if (index % 11u == 0u)
    {
        return float3(0.15f, 1.00f, 0.58f);
    }
    if (index % 17u == 0u)
    {
        return float3(1.00f, 0.88f, 0.18f);
    }
    return (r < 0.52f) ? gCSConstant.colorA.rgb : gCSConstant.colorB.rgb;
}

// 3Dモデルパーティクルの当たり判定（球体・AABB・床面）
void Resolve3DCollision(inout ParticleForGPU p)
{
    bool hit = false;
    float r = gCSConstant.particleRadius * max(p.scale.x, max(p.scale.y, p.scale.z));

    // 1. 球体コライダーとの当たり判定
    if ((gCSConstant.collisionFlags & 1u) != 0u)
    {
        float3 diff = p.position - gCSConstant.colliderSphereCenter;
        float dist = length(diff);
        float minDist = r + gCSConstant.colliderSphereRadius;
        if (dist < minDist)
        {
            float3 n = (dist > 1e-5f) ? (diff / dist) : float3(0.0f, 1.0f, 0.0f);
            p.position = gCSConstant.colliderSphereCenter + n * minDist;
            float vn = dot(p.velocity, n);
            if (vn < 0.0f)
            {
                p.velocity -= (1.0f + gCSConstant.restitution) * vn * n;
            }
            hit = true;
        }
    }

    // 2. AABBコライダーとの当たり判定
    if ((gCSConstant.collisionFlags & 2u) != 0u)
    {
        float3 closest = clamp(p.position, gCSConstant.colliderAABBMin, gCSConstant.colliderAABBMax);
        float3 diff = p.position - closest;
        float dist = length(diff);
        if (dist < r)
        {
            float3 n = (dist > 1e-5f) ? (diff / dist) : float3(0.0f, 1.0f, 0.0f);
            p.position = closest + n * r;
            float vn = dot(p.velocity, n);
            if (vn < 0.0f)
            {
                p.velocity -= (1.0f + gCSConstant.restitution) * vn * n;
            }
            hit = true;
        }
    }

    // 3. 床面コライダーとの当たり判定
    if ((gCSConstant.collisionFlags & 4u) != 0u)
    {
        if (p.position.y - r < gCSConstant.groundY)
        {
            p.position.y = gCSConstant.groundY + r;
            if (p.velocity.y < 0.0f)
            {
                p.velocity.y = -p.velocity.y * gCSConstant.restitution;
                p.velocity.xz *= 0.92f;
            }
            hit = true;
        }
    }

    // 衝突時は色変化とヒットカウンタ加算
    if (hit)
    {
        p.color.rgb = lerp(p.color.rgb, float3(1.0f, 0.35f, 0.15f), 0.7f);
        InterlockedAdd(gHitCounter[0], 1u);
    }
}

// 3D空間の砂漠パーティクルに対するマウス気流干渉
void ApplyDesertMouse3D(inout ParticleForGPU p)
{
    if (gCSConstant.desertMouseActive < 0.5f)
        return;

    float3 mouse = gCSConstant.desertMouseWorldPos;
    float3 d = p.position - mouse;
    float dist = length(d);
    float r = gCSConstant.mouseRadius;
    if (dist >= r)
        return;

    float3 dir = dist > 0.001f ? d / dist : float3(0.0f, 1.0f, 0.0f);
    float k = 1.0f - dist / r;
    float power = k * k * gCSConstant.mouseForce * (1.0f + gCSConstant.mouseDown * 2.5f);

    float3 tangent = normalize(float3(-dir.z, 0.25f, dir.x) + float3(1e-4f, 0.0f, 0.0f));
    float side = (d.z >= 0.0f) ? 1.0f : -1.0f;
    float3 flow = dir * 0.55f + tangent * side * 0.75f + float3(0.15f, 0.65f, 0.0f);
    p.velocity += flow * power * gCSConstant.deltaTime;
}

// 3D空間に貯まっている砂場に対するマウスの反応（移動すると砂が舞い散る）
void ApplyMouseToSettledSand(inout ParticleForGPU p, uint index)
{
    if (gCSConstant.desertMouseActive < 0.5f)
        return;

    float3 mouse = gCSConstant.desertMouseWorldPos;
    float3 d = p.position - mouse;
    float dist = length(d);
    float r = gCSConstant.mouseRadius * 0.95f;
    if (dist >= r)
        return;

    float2 mouseVel = float2(gCSConstant.mouseVelX, gCSConstant.mouseVelY);
    float mouseSpeed = length(mouseVel);
    float k = 1.0f - dist / r;

    // マウスが砂場で動いたとき、またはクリック中に砂を巻き上げる
    float triggerSpeed = (gCSConstant.mouseDown > 0.5f) ? 0.1f : 0.6f;
    if (mouseSpeed > triggerSpeed || gCSConstant.mouseDown > 0.5f)
    {
        float3 dir = dist > 0.001f ? d / dist : float3(0.0f, 1.0f, 0.0f);
        float boost = 1.0f + gCSConstant.mouseDown * 1.6f;
        float kick = clamp(mouseSpeed * 0.55f, 2.0f, 9.5f) * k * boost;

        // 堆積状態を解除して空中へ舞い上げる
        p.pad = 1.6f + FixedRand(index, 9) * 0.35f;
        p.velocity.x = mouseVel.x * 0.5f * k + dir.x * kick + (Rand(index, 14) - 0.35f) * 3.5f;
        p.velocity.y = abs(kick) * lerp(0.55f, 1.15f, Rand(index, 15)) + 1.6f;
        p.velocity.z = dir.z * kick + (Rand(index, 29) - 0.5f) * 3.5f;
        p.position.y += 0.08f;

        // 舞い上がる砂粒の見た目に切り替え
        float grainSize = lerp(0.06f, 0.14f, FixedRand(index, 16));
        p.scale = float3(grainSize * 2.2f, grainSize, 0.88f);
        p.currentTime = min(p.currentTime, p.lifeTime * 0.4f);
    }
}

// 砂漠パーティクルとplayerモデルの3D当たり判定（衝突時の押し戻し・反射・巻き上げ・色反応）
void ApplyDesertModelCollision(inout ParticleForGPU p, uint index, uint layer)
{
    if (gCSConstant.modelColliderActive == 0u || gCSConstant.colliderSphereRadius <= 0.0f)
        return;

    float3 center = gCSConstant.colliderSphereCenter;
    float r = gCSConstant.colliderSphereRadius;
    float3 diff = p.position - center;
    float dist = length(diff);

    // 地面に堆積中の砂がplayerモデルに接触したら舞い上げる
    if (layer >= 2u && p.pad < 1.51f)
    {
        float settledRange = r * 1.25f;
        if (dist < settledRange)
        {
            float3 n = (dist > 0.001f) ? (diff / dist) : float3(0.0f, 1.0f, 0.0f);
            float kick = lerp(2.8f, 6.8f, Rand(index, 26));
            p.position = center + n * (settledRange + 0.05f);
            p.velocity.x = n.x * kick + (Rand(index, 27) - 0.35f) * 2.5f;
            p.velocity.y = abs(kick) * lerp(0.55f, 1.15f, Rand(index, 28)) + 1.4f;
            p.velocity.z = n.z * kick + (Rand(index, 30) - 0.5f) * 2.5f;

            float grainSize = lerp(0.06f, 0.14f, FixedRand(index, 16));
            p.scale = float3(grainSize * 2.3f, grainSize, 0.92f);
            p.color.rgb = lerp(p.color.rgb, float3(1.0f, 0.86f, 0.52f), 0.75f);
            p.pad = 1.6f + FixedRand(index, 9) * 0.35f;
            p.currentTime = min(p.currentTime, p.lifeTime * 0.35f);
            InterlockedAdd(gHitCounter[0], 1u);
        }
        return;
    }

    // 飛翔中の砂粒・砂塵との3D球体当たり判定
    float grainRadius = (layer >= 2u) ? max(p.scale.y * 0.5f, 0.04f) : (p.scale.y * 0.25f);
    float minDist = r + grainRadius;
    if (dist >= minDist)
        return;

    float3 n = (dist > 0.001f) ? (diff / dist) : float3(0.0f, 1.0f, 0.0f);
    float3 tangent = normalize(float3(-n.z, 0.15f, n.x) + float3(1e-4f, 0.0f, 0.0f));
    float side = (diff.z >= 0.0f) ? 1.0f : -1.0f;

    // モデル境界の外側へ押し戻す
    p.position = center + n * minDist;

    float vn = dot(p.velocity, n);
    if (vn < 0.0f)
    {
        if (layer >= 2u)
        {
            // 砂粒はモデル表面で跳ね返りつつ側面へ弾け飛ぶ
            float bounce = max(gCSConstant.restitution, 0.55f);
            p.velocity -= (1.0f + bounce) * vn * n;
            p.velocity += tangent * side * abs(vn) * 0.45f;
        }
        else
        {
            // 砂煙・砂塵はモデルを回り込む3D気流に変化する
            p.velocity -= vn * n;
            p.velocity += (n * 1.2f + tangent * side * 2.6f) * gCSConstant.deltaTime * 12.0f;
        }
    }

    // 衝突したパーティクルに反応を反映（ハイライト砂金色へ変化＋アルファ強調）
    p.color.rgb = lerp(p.color.rgb, float3(1.0f, 0.84f, 0.48f), (layer >= 2u) ? 0.85f : 0.45f);
    p.scale.z = min(p.scale.z * 1.15f, 0.98f);
    InterlockedAdd(gHitCounter[0], 1u);
}

// 2D画面座標パーティクルに対するマウス気流干渉（モード2~5用）
void ApplyMouse(inout ParticleForGPU p, float scale, bool upwardLift)
{
    if (gCSConstant.mouseX <= -5000.0f)
        return;

    float2 mouse = float2(gCSConstant.mouseX, gCSConstant.mouseY);
    float2 d = p.position.xy - mouse;
    float dist = length(d);
    float r = gCSConstant.mouseRadius;
    if (dist >= r)
        return;

    float2 dir = dist > 0.001f ? d / dist : float2(0.0f, -1.0f);
    float k = 1.0f - dist / r;
    float power = k * k * gCSConstant.mouseForce * scale * (1.0f + gCSConstant.mouseDown * 2.2f);
    float2 lift = upwardLift ? float2(0.0f, -0.35f) : float2(0.0f, 0.0f);
    p.velocity.xy += (dir + lift) * power * gCSConstant.deltaTime;
}

// 地面に積もった花びらに対するマウスの反応（移動すると花びらが舞い上がる）
void ApplyMouseToSettledPetals(inout ParticleForGPU p, uint index)
{
    float2 mouse = float2(gCSConstant.mouseX, gCSConstant.mouseY);
    float2 d = p.position.xy - mouse;
    float dist = length(d);
    float r = gCSConstant.mouseRadius * 0.9f;
    if (dist >= r)
        return;

    float2 mouseVel = float2(gCSConstant.mouseVelX, gCSConstant.mouseVelY);
    float mouseSpeed = length(mouseVel);
    float k = 1.0f - dist / r;

    float triggerSpeed = (gCSConstant.mouseDown > 0.5f) ? 5.0f : 30.0f;
    if (mouseSpeed > triggerSpeed || gCSConstant.mouseDown > 0.5f)
    {
        float2 dir = dist > 0.001f ? d / dist : float2(0.0f, -1.0f);
        float boost = 1.0f + gCSConstant.mouseDown * 1.4f;
        float kick = clamp(mouseSpeed * 0.35f, 80.0f, 420.0f) * k * boost;

        // 堆積状態を解除して空中へ舞い上げる
        p.velocity.z = 0.0f;
        p.velocity.x = mouseVel.x * 0.45f * k + dir.x * kick + (Rand(index, 32) - 0.5f) * 140.0f;
        p.velocity.y = -abs(kick) * lerp(0.5f, 1.05f, Rand(index, 33)) - 60.0f;
        p.position.y -= 4.0f;
        p.position.z = lerp(gCSConstant.speedMin, gCSConstant.speedMax, FixedRand(index, 34)) * 0.7f;
        p.currentTime = min(p.currentTime, p.lifeTime * 0.45f);
    }
}

// 地面に積もった雪に対するマウスの反応（移動するとパウダースノーが舞い上がる）
void ApplyMouseToSettledSnow(inout ParticleForGPU p, uint index)
{
    float2 mouse = float2(gCSConstant.mouseX, gCSConstant.mouseY);
    float2 d = p.position.xy - mouse;
    float dist = length(d);
    float r = gCSConstant.mouseRadius * 0.9f;
    if (dist >= r)
        return;

    float2 mouseVel = float2(gCSConstant.mouseVelX, gCSConstant.mouseVelY);
    float mouseSpeed = length(mouseVel);
    float k = 1.0f - dist / r;

    float triggerSpeed = (gCSConstant.mouseDown > 0.5f) ? 5.0f : 28.0f;
    if (mouseSpeed > triggerSpeed || gCSConstant.mouseDown > 0.5f)
    {
        float2 dir = dist > 0.001f ? d / dist : float2(0.0f, -1.0f);
        float boost = 1.0f + gCSConstant.mouseDown * 1.5f;
        float kick = clamp(mouseSpeed * 0.35f, 70.0f, 380.0f) * k * boost;

        // 積雪状態を解除してパウダースノーとして舞い上げる
        p.velocity.z = 0.0f;
        p.velocity.x = mouseVel.x * 0.42f * k + dir.x * kick + (Rand(index, 52) - 0.5f) * 110.0f;
        p.velocity.y = -abs(kick) * lerp(0.45f, 0.95f, Rand(index, 53)) - 55.0f;
        p.position.y -= 4.0f;
        p.position.z = lerp(gCSConstant.speedMin, gCSConstant.speedMax, FixedRand(index, 54)) * 0.65f;
        float powderS = lerp(4.0f, 9.0f, FixedRand(index, 55));
        p.scale = float3(powderS, powderS, 0.85f);
        p.pad = 9.0f + FixedRand(index, 9) * 0.45f;
        p.currentTime = min(p.currentTime, p.lifeTime * 0.45f);
    }
}

// スペースキー押下中の3D竜巻による巻き上げ処理（モード1:砂漠）
void ApplyTornado(inout ParticleForGPU p, uint index, uint layer)
{
    float dt = gCSConstant.deltaTime;
    float t = gCSConstant.time;
    float phase = float(index % 997u);
    float baseGround = gCSConstant.groundY;

    // 竜巻の中心XZ位置（3D空間中央付近を蛇行しつつマウス3D位置にもわずかに寄る）
    float baseX = (gCSConstant.desertMouseActive > 0.5f) ? lerp(0.0f, clamp(gCSConstant.desertMouseWorldPos.x, -12.0f, 12.0f), 0.35f) : 0.0f;
    float baseZ = (gCSConstant.desertMouseActive > 0.5f) ? lerp(0.0f, clamp(gCSConstant.desertMouseWorldPos.z, -12.0f, 12.0f), 0.35f) : 0.0f;
    float centerX = baseX + sin(t * 1.25f) * 2.6f + sin(t * 2.65f) * 0.85f;
    float centerZ = baseZ + cos(t * 1.10f) * 2.6f + cos(t * 2.35f) * 0.85f;

    // 高さに応じた3D漏斗（じょうご）形状（下は細く、上空ほど大きく広がる）
    float hNorm = saturate((p.position.y - baseGround) / 11.0f);
    float funnelRadius = lerp(0.65f, 5.8f, pow(hNorm, 1.15f));
    float spineX = centerX + sin(hNorm * 5.2f - t * 4.5f) * (0.65f * hNorm + 0.15f);
    float spineZ = centerZ + cos(hNorm * 5.2f - t * 4.5f) * (0.65f * hNorm + 0.15f);

    float2 xzDiff = float2(p.position.x - spineX, p.position.z - spineZ);
    float radialDist = length(xzDiff);
    float pullRange = funnelRadius + lerp(4.5f, 7.5f, 1.0f - hNorm);

    // 地面に貯まっている砂も竜巻の吸引圏内なら引き剥がして巻き上げる
    if (layer >= 2u && p.pad < 1.51f)
    {
        if (radialDist < pullRange)
        {
            p.pad = 1.6f + FixedRand(index, 9) * 0.35f;
            p.position.y += 0.12f + Rand(index, 17) * 0.25f;
            p.velocity.y = lerp(3.0f, 6.8f, Rand(index, 18));
            float grainSize = lerp(0.06f, 0.15f, FixedRand(index, 16));
            p.scale = float3(grainSize * 2.4f, grainSize, 0.90f);
        }
        return;
    }

    // 3D螺旋回転（角速度＋漏斗の縁に沿ったXZ軌道）
    float swirlSpeed = lerp(11.5f, 6.2f, hNorm) + FixedRand(index, 19) * 3.5f;
    float swirlAngle = t * swirlSpeed + phase * 0.41f + hNorm * 6.5f;
    float radialRatio = lerp(0.15f, 1.05f, FixedRand(index, 20));
    float orbitRadius = funnelRadius * radialRatio;
    float targetX = spineX + cos(swirlAngle) * orbitRadius;
    float targetZ = spineZ + sin(swirlAngle) * orbitRadius;

    // 中心軸への強い吸引＋螺旋軌道への追従＋上空の横風による吹き流し
    float attractStrength = (radialDist < pullRange) ? lerp(11.0f, 4.5f, hNorm) : 2.2f;
    float windDrift = gCSConstant.wind * (0.18f + 0.85f * pow(hNorm, 1.4f));
    float desiredVx = (targetX - p.position.x) * attractStrength + windDrift;
    float desiredVz = (targetZ - p.position.z) * attractStrength;
    p.velocity.x += (desiredVx - p.velocity.x) * 6.5f * dt;
    p.velocity.z += (desiredVz - p.velocity.z) * 6.5f * dt;

    // 強力な上昇気流で下から上（+Y方向）へ巻き上げる
    float coreFactor = saturate(1.0f - radialDist / max(pullRange, 0.1f));
    float upSpeed = lerp(4.2f, 13.5f, coreFactor) * lerp(0.75f, 1.35f, FixedRand(index, 21));
    if (layer == 0u)
    {
        upSpeed *= 0.65f;
    }
    float desiredVy = upSpeed + sin(t * 4.0f + phase) * 0.9f;
    p.velocity.y += (desiredVy - p.velocity.y) * 5.0f * dt;
}

// スペースキー押下中の花吹雪のつむじ風演出（モード2:花びら）
void ApplyPetalTornado(inout ParticleForGPU p, uint index)
{
    float dt = gCSConstant.deltaTime;
    float t = gCSConstant.time;
    float W = gCSConstant.screenW;
    float H = gCSConstant.screenH;
    float phase = float(index % 997u);

    // 地面に積もった花びらも全て舞い上げる
    if (p.velocity.z > 0.5f)
    {
        p.velocity.z = 0.0f;
        p.position.y -= 6.0f + Rand(index, 35) * 12.0f;
        p.velocity.y = -lerp(120.0f, 280.0f, Rand(index, 36));
        p.position.z = lerp(gCSConstant.speedMin, gCSConstant.speedMax, FixedRand(index, 34));
    }

    // 画面中央付近を優雅に蛇行する花吹雪の渦
    float baseX = (gCSConstant.mouseX > -5000.0f) ? lerp(W * 0.5f, clamp(gCSConstant.mouseX, W * 0.15f, W * 0.85f), 0.4f) : W * 0.5f;
    float centerX = baseX + sin(t * 1.1f) * 180.0f + cos(t * 2.1f) * 60.0f;
    float hNorm = saturate((H - p.position.y) / max(H, 1.0f));
    float funnelRadius = lerp(55.0f, 440.0f, pow(hNorm, 0.95f));
    float spineX = centerX + sin(hNorm * 4.5f - t * 3.4f) * (45.0f * hNorm + 12.0f);

    float swirlSpeed = lerp(7.5f, 4.2f, hNorm) + FixedRand(index, 37) * 2.5f;
    float swirlAngle = t * swirlSpeed + phase * 0.53f + hNorm * 5.0f;
    float orbitRadius = funnelRadius * lerp(0.15f, 1.05f, FixedRand(index, 38));
    float targetX = spineX + cos(swirlAngle) * orbitRadius;

    float desiredVx = (targetX - p.position.x) * 4.5f + gCSConstant.wind * (0.25f + 0.7f * hNorm);
    p.velocity.x += (desiredVx - p.velocity.x) * 4.2f * dt;

    float upSpeed = lerp(160.0f, 460.0f, FixedRand(index, 39));
    float desiredVy = -upSpeed + sin(t * 3.2f + phase) * 65.0f;
    p.velocity.y += (desiredVy - p.velocity.y) * 3.5f * dt;
}

// スペースキー押下中の暴風竜巻＆雷撃演出（モード3:嵐の夜）
void ApplyStormTornado(inout ParticleForGPU p, uint index, uint layer)
{
    float dt = gCSConstant.deltaTime;
    float t = gCSConstant.time;
    float W = gCSConstant.screenW;
    float H = gCSConstant.screenH;
    float phase = float(index % 997u);

    // 稲妻・放電パーティクル（全体の約3.5%を雷撃として空を走らせる）
    if (index % 28u == 0u)
    {
        uint boltGroup = (index / 28u) % 4u;
        float boltCycle = frac(t * 2.6f + float(boltGroup) * 0.37f);
        float boltSlot = floor(t * 2.6f + float(boltGroup) * 0.37f);
        float segNorm = frac(float(index / 112u) * 0.037f);

        float strikeX = W * lerp(0.18f, 0.82f, Hash(uint(boltSlot) * 733u + boltGroup * 97u));
        float zigzag = sin(segNorm * 22.0f + boltSlot * 5.1f) * 34.0f + cos(segNorm * 47.0f - boltSlot * 3.7f) * 14.0f;
        p.position.x = strikeX + zigzag * segNorm + (Rand(index, 41) - 0.5f) * 12.0f;
        p.position.y = segNorm * H * 0.78f;
        p.velocity = float3(0.0f, 0.0f, 0.0f);

        // 稲妻が走って一瞬で消えるフラッシュ
        float flashEnv = saturate(1.0f - boltCycle * 3.2f) * step(segNorm, saturate(boltCycle * 6.0f));
        float boltW = lerp(18.0f, 6.0f, segNorm) * (0.6f + flashEnv * 0.8f);
        p.scale = float3(boltW, 38.0f, flashEnv);
        p.color = float4(0.75f, 0.88f, 1.0f, flashEnv);
        p.pad = 7.0f + FixedRand(index, 9) * 0.45f;
        p.currentTime = p.lifeTime * 0.5f;
        return;
    }

    // 暴風竜巻（ウォータースパウト）の渦巻き
    float baseX = (gCSConstant.mouseX > -5000.0f) ? lerp(W * 0.5f, clamp(gCSConstant.mouseX, W * 0.15f, W * 0.85f), 0.35f) : W * 0.5f;
    float centerX = baseX + sin(t * 1.6f) * 170.0f + sin(t * 3.4f) * 55.0f;
    float hNorm = saturate((H - p.position.y) / max(H, 1.0f));
    float funnelRadius = lerp(45.0f, 380.0f, pow(hNorm, 1.1f));
    float spineX = centerX + sin(hNorm * 6.0f - t * 5.8f) * (38.0f * hNorm + 10.0f);

    float swirlSpeed = lerp(14.0f, 8.0f, hNorm) + FixedRand(index, 42) * 4.0f;
    float swirlAngle = t * swirlSpeed + phase * 0.37f + hNorm * 7.2f;
    float orbitRadius = funnelRadius * lerp(0.10f, 1.08f, FixedRand(index, 43));
    float targetX = spineX + cos(swirlAngle) * orbitRadius;

    float desiredVx = (targetX - p.position.x) * 8.5f + gCSConstant.wind * 0.35f;
    p.velocity.x += (desiredVx - p.velocity.x) * 7.5f * dt;

    float upSpeed = lerp(340.0f, 960.0f, FixedRand(index, 44));
    
    if (layer == 0u)
    {
        upSpeed *= 0.6f;
    }
    p.velocity.y += (-upSpeed - p.velocity.y) * 6.0f * dt;

    // 渦の中では水しぶき・霧として激しい暴風を表現
    if (p.pad >= 4.5f && p.pad < 5.5f)
    {
        p.pad = 4.0f + FixedRand(index, 9) * 0.45f;
        p.scale = float3(10.0f, 10.0f, 0.85f);
    }
}

// スペースキー押下中のオーロラ降臨＆無重力ダイヤモンドダスト演出（モード4:雪景色）
void ApplySnowAuroraAndDiamondDust(inout ParticleForGPU p, uint index, uint layer)
{
    float dt = gCSConstant.deltaTime;
    float t = gCSConstant.time;
    float W = gCSConstant.screenW;
    float H = gCSConstant.screenH;
    float phase = float(index % 997u);

    // オーロラカーテン（全体の約18%を夜空にゆらめく極光のベールにする）
    if (index % 11u < 2u)
    {
        uint ribbonId = index % 2u; // 2重のオーロラ帯
        float u = FixedRand(index, 61);
        float xPos = lerp(-60.0f, W + 60.0f, u);

        // 空間的に連続した波打ち（オーロラのカーテンのうねり）
        float wave1 = sin(u * 7.5f + t * 0.85f + float(ribbonId) * 1.9f) * 52.0f;
        float wave2 = cos(u * 15.0f - t * 1.35f + float(ribbonId) * 0.8f) * 22.0f;
        float baseY = (ribbonId == 0u) ? H * 0.24f : H * 0.38f;
        float ribbonH = lerp(120.0f, 230.0f, FixedRand(index, 62)) * (0.85f + 0.25f * sin(u * 9.0f + t * 1.6f));

        p.position.x = xPos + sin(t * 0.9f + u * 6.0f) * 18.0f;
        p.position.y = baseY + wave1 + wave2 + (FixedRand(index, 63) - 0.5f) * 28.0f;
        p.velocity = float3(0.0f, 0.0f, 0.0f);

        // エメラルドグリーン〜シアン〜バイオレットへ移ろう極光カラー
        float shimmer = 0.5f + 0.5f * sin(u * 12.0f - t * 2.2f + float(ribbonId) * 2.4f);
        float3 auroraGreen = float3(0.18f, 0.96f, 0.64f);
        float3 auroraCyan = float3(0.28f, 0.78f, 1.00f);
        float3 auroraViolet = float3(0.68f, 0.36f, 0.98f);
        float3 col = lerp(auroraGreen, auroraCyan, shimmer);
        col = lerp(col, auroraViolet, pow(saturate(sin(u * 5.0f + t * 0.7f)), 2.0f) * 0.65f);

        float curtainW = lerp(22.0f, 44.0f, FixedRand(index, 64));
        float alpha = (0.24f + 0.18f * shimmer) * (ribbonId == 0u ? 1.0f : 0.75f);
        p.scale = float3(curtainW, ribbonH, alpha);
        p.color = float4(col, 1.0f);
        p.position.z = sin(u * 6.0f + t * 0.8f) * 0.14f; // カーテンのわずかな傾き
        p.pad = 11.0f + FixedRand(index, 9) * 0.45f; // 11.x: オーロラシェーダー
        p.currentTime = p.lifeTime * 0.5f;
        return;
    }

    // 地面に積もっていた雪も静かに無重力浮遊を開始する
    if (p.velocity.z > 0.5f)
    {
        p.velocity.z = 0.0f;
        p.position.y -= 3.0f + Rand(index, 65) * 6.0f;
        p.velocity.y = -lerp(18.0f, 55.0f, Rand(index, 66));
        p.currentTime = min(p.currentTime, p.lifeTime * 0.35f);
    }

    // 無重力でゆっくりと天へ昇りながら左右にたゆたう
    float driftX = sin(t * 1.15f + phase * 0.37f) * 32.0f + cos(t * 0.65f + p.position.y * 0.01f) * 18.0f;
    float riseSpeed = lerp(24.0f, 78.0f, FixedRand(index, 67));
    if (layer == 0u)
    {
        riseSpeed *= 0.6f;
    }
    float desiredVy = -riseSpeed + sin(t * 1.8f + phase) * 14.0f;
    p.velocity.x += (driftX - p.velocity.x) * 2.2f * dt;
    p.velocity.y += (desiredVy - p.velocity.y) * 2.5f * dt;

    // 一部の雪粒をキラキラ輝くダイヤモンドダスト（十字の光の粒）へ変化させる
    if (index % 3u == 0u && layer >= 1u)
    {
        float sparkleSize = lerp(9.0f, 20.0f, FixedRand(index, 68));
        p.scale = float3(sparkleSize, sparkleSize, 0.95f);
        p.color.rgb = lerp(float3(0.82f, 0.95f, 1.0f), float3(1.0f, 0.98f, 0.88f), FixedRand(index, 69));
        p.pad = 10.0f + FixedRand(index, 9) * 0.45f; // 10.x: ダイヤモンドダストの十字光
    }
}

// スペースキー押下中の電脳ブラックホール（次元収束渦）演出（モード5:サイバーパンク）
void ApplyCyberBlackHole(inout ParticleForGPU p, uint index, uint layer)
{
    float dt = gCSConstant.deltaTime;
    float t = gCSConstant.time;
    float W = gCSConstant.screenW;
    float H = gCSConstant.screenH;
    float grainSeed = FixedRand(index, 9);

    // 収束コアの中心位置（マウスが画面内ならカーソル位置、画面外なら画面中央）
    float2 coreCenter = (gCSConstant.mouseX > -5000.0f)
        ? float2(clamp(gCSConstant.mouseX, 100.0f, W - 100.0f), clamp(gCSConstant.mouseY, 100.0f, H - 100.0f))
        : float2(W * 0.5f, H * 0.5f);

    p.velocity.z = 2.0f; // 2.0 = ブラックホール収束中フラグ
    p.currentTime = p.lifeTime * 0.5f;

    // 中心の多重回転サイバーリング（全体の約2%を事象の地平面スキャナーとして固定回転させる）
    if (index % 48u == 0u)
    {
        uint ringSlot = (index / 48u) % 6u;
        float pulse = 0.85f + 0.18f * sin(t * 8.0f + float(ringSlot) * 1.4f);
        float ringDiam = lerp(95.0f, 440.0f, float(ringSlot) / 5.0f) * pulse;
        p.position.xy = coreCenter;
        p.velocity.xy = float2(0.0f, 0.0f);
        p.scale = float3(ringDiam, ringDiam, 0.92f);
        p.color.rgb = (ringSlot % 2u == 0u) ? gCSConstant.colorA.rgb : gCSConstant.colorB.rgb;
        p.position.z = ((ringSlot % 2u == 0u) ? 1.0f : -1.0f) * (2.5f + float(ringSlot) * 0.8f);
        p.pad = 15.0f + grainSeed * 0.45f; // 15.x: サイバーワープリングシェーダー
        return;
    }

    // 中心のプラズマ事象の地平面コア（層0の一部を中心核にする）
    if (layer == 0u && (index % 3u == 0u))
    {
        float ang = t * 5.5f + FixedRand(index, 71) * 6.283185f;
        float orbitR = lerp(8.0f, 52.0f, FixedRand(index, 72)) * (0.85f + 0.25f * sin(t * 11.0f + float(index % 31u)));
        p.position.xy = coreCenter + float2(cos(ang), sin(ang)) * orbitR;
        p.velocity.xy = float2(-sin(ang), cos(ang)) * 180.0f;
        float coreS = lerp(22.0f, 56.0f, FixedRand(index, 73));
        p.scale = float3(coreS, coreS, 0.82f);
        p.color.rgb = lerp(GetCyberNeonColor(index, FixedRand(index, 3)), float3(1.0f, 1.0f, 1.0f), 0.45f);
        p.pad = 12.0f + grainSeed * 0.45f; // 12.x: ネオンコアシェーダー
        return;
    }

    // 全データ粒＆HUDレティクルが螺旋軌道を描いて中心コアへ高速吸引される
    float2 toCore = coreCenter - p.position.xy;
    float dist = length(toCore);

    // 中心に吸い込まれたら画面外周から再ワープして無限に収束し続ける
    if (dist < 26.0f)
    {
        float spawnAng = Rand(index, 74) * 6.283185f;
        float spawnDist = max(W, H) * lerp(0.55f, 0.78f, Rand(index, 75));
        p.position.xy = coreCenter + float2(cos(spawnAng), sin(spawnAng)) * spawnDist;
        toCore = coreCenter - p.position.xy;
        dist = length(toCore);
        p.color.rgb = GetCyberNeonColor(index, Rand(index, 3));
    }

    float2 radialDir = toCore / max(dist, 0.001f);
    float2 tangentDir = float2(-radialDir.y, radialDir.x); // 反時計回りの強い回転

    // 中心に近いほど角速度と吸引速度が急上昇する
    float proximity = saturate(1.0f - dist / (max(W, H) * 0.75f));
    float pullSpeed = lerp(280.0f, 1180.0f, proximity * proximity) * lerp(0.8f, 1.3f, FixedRand(index, 76));
    float swirlSpeed = lerp(340.0f, 920.0f, proximity) * lerp(0.85f, 1.25f, FixedRand(index, 77));

    float2 targetVel = radialDir * pullSpeed + tangentDir * swirlSpeed;
    p.velocity.xy += (targetVel - p.velocity.xy) * 7.5f * dt;
    p.position.xy += p.velocity.xy * dt;

    // 吸引されるデータ粒は速度ベクトル方向に引き伸ばしてワープ感を演出
    if (layer == 1u)
    {
        float spd = length(p.velocity.xy);
        float w = lerp(2.5f, 5.0f, FixedRand(index, 78));
        p.scale = float3(w, clamp(spd * 0.055f, 18.0f, 75.0f), 0.94f);
        p.pad = 13.0f + grainSeed * 0.45f; // 13.x: デジタルストリークシェーダー
    }
    else if (layer == 2u)
    {
        float s = lerp(12.0f, 24.0f, FixedRand(index, 78)) * lerp(1.1f, 0.55f, proximity);
        p.scale = float3(s, s, 0.95f);
        p.pad = 14.0f + grainSeed * 0.45f; // 14.x: サイバーHUDレティクルシェーダー
    }
}

// 粒の(再)生成。座標は画面ピクセル(左上原点)。
// scale.z = 基準アルファ, position.z = 粒ごとの固有値, velocity.z = 堆積状態(0:飛翔 / 1:堆積)
void Emit(inout ParticleForGPU p, uint index, bool fill)
{
    float W = gCSConstant.screenW;
    float H = gCSConstant.screenH;
    float speed = lerp(gCSConstant.speedMin, gCSConstant.speedMax, Rand(index, 2));
    float4 col = lerp(gCSConstant.colorA, gCSConstant.colorB, Rand(index, 3));
    float rx = Rand(index, 4);
    float ry = Rand(index, 5);
    float grainSeed = FixedRand(index, 9);

    p.currentTime = 0.0f;
    p.lifeTime = lerp(gCSConstant.lifeMin, gCSConstant.lifeMax, Rand(index, 6));
    p.color = float4(col.rgb, 1.0f);
    p.position.z = 0.0f;
    p.velocity.z = 0.0f;

    if (gCSConstant.mode == 1) // 砂漠・砂嵐: 3D空間4層構造で砂煙・飛翔砂・堆積砂を表現
    {
        uint layer = GetDesertLayer(index);
        float rz = Rand(index, 11);
        float halfX = 18.0f;
        float halfZ = 18.0f;
        float baseGround = gCSConstant.groundY;
        float skyHeight = 10.5f;
        float zPos = lerp(-halfZ, halfZ, rz);

        if (layer == 0u)
        {
            // 層0: 遠景〜中景を覆う巨大な3D砂煙（柔らかく薄い）
            float s = lerp(gCSConstant.sizeMax * 1.4f, gCSConstant.sizeMax * 2.6f, Rand(index, 1));
            float xPos = fill ? lerp(-halfX, halfX, rx) : (-halfX - s * 0.5f);
            float yPos = baseGround + ry * skyHeight;
            p.position = float3(xPos, yPos, zPos);
            p.velocity = float3(speed * lerp(0.35f, 0.55f, Rand(index, 7)), (Rand(index, 8) - 0.5f) * 0.6f, (Rand(index, 12) - 0.5f) * 0.6f);
            p.scale = float3(s * 1.25f, s * 0.9f * gCSConstant.stretch, col.a * 0.28f);
            p.pad = 1.0f + grainSeed * 0.45f; // 1.0~1.45: 柔らかい砂煙シェーダー
        }
        else if (layer == 1u)
        {
            // 層1: 地表付近〜中層をうねる3D砂塵の帯（下部に濃く分布）
            float yBias = pow(ry, 1.45f);
            float s = lerp(gCSConstant.sizeMin * 2.0f, gCSConstant.sizeMax * 1.15f, Rand(index, 1));
            float xPos = fill ? lerp(-halfX, halfX, rx) : (-halfX - s * 0.5f);
            float yPos = GetDuneSurfaceY3D(xPos, zPos) + yBias * (skyHeight * 0.65f);
            p.position = float3(xPos, yPos, zPos);
            p.velocity = float3(speed * lerp(0.75f, 1.15f, Rand(index, 7)), (Rand(index, 8) - 0.45f) * 0.9f, (Rand(index, 12) - 0.5f) * 0.9f);
            p.scale = float3(s * 1.6f, s * 0.65f * gCSConstant.stretch, col.a * 0.48f);
            p.pad = 1.0f + grainSeed * 0.45f; // 1.0~1.45: 柔らかい砂煙シェーダー
        }
        else if (layer == 2u)
        {
            // 層2: 3D空間を吹き飛び、砂丘に落ちると積もる砂粒
            float yBias = pow(ry, 1.55f);
            float grainSize = lerp(0.05f, 0.13f, Rand(index, 1) * Rand(index, 1));
            float fastSpeed = speed * lerp(1.15f, 2.15f, Rand(index, 7));
            float streak = clamp(fastSpeed / 4.5f, 1.5f, 4.5f) * gCSConstant.stretch;
            float xPos = fill ? lerp(-halfX, halfX, rx) : (-halfX - grainSize * streak);
            float yPos = GetDuneSurfaceY3D(xPos, zPos) + yBias * (skyHeight * 0.75f);
            p.position = float3(xPos, yPos, zPos);
            p.velocity = float3(fastSpeed, (Rand(index, 8) - 0.45f) * fastSpeed * 0.22f, (Rand(index, 12) - 0.5f) * fastSpeed * 0.25f);
            p.scale = float3(grainSize * streak, grainSize, min(col.a * 1.35f, 0.95f));
            p.color.rgb = lerp(p.color.rgb, float3(1.0f, 0.92f, 0.76f), 0.35f);
            p.pad = 1.52f + grainSeed * 0.45f; // 1.52~1.97: 砂粒シェーダー
        }
        else
        {
            // 層3: 地面に貯まっている3D砂場（XZ平面に広がる砂丘の層を形成）
            float xPos = lerp(-halfX, halfX, rx);
            float depositY = GetParticleDepositY3D(index, xPos, zPos);
            float clumpW = lerp(0.32f, 0.78f, Rand(index, 1));
            float clumpH = clumpW * lerp(0.45f, 0.72f, Rand(index, 7));
            p.position = float3(xPos, depositY, zPos);
            p.velocity = float3(0.0f, 0.0f, 0.0f);
            p.scale = float3(clumpW, clumpH, min(col.a * 1.45f, 0.92f));
            p.lifeTime = lerp(18.0f, 35.0f, Rand(index, 6));
            // 地表の砂は深さと起伏に応じて陰影をつける
            float depthShade = lerp(1.05f, 0.80f, FixedRand(index, 13));
            p.color.rgb = lerp(p.color.rgb, float3(0.95f, 0.83f, 0.60f), 0.4f) * depthShade;
            p.pad = 1.05f + grainSeed * 0.45f; // 1.05~1.50: 堆積砂状態
        }
    }
    else if (gCSConstant.mode == 2) // 花びら: 遠景光粒・舞う花びら・地面の絨毯の3層構造
    {
        uint layer = GetPetalLayer(index);
        float size = lerp(gCSConstant.sizeMin, gCSConstant.sizeMax, Rand(index, 1));

        if (layer == 0u)
        {
            // 層0: 春の陽光のボケ光と遠景の大きな花びら
            bool isBokeh = (index % 3u != 0u);
            float s = isBokeh ? lerp(18.0f, 52.0f, Rand(index, 1)) : size * 1.45f;
            p.position.xy = float2(rx * (W + 300.0f) - 200.0f, fill ? ry * H : -s * 2.0f);
            p.velocity = float3(gCSConstant.wind * 0.6f, speed * 0.55f, 0.0f);
            p.scale = float3(s, isBokeh ? s : s * gCSConstant.stretch, isBokeh ? col.a * 0.26f : col.a * 0.45f);
            p.position.z = speed * 0.55f;
            p.color.rgb = isBokeh ? float3(1.0f, 0.93f, 0.96f) : col.rgb;
            p.pad = isBokeh ? (2.55f + grainSeed * 0.4f) : (2.05f + grainSeed * 0.4f);
        }
        else if (layer == 1u)
        {
            // 層1: 空中をひらひら舞い落ちる花びら
            p.position.xy = float2(rx * (W + 350.0f) - 300.0f, fill ? ry * H : -size * 2.0f);
            p.velocity = float3(gCSConstant.wind, speed, 0.0f);
            p.scale = float3(size, size * gCSConstant.stretch, col.a);
            p.position.z = speed;
            p.pad = 2.05f + grainSeed * 0.4f;
        }
        else
        {
            // 層2: 地面に積もっている花びらの絨毯
            float xPos = rx * (W + 40.0f) - 20.0f;
            float groundY = GetPetalGroundY(index, xPos, W, H);
            float petalW = size * lerp(0.85f, 1.25f, Rand(index, 7));
            p.position.xy = float2(xPos, groundY);
            p.velocity = float3(0.0f, 0.0f, 1.0f); // 1.0 = 地面に堆積中
            p.scale = float3(petalW, petalW * gCSConstant.stretch * 0.72f, col.a * 0.92f);
            p.position.z = (Rand(index, 10) - 0.5f) * 1.4f; // 堆積時の向き
            p.lifeTime = lerp(16.0f, 32.0f, Rand(index, 6));
            p.pad = 2.05f + grainSeed * 0.4f;
        }
    }
    else if (gCSConstant.mode == 3) // 嵐: 霧・霧雨・豪雨の3層構造
    {
        uint layer = GetStormLayer(index);
        float size = lerp(gCSConstant.sizeMin, gCSConstant.sizeMax, Rand(index, 1));

        if (layer == 0u)
        {
            // 層0: 低空を流れる暗い嵐の霧・雨雲
            float fogS = lerp(140.0f, 320.0f, Rand(index, 1));
            p.position.xy = float2(fill ? rx * (W + fogS) - fogS * 0.5f : -fogS * 0.6f, lerp(H * 0.25f, H, ry));
            p.velocity = float3(gCSConstant.wind * 2.2f + 160.0f, (Rand(index, 7) - 0.5f) * 25.0f, 0.0f);
            p.scale = float3(fogS * 1.6f, fogS * 0.75f, 0.16f);
            p.color = float4(0.24f, 0.30f, 0.42f, 1.0f);
            p.position.z = Rand(index, 10) * 6.283185f;
            p.pad = 6.0f + grainSeed * 0.45f;
        }
        else if (layer == 1u)
        {
            // 層1: 奥の細かい霧雨
            float s = size * 0.65f;
            p.scale = float3(s, s * gCSConstant.stretch * 0.85f, col.a * 0.45f);
            p.position.xy = float2(rx * (W + 400.0f) - 200.0f, fill ? ry * H : -p.scale.y);
            p.velocity = float3(gCSConstant.wind * 0.85f, speed * 0.8f, 0.0f);
            p.position.z = H - Rand(index, 7) * 160.0f - 20.0f;
            p.pad = 3.0f + grainSeed * 0.45f;
        }
        else
        {
            // 層2: 手前の大粒の豪雨
            p.scale = float3(size, size * gCSConstant.stretch, col.a);
            p.position.xy = float2(rx * (W + 400.0f) - 200.0f, fill ? ry * H : -p.scale.y);
            p.velocity = float3(gCSConstant.wind, speed, 0.0f);
            p.position.z = H - Rand(index, 7) * 130.0f - 8.0f; // 着地ライン
            p.pad = 3.0f + grainSeed * 0.45f;
        }
    }
    else if (gCSConstant.mode == 4) // mode 4: 雪景色 (遠景ボケ雪・舞い落ちる雪の結晶＆綿雪・銀世界の積雪)
    {
        uint layer = GetSnowLayer(index);
        float size = lerp(gCSConstant.sizeMin, gCSConstant.sizeMax, Rand(index, 1));
        float3 snowTint = lerp(float3(0.86f, 0.94f, 1.0f), float3(1.0f, 1.0f, 1.0f), Rand(index, 3));

        if (layer == 0u)
        {
            // 層0: 遠景をゆっくり漂う淡いボケ雪と冷気
            float s = lerp(16.0f, 46.0f, Rand(index, 1));
            p.position.xy = float2(rx * (W + 300.0f) - 150.0f, fill ? ry * H : -s * 2.0f);
            p.velocity = float3(gCSConstant.wind * 0.45f, speed * 0.48f, 0.0f);
            p.scale = float3(s, s, col.a * 0.25f);
            p.position.z = speed * 0.48f;
            p.color.rgb = float3(0.84f, 0.93f, 1.0f);
            p.pad = 9.0f + grainSeed * 0.45f; // 9.x: 柔らかい綿雪・ボケ雪シェーダー
        }
        else if (layer == 1u)
        {
            // 層1: 空中を静かに舞い降りる雪の結晶（六角形）とふわふわ綿雪
            bool isCrystal = (index % 3u == 0u);
            float s = isCrystal ? size * 1.35f : size * lerp(0.7f, 1.15f, Rand(index, 7));
            p.position.xy = float2(rx * (W + 320.0f) - 160.0f, fill ? ry * H : -s * 2.0f);
            p.velocity = float3(gCSConstant.wind, speed, 0.0f);
            p.scale = float3(s, s, isCrystal ? min(col.a * 1.15f, 0.96f) : col.a * 0.85f);
            p.position.z = speed;
            p.color.rgb = snowTint;
            p.pad = isCrystal ? (8.0f + grainSeed * 0.45f) : (9.0f + grainSeed * 0.45f);
        }
        else
        {
            // 層2: 地面に積もる雪原（銀世界を形成）
            float xPos = rx * (W + 40.0f) - 20.0f;
            float groundY = GetSnowGroundY(index, xPos, W, H);
            float clumpW = lerp(14.0f, 32.0f, Rand(index, 1));
            float clumpH = clumpW * lerp(0.42f, 0.68f, Rand(index, 7));
            p.position.xy = float2(xPos, groundY);
            p.velocity = float3(0.0f, 0.0f, 1.0f); // 1.0 = 地面に堆積中
            p.scale = float3(clumpW, clumpH, min(col.a * 1.1f, 0.92f));
            p.position.z = (Rand(index, 10) - 0.5f) * 0.25f;
            p.lifeTime = lerp(18.0f, 34.0f, Rand(index, 6));
            float depthShade = lerp(1.02f, 0.80f, FixedRand(index, 51));
            p.color.rgb = lerp(float3(0.82f, 0.91f, 1.0f), float3(1.0f, 1.0f, 1.0f), 0.55f) * depthShade;
            p.pad = 9.0f + grainSeed * 0.45f;
        }
    }
    else // mode 5: サイバーパンク (遠景ネオンオーブ・デジタルコードレイン・サイバーHUDレティクル)
    {
        uint layer = GetCyberLayer(index);
        float size = lerp(gCSConstant.sizeMin, gCSConstant.sizeMax, Rand(index, 1));
        float3 neonCol = GetCyberNeonColor(index, Rand(index, 3));

        if (layer == 0u)
        {
            // 層0: 遠景を横切る都市のネオンオーブ＆走査スキャン光
            bool isScanBeam = (index % 3u == 0u);
            float s = lerp(28.0f, 68.0f, Rand(index, 1));
            float dirSign = (index % 2u == 0u) ? 1.0f : -1.0f;
            p.position.xy = float2(fill ? rx * (W + 240.0f) - 120.0f : (dirSign > 0.0f ? -s * 2.0f : W + s * 2.0f), ry * H);
            p.velocity = float3((gCSConstant.wind * 0.5f + (isScanBeam ? 120.0f : 32.0f)) * dirSign, (Rand(index, 7) - 0.5f) * 16.0f, 0.0f);
            p.scale = isScanBeam ? float3(s * 2.8f, s * 0.32f, col.a * 0.30f) : float3(s, s, col.a * 0.25f);
            p.color.rgb = neonCol;
            p.pad = 12.0f + grainSeed * 0.45f; // 12.x: ネオンオーブ・走査光シェーダー
        }
        else if (layer == 1u)
        {
            // 層1: 地面に積もらず降り注ぐデジタルコードレイン（ビット発光列）
            float codeW = lerp(3.0f, 6.5f, Rand(index, 1));
            float codeH = lerp(32.0f, 96.0f, Rand(index, 7)) * gCSConstant.stretch;
            float fallSpeed = speed * lerp(0.85f, 1.95f, Rand(index, 8));
            p.position.xy = float2(rx * W, fill ? ry * H : -codeH * 1.2f);
            p.velocity = float3(gCSConstant.wind * 0.35f, fallSpeed, 0.0f);
            p.scale = float3(codeW, codeH, col.a * 0.92f);
            p.position.z = fallSpeed; // 基準落下速度
            p.color.rgb = neonCol;
            p.pad = 13.0f + grainSeed * 0.45f; // 13.x: デジタルコードレインシェーダー
        }
        else
        {
            // 層2: 空中を浮遊するサイバーHUDレティクル（照準ターゲット）
            float s = size * lerp(1.10f, 1.85f, Rand(index, 1));
            p.position.xy = float2(rx * (W + 140.0f) - 70.0f, ry * H);
            p.velocity = float3(gCSConstant.wind * 0.6f + (Rand(index, 7) - 0.5f) * 38.0f, (Rand(index, 8) - 0.5f) * 38.0f, 0.0f);
            p.scale = float3(s, s, col.a * 0.90f);
            p.position.z = (Rand(index, 10) - 0.5f) * 0.8f; // 初期角度
            p.color.rgb = neonCol;
            p.pad = 14.0f + grainSeed * 0.45f; // 14.x: サイバーHUDレティクルシェーダー
        }
    }
}

// 1フレーム分の挙動。画面外に出て作り直しが必要なら true
bool Step(inout ParticleForGPU p, uint index)
{
    float dt = gCSConstant.deltaTime;
    float t = gCSConstant.time;
    float W = gCSConstant.screenW;
    float H = gCSConstant.screenH;
    float phase = float(index % 997u);

    if (gCSConstant.mode == 1)
    {
        uint layer = GetDesertLayer(index);
        bool isTornado = gCSConstant.tornado > 0.5f;
        bool isSettled = (layer >= 2u && p.pad < 1.51f);
        float halfX = 18.5f;
        float halfZ = 18.5f;
        float topY = gCSConstant.groundY + 12.0f;

        // スペースキー押下中: 3D竜巻による渦巻き上昇気流
        if (isTornado)
        {
            ApplyTornado(p, index, layer);
            if (layer >= 2u && p.pad < 1.51f)
            {
                // 竜巻圏外の堆積砂でもマウス移動やplayerモデルには反応する
                ApplyMouseToSettledSand(p, index);
                ApplyDesertModelCollision(p, index, layer);
                return false;
            }
            p.position += p.velocity * dt;
            ApplyDesertModelCollision(p, index, layer);
            return p.position.y > topY + 2.0f || abs(p.position.x) > halfX + 4.0f || abs(p.position.z) > halfZ + 4.0f;
        }

        // 地面に貯まっている3D砂場の処理
        if (isSettled)
        {
            // マウスやplayerモデルが砂場に触れると砂が反応して舞い上がる
            ApplyMouseToSettledSand(p, index);
            ApplyDesertModelCollision(p, index, layer);
            if (p.pad < 1.51f)
            {
                // 堆積中は寿命の進行を緩やかにして砂場を長く維持する
                p.currentTime -= dt * 0.75f;
                return false;
            }
        }

        // 突風（Gust）の周期的なうねり
        float gust = 1.0f + 0.42f * sin(t * 0.85f) + 0.22f * sin(t * 2.13f + p.position.x * 0.25f);
        float3 airFlow = SampleAirFlow3D(p.position, t);

        if (layer == 0u)
        {
            // 巨大な3D砂煙: ゆったりとした気流に乗って3D空間を流れる
            float3 targetV = float3(
                gCSConstant.wind * 0.45f * gust + airFlow.x * gCSConstant.turbulence * 0.7f,
                airFlow.y * gCSConstant.turbulence * 0.45f,
                airFlow.z * gCSConstant.turbulence * 0.65f
            );
            p.velocity += (targetV - p.velocity) * 1.1f * dt;
            ApplyDesertMouse3D(p);
            p.position += p.velocity * dt;
            ApplyDesertModelCollision(p, index, layer);
            return p.position.x > halfX + 4.0f || p.position.y < gCSConstant.groundY - 2.0f || p.position.y > topY + 3.0f || abs(p.position.z) > halfZ + 4.0f;
        }
        else if (layer == 1u)
        {
            // 中層の3D砂塵の帯: 突風と空間乱流で波打ちながら進む
            float3 targetV = float3(
                gCSConstant.wind * 0.95f * gust + airFlow.x * gCSConstant.turbulence * 1.2f,
                airFlow.y * gCSConstant.turbulence * 0.95f + 0.15f,
                airFlow.z * gCSConstant.turbulence * 1.1f
            );
            p.velocity += (targetV - p.velocity) * 1.8f * dt;
            ApplyDesertMouse3D(p);
            p.position += p.velocity * dt;
            ApplyDesertModelCollision(p, index, layer);
            return p.position.x > halfX + 3.0f || p.position.y < gCSConstant.groundY - 2.0f || p.position.y > topY + 2.0f || abs(p.position.z) > halfZ + 3.0f;
        }
        else
        {
            // 3D砂粒・舞い上がった砂: 風と重力（-Y方向）で飛び、砂丘に着地すると積もる
            float targetVx = gCSConstant.wind * 1.45f * gust + airFlow.x * gCSConstant.turbulence * 1.5f;
            float targetVz = airFlow.z * gCSConstant.turbulence * 1.4f;
            p.velocity.x += (targetVx - p.velocity.x) * 2.0f * dt;
            p.velocity.z += (targetVz - p.velocity.z) * 2.0f * dt;
            p.velocity.y += (-4.2f + airFlow.y * gCSConstant.turbulence * 1.6f) * dt; // 重力＋3D乱流
            ApplyDesertMouse3D(p);
            p.position += p.velocity * dt;
            ApplyDesertModelCollision(p, index, layer);

            // 3D砂丘の堆積高さに到達したときの着地判定
            float depositY = GetParticleDepositY3D(index, p.position.x, p.position.z);
            if (p.position.y <= depositY && p.velocity.y < 0.0f)
            {
                bool insideField = (abs(p.position.x) <= 18.0f && abs(p.position.z) <= 18.0f);
                if (insideField && (layer == 3u || Rand(index, 22) < 0.55f))
                {
                    p.position.y = depositY;
                    p.velocity = float3(0.0f, 0.0f, 0.0f);
                    float clumpW = lerp(0.28f, 0.68f, FixedRand(index, 23));
                    p.scale = float3(clumpW, clumpW * 0.55f, 0.86f);
                    p.pad = 1.05f + FixedRand(index, 9) * 0.45f; // 堆積砂状態へ戻す
                    p.currentTime = 0.0f;
                    p.lifeTime = lerp(16.0f, 30.0f, Rand(index, 25));
                    return false;
                }
                else
                {
                    p.position.y = depositY;
                    p.velocity.y = abs(p.velocity.y) * lerp(0.30f, 0.65f, Rand(index, 12)) + 0.55f;
                    p.velocity.x *= 0.85f;
                    p.velocity.z *= 0.85f;
                }
            }
            return abs(p.position.x) > halfX + 2.0f || abs(p.position.z) > halfZ + 2.0f || p.position.y > topY + 2.0f;
        }
    }

    if (gCSConstant.mode == 2)
    {
        uint layer = GetPetalLayer(index);
        bool isTornado = gCSConstant.tornado > 0.5f;

        // スペースキー押下中: 桜のつむじ風（花吹雪）
        if (isTornado)
        {
            ApplyPetalTornado(p, index);
            p.position.xy += p.velocity.xy * dt;
            return p.position.y < -180.0f || p.position.x < -300.0f || p.position.x > W + 300.0f;
        }

        // 地面に積もった花びらの絨毯の処理
        if (p.velocity.z > 0.5f)
        {
            ApplyMouseToSettledPetals(p, index);
            if (p.velocity.z > 0.5f)
            {
                p.currentTime -= dt * 0.75f;
                return false;
            }
        }

        // 気流とひらひら舞う横揺れ
        float2 airFlow = SampleAirFlow(p.position.xy, t * 0.6f);
        float sway = sin(t * 1.8f + phase) * gCSConstant.turbulence + airFlow.x * 35.0f;
        float floatLift = cos(t * 2.4f + phase * 1.3f) * 28.0f;
        p.velocity.x += (gCSConstant.wind + sway - p.velocity.x) * 2.0f * dt;
        p.velocity.y += (p.position.z + floatLift - p.velocity.y) * 1.6f * dt;
        ApplyMouse(p, 0.75f, false);
        p.position.xy += p.velocity.xy * dt;

        // 空中の花びらが地面に着地したら一定確率で絨毯として積もる
        if (layer >= 1u && p.pad < 2.5f && p.velocity.y > 0.0f)
        {
            float groundY = GetPetalGroundY(index, p.position.x, W, H);
            if (p.position.y >= groundY)
            {
                bool insideScreen = (p.position.x >= -10.0f && p.position.x <= W + 10.0f);
                if (insideScreen && (layer == 2u || Rand(index, 37) < 0.45f))
                {
                    p.position.y = groundY;
                    p.velocity = float3(0.0f, 0.0f, 1.0f);
                    p.position.z = (FixedRand(index, 38) - 0.5f) * 1.4f;
                    p.currentTime = 0.0f;
                    p.lifeTime = lerp(16.0f, 30.0f, Rand(index, 39));
                    return false;
                }
                return true;
            }
        }
        return p.position.y > H + 50.0f || p.position.x > W + 300.0f || p.position.x < -300.0f;
    }

    if (gCSConstant.mode == 3)
    {
        // mode 3: 嵐の夜 (pad 3:雨 / 4:水しぶき / 5:水たまり波紋 / 6:霧 / 7:稲妻)
        bool isStormTornado = gCSConstant.tornado > 0.5f;
        if (isStormTornado)
        {
            uint layer = GetStormLayer(index);
            ApplyStormTornado(p, index, layer);
            if (p.pad < 6.5f)
            {
                p.position.xy += p.velocity.xy * dt;
                return p.position.y < -220.0f || p.position.x < -350.0f || p.position.x > W + 350.0f;
            }
            return false;
        }

        // スペースキーを離した直後の稲妻パーティクルは雨に戻す
        if (p.pad >= 6.5f)
        {
            return true;
        }

        if (p.pad >= 5.5f)
        {
            // 霧・雨雲の流れ
            p.velocity.x = gCSConstant.wind * 2.2f + 160.0f + sin(t * 0.7f + phase) * 35.0f;
            p.position.xy += p.velocity.xy * dt;
            float margin = p.scale.x * 0.8f + 100.0f;
            return p.position.x > W + margin;
        }

        if (p.pad < 3.5f)
        {
            p.velocity.x = gCSConstant.wind + sin(t * 0.8f + phase) * gCSConstant.turbulence;
            p.position.xy += p.velocity.xy * dt;

            // マウスを中心とした円盤(半径=mouseRadius/2)に当たったら水しぶき
            float2 dm = p.position.xy - float2(gCSConstant.mouseX, gCSConstant.mouseY);
            float r = gCSConstant.mouseRadius * 0.5f;
            bool hitMouse = dot(dm, dm) < r * r;
            bool hitGround = p.position.y >= p.position.z;
            if (hitMouse || hitGround)
            {
                if (hitGround && !hitMouse && (index % 4u == 0u))
                {
                    // 地面に着地した一部の雨粒は広がる水たまりの波紋になる
                    p.pad = 5.0f + FixedRand(index, 9) * 0.45f;
                    p.currentTime = 0.0f;
                    p.lifeTime = 0.45f + Rand(index, 8) * 0.25f;
                    p.velocity = float3(0.0f, 0.0f, 0.0f);
                    p.scale = float3(10.0f, 4.0f, 0.65f);
                    p.color = float4(0.75f, 0.85f, 1.0f, 1.0f);
                }
                else
                {
                    // 跳ね返る水しぶき
                    p.pad = 4.0f + FixedRand(index, 9) * 0.45f;
                    p.currentTime = 0.0f;
                    p.lifeTime = 0.3f + Rand(index, 8) * 0.3f;
                    p.velocity = float3((Rand(index, 9) - 0.5f) * 260.0f, -(80.0f + Rand(index, 10) * 260.0f), 0.0f);
                    float s = hitMouse ? 12.0f : 7.0f;
                    p.scale = float3(s, s, 0.9f);
                    p.color = float4(0.8f, 0.9f, 1.0f, 1.0f);
                }
            }
        }
        else if (p.pad < 4.5f)
        {
            // 水しぶきの放物線運動
            p.velocity.y += 900.0f * dt;
            p.position.xy += p.velocity.xy * dt;
        }
        else
        {
            // 波紋リングの拡大
            p.scale.x += 95.0f * dt;
            p.scale.y += 38.0f * dt;
        }
        return false;
    }

    if (gCSConstant.mode == 4)
    {
        // mode 4: 雪景色 (pad 8:雪の結晶 / 9:綿雪・積雪 / 10:ダイヤモンドダスト / 11:オーロラ)
        uint snowLayer = GetSnowLayer(index);
        bool isAuroraSpecial = gCSConstant.tornado > 0.5f;

        // スペースキー押下中: オーロラ降臨＆無重力ダイヤモンドダスト演出
        if (isAuroraSpecial)
        {
            ApplySnowAuroraAndDiamondDust(p, index, snowLayer);
            if (p.pad < 10.5f)
            {
                p.position.xy += p.velocity.xy * dt;
                return p.position.y < -120.0f || p.position.x < -250.0f || p.position.x > W + 250.0f;
            }
            return false;
        }

        // スペースキーを離した直後のオーロラ・ダイヤモンドダストは通常の雪へ戻す
        if (p.pad >= 9.5f)
        {
            return true;
        }

        // 地面に積もった雪の処理
        if (p.velocity.z > 0.5f)
        {
            ApplyMouseToSettledSnow(p, index);
            if (p.velocity.z > 0.5f)
            {
                p.currentTime -= dt * 0.78f;
                return false;
            }
        }

        // 静かに舞い降りる雪の横揺れと気流
        float2 snowAir = SampleAirFlow(p.position.xy, t * 0.45f);
        float sway = sin(t * 1.35f + phase) * (gCSConstant.turbulence * 0.75f) + snowAir.x * 26.0f;
        float gentleFloat = cos(t * 1.9f + phase * 1.1f) * 14.0f;
        p.velocity.x += (gCSConstant.wind + sway - p.velocity.x) * 1.8f * dt;
        p.velocity.y += (p.position.z + gentleFloat - p.velocity.y) * 1.5f * dt;
        ApplyMouse(p, 0.55f, false);
        p.position.xy += p.velocity.xy * dt;

        // 空中の雪が地面に着地したら雪原として積もる
        if (snowLayer >= 1u && p.velocity.y > 0.0f)
        {
            float groundY = GetSnowGroundY(index, p.position.x, W, H);
            if (p.position.y >= groundY)
            {
                bool insideScreen = (p.position.x >= -10.0f && p.position.x <= W + 10.0f);
                if (insideScreen && (snowLayer == 2u || Rand(index, 57) < 0.50f))
                {
                    p.position.y = groundY;
                    p.velocity = float3(0.0f, 0.0f, 1.0f);
                    float clumpW = lerp(13.0f, 28.0f, FixedRand(index, 58));
                    p.scale = float3(clumpW, clumpW * 0.52f, 0.90f);
                    p.position.z = (FixedRand(index, 59) - 0.5f) * 0.25f;
                    p.pad = 9.0f + FixedRand(index, 9) * 0.45f;
                    p.currentTime = 0.0f;
                    p.lifeTime = lerp(18.0f, 32.0f, Rand(index, 60));
                    return false;
                }
                return true;
            }
        }
        return p.position.y > H + 50.0f || p.position.x > W + 280.0f || p.position.x < -280.0f;
    }

    if (gCSConstant.mode == 5)
    {
        // mode 5: サイバーパンク (12:ネオンオーブ・走査光 / 13:デジタルコードレイン / 14:サイバーHUDレティクル / 15:ワープリング)
        uint cyberLayer = GetCyberLayer(index);
        bool isCyberBlackHole = gCSConstant.tornado > 0.5f;

        // スペースキー押下中: 電脳ブラックホール（次元収束渦）演出
        if (isCyberBlackHole)
        {
            ApplyCyberBlackHole(p, index, cyberLayer);
            return false;
        }

        // スペースキーを離した直後の収束パーティクルは通常状態へ戻す
        if (p.velocity.z > 1.5f)
        {
            return true;
        }

        // 通常時: 地面には積もらず電脳空間を循環し、マウスに電磁干渉を受ける
        float2 cyberAir = SampleAirFlow(p.position.xy, t * 0.85f);
        if (cyberLayer == 0u)
        {
            // 遠景ネオンオーブ・走査スキャン光
            p.velocity.y += cyberAir.y * (gCSConstant.turbulence * 0.25f) * dt;
            ApplyMouse(p, 0.45f, false);
            p.position.xy += p.velocity.xy * dt;
            float margin = p.scale.x + 140.0f;
            return p.position.x < -margin || p.position.x > W + margin || p.position.y < -margin || p.position.y > H + margin;
        }
        else if (cyberLayer == 1u)
        {
            // デジタルコードレイン: 垂直に降り注ぎながらマウス周囲で電磁偏向する
            p.velocity.x += (gCSConstant.wind * 0.35f - p.velocity.x) * 3.5f * dt;
            p.velocity.y += (p.position.z - p.velocity.y) * 2.5f * dt;
            ApplyMouse(p, 0.55f, false);
            p.position.xy += p.velocity.xy * dt;
            float margin = p.scale.y + 90.0f;
            return p.position.y > H + margin || p.position.y < -margin * 2.0f || p.position.x < -120.0f || p.position.x > W + 120.0f;
        }
        else
        {
            // サイバーHUDレティクル: 空中を漂い、マウスが近づくと電磁反発＋微細なグリッチ揺れを起こす
            float2 targetV = float2(
                gCSConstant.wind * 0.6f + cos(t * 1.2f + phase) * (gCSConstant.turbulence * 0.7f) + cyberAir.x * 32.0f,
                sin(t * 1.5f + phase * 1.3f) * (gCSConstant.turbulence * 0.7f) + cyberAir.y * 32.0f
            );
            p.velocity.xy += (targetV - p.velocity.xy) * 2.0f * dt;
            ApplyMouse(p, 0.90f, false);
            p.position.xy += p.velocity.xy * dt;
            float margin = p.scale.x + 100.0f;
            return p.position.x < -margin || p.position.x > W + margin || p.position.y < -margin || p.position.y > H + margin;
        }
    }

    return false;
}

[numthreads(1024, 1, 1)]
void main(uint3 DTid : SV_DispatchThreadID)
{
    uint index = DTid.x;
    if (index >= gCSConstant.maxParticles)
        return;

    ParticleForGPU p = gParticles[index];
    bool reset = gCSConstant.reset != 0;
    float rotAngle = 0.0f;
    float2 drawScale = p.scale.xy;
    float drawScaleZ = 1.0f;

    if (gCSConstant.mode == 0)
    {
        // ===== 既存の演出(3Dモデル描画 + 3D当たり判定) =====
        p.currentTime += gCSConstant.deltaTime;
        p.pad = 0.0f;
        if (reset || p.currentTime >= p.lifeTime)
        {
            // 寿命到達時の初期化処理 (Emit)
            float r1 = Hash(index + uint(p.currentTime * 1000.0f));
            float r2 = Hash(index * 13 + uint(p.currentTime * 500.0f));
            float r3 = Hash(index * 17 + uint(p.currentTime * 700.0f));

            p.currentTime = 0.0f;
            p.lifeTime = 1.0f + r1 * 2.0f;
            p.position = gCSConstant.emitterPos + float3((r1 - 0.5f) * 2.0f, (r2 - 0.5f) * 2.0f, (r3 - 0.5f) * 2.0f);
            p.velocity = float3((r2 - 0.5f) * 4.0f, (r3 - 0.5f) * 4.0f, (r1 - 0.5f) * 4.0f);
            p.scale = float3(1.0f, 1.0f, 1.0f);
            p.color = float4(r1, r2, r3, 1.0f);
        }
        else
        {
            // Acceleration Field 領域チェック
            if (p.position.x >= gCSConstant.fieldMin.x && p.position.x <= gCSConstant.fieldMax.x &&
                p.position.y >= gCSConstant.fieldMin.y && p.position.y <= gCSConstant.fieldMax.y &&
                p.position.z >= gCSConstant.fieldMin.z && p.position.z <= gCSConstant.fieldMax.z)
            {
                p.velocity += gCSConstant.acceleration * gCSConstant.deltaTime;
            }

            p.position += p.velocity * gCSConstant.deltaTime;

            // 3Dモデルパーティクルの当たり判定
            Resolve3DCollision(p);
        }

        // 透明度フェードアウト
        p.color.a = 1.0f - (p.currentTime / p.lifeTime);
        drawScale = p.scale.xy;
        drawScaleZ = p.scale.z;
    }
    else if (index >= gCSConstant.activeCount)
    {
        // Editorで count を減らした分は非表示(次に増えたとき lifeTime=0 で作り直される)
        p.currentTime = 0.0f;
        p.lifeTime = 0.0f;
        p.scale = float3(0.0f, 0.0f, 0.0f);
        drawScale = float2(0.0f, 0.0f);
    }
    else
    {
        // ===== モード1~5: 画面ピクセル座標で動く演出 =====
        bool fill = reset || p.lifeTime == 0.0f; // 画面全体にばらまいて作る
        p.currentTime += gCSConstant.deltaTime;

        bool respawn = fill || p.currentTime >= p.lifeTime;
        if (!respawn)
            respawn = Step(p, index);
        if (respawn)
            Emit(p, index, fill);

        drawScale = p.scale.xy;
        float t = p.currentTime;
        float fade;
        if (gCSConstant.mode == 5)
        {
            // サイバーパンクモード (12:ネオンオーブ / 13:コードレイン / 14:HUDレティクル / 15:ワープリング)
            if (p.velocity.z > 1.5f)
            {
                // 電脳ブラックホール収束中の回転・発光演出
                fade = 1.0f;
                if (p.pad >= 14.5f)
                {
                    rotAngle = gCSConstant.time * p.position.z + float(index % 628u) * 0.01f;
                }
                else if (p.pad >= 12.5f && p.pad < 13.5f)
                {
                    rotAngle = atan2(p.velocity.y, p.velocity.x) - 1.5707963f;
                }
                else if (p.pad >= 13.5f && p.pad < 14.5f)
                {
                    float dirSign = (index % 2u == 0u) ? 1.0f : -1.0f;
                    rotAngle = gCSConstant.time * 6.5f * dirSign + float(index % 314u) * 0.02f;
                }
            }
            else
            {
                // 通常時のデジタルパルス明滅・HUDレティクルのステップ回転
                fade = saturate(min(t, p.lifeTime - t) / 0.40f);
                float digitalPulse = 0.78f + 0.22f * sin(gCSConstant.time * 8.5f + float(index % 197u) * 0.41f);
                fade *= digitalPulse;
                if (p.pad >= 13.5f && p.pad < 14.5f)
                {
                    float dirSign = (index % 2u == 0u) ? 1.0f : -1.0f;
                    rotAngle = p.position.z + gCSConstant.time * 1.15f * dirSign;
                }
                else if (p.pad >= 12.5f && p.pad < 13.5f)
                {
                    rotAngle = atan2(p.velocity.x, max(abs(p.velocity.y), 1.0f)) * -0.45f;
                }
            }
        }
        else if (gCSConstant.mode == 4)
        {
            // 雪景色モード (pad 8:結晶 / 9:綿雪・積雪 / 10:ダイヤモンドダスト / 11:オーロラ)
            fade = saturate(min(t, p.lifeTime - t) / 0.6f);
            if (p.pad >= 10.5f)
            {
                // オーロラカーテンのゆらめき
                fade = 1.0f;
                rotAngle = p.position.z;
            }
            else if (p.pad >= 9.5f)
            {
                // ダイヤモンドダストの瞬き（キラッと明滅・回転）
                float twinkle = 0.45f + 0.55f * abs(sin(gCSConstant.time * 5.5f + float(index % 199u) * 0.31f));
                fade *= twinkle;
                rotAngle = gCSConstant.time * 1.4f + float(index % 314u) * 0.02f;
            }
            else if (p.velocity.z > 0.5f)
            {
                // 地面に積もった雪
                rotAngle = p.position.z;
            }
            else if (p.pad < 8.5f)
            {
                // 舞い降りる雪の結晶はゆっくり回転しながらきらめく
                float dirSign = (index % 2u == 0u) ? 1.0f : -1.0f;
                rotAngle = gCSConstant.time * 1.25f * dirSign + float(index % 628u) * 0.01f;
            }
        }
        else if (gCSConstant.mode == 3)
        {
            if (p.pad >= 6.5f)
            {
                // 稲妻の電撃閃光
                fade = 1.0f;
                rotAngle = sin(gCSConstant.time * 40.0f + float(index)) * 0.35f;
            }
            else if (p.pad >= 5.5f)
            {
                // 霧の滑らかなフェード
                fade = saturate(min(t, p.lifeTime - t) / 1.2f);
                rotAngle = p.position.z;
            }
            else if (p.pad >= 4.5f)
            {
                // 波紋リングのフェードアウト
                fade = 1.0f - (t / p.lifeTime);
            }
            else if (p.pad >= 3.5f)
            {
                // 水しぶきのフェードアウト
                fade = 1.0f - (t / p.lifeTime);
            }
            else
            {
                // 雨粒（竜巻中は進行方向へ傾く）
                fade = 1.0f;
                rotAngle = (gCSConstant.tornado > 0.5f)
                    ? atan2(p.velocity.x, max(abs(p.velocity.y), 1.0f)) * 0.65f
                    : atan2(p.velocity.x, max(p.velocity.y, 1.0f)) * -0.5f;
            }
        }
        else if (gCSConstant.mode == 2)
        {
            fade = saturate(min(t, p.lifeTime - t) / 0.5f);
            if (p.velocity.z > 0.5f)
            {
                // 地面に積もった花びら
                rotAngle = p.position.z;
            }
            else if (p.pad >= 2.5f)
            {
                // 春の陽光ボケ光（ふわっと明滅）
                float twinkle = 0.65f + 0.35f * sin(gCSConstant.time * 3.0f + float(index % 313u));
                fade *= twinkle;
            }
            else
            {
                // 舞う花びら: 回転＋3D風の裏返りフリップ
                float spinSpeed = (gCSConstant.tornado > 0.5f) ? 4.8f : 2.2f;
                rotAngle = gCSConstant.time * spinSpeed + float(index % 628u) * 0.01f;
                float flip = 0.35f + 0.65f * abs(cos(gCSConstant.time * 4.5f + float(index % 251u) * 0.13f));
                drawScale.y *= flip;
            }
        }
        else
        {
            // 砂漠モード: 出現・消滅を滑らかにフェード（p.position.zは3DのZ座標として保持）
            fade = saturate(min(t, p.lifeTime - t) / 0.8f);
            uint layer = GetDesertLayer(index);
            if (layer >= 2u && p.pad < 1.51f)
            {
                rotAngle = (FixedRand(index, 10) - 0.5f) * 0.25f;
            }
            else if (layer >= 2u)
            {
                // 飛翔中の砂粒は進行方向に傾けてスピード感を出す
                float horizSpeed = max(length(p.velocity.xz), 0.001f);
                rotAngle = atan2(p.velocity.y, horizSpeed);
            }
            else
            {
                float dirSign = (index % 2u == 0u) ? 1.0f : -1.0f;
                rotAngle = FixedRand(index, 10) * 6.283185f + gCSConstant.time * 0.18f * dirSign;
            }
        }

        // 基準アルファとフェード値を出力アルファに反映
        p.color.a = saturate(p.scale.z * fade);
    }

    // 行列計算（Scale * RotateZ * Billboard * Translate）
    float4x4 scaleMatrix =
    {
        drawScale.x, 0, 0, 0,
        0, drawScale.y, 0, 0,
        0, 0, drawScaleZ, 0,
        0, 0, 0, 1
    };

    float c = cos(rotAngle);
    float s = sin(rotAngle);
    float4x4 rotMatrix =
    {
        c, s, 0, 0,
       -s, c, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };

    float4x4 translateMatrix =
    {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        p.position.x, p.position.y, p.position.z, 1
    };

    float4x4 world = mul(mul(mul(scaleMatrix, rotMatrix), gCSConstant.billboard), translateMatrix);
    p.World = world;
    p.WVP = mul(world, gCSConstant.viewProjection);

    gParticles[index] = p;
}