#include "Environment.hlsli"

static const uint kMaxMarkers = 2;

// ScreenEffect.h の ScreenEffectParams と同じ並び
struct ScreenEffectParams
{
    float aspect;
    float time;
    float letterbox;
    float speedLines;
    float2 speedDirection;
    float lifeGlow;
    float impact;
    float reticle;
    float lock;
    float isHead;
    float padding;
    float4 markers[kMaxMarkers];
};
ConstantBuffer<ScreenEffectParams> gScreen : register(b0);

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

// 太さ width の線を、縁を1画素分ぼかして描く。d は線の中心からの距離
float Stroke(float d, float width, float pixel)
{
    return smoothstep(width * 0.5f + pixel, width * 0.5f - pixel, abs(d));
}

float2 Rotate(float2 p, float angle)
{
    float s, c;
    sincos(angle, s, c);
    return float2(p.x * c - p.y * s, p.x * s + p.y * c);
}

// 4つ角のかぎ括弧
float Brackets(float2 p, float halfSize, float cornerLength, float width, float pixel)
{
    float2 q = abs(p);
    float horizontal = Stroke(q.y - halfSize, width, pixel) * step(halfSize - cornerLength, q.x) * step(q.x, halfSize + width * 0.5f);
    float vertical = Stroke(q.x - halfSize, width, pixel) * step(halfSize - cornerLength, q.y) * step(q.y, halfSize + width * 0.5f);
    return max(horizontal, vertical);
}

// 照準の形。x: 線の濃さ, y: 光のにじみ
float2 ReticleShape(float2 p, float pixel)
{
    float lock = gScreen.lock;
    float r = length(p);
    float angle = atan2(p.y, p.x);

    // 中心の点と細い輪。狙いが定まると輪が締まる
    float ringRadius = lerp(0.075f, 0.048f, lock);
    float shape = smoothstep(0.0065f + pixel, 0.0065f - pixel, r);
    float ring = Stroke(r - ringRadius, 0.0042f, pixel);
    shape = max(shape, ring * lerp(0.75f, 1.0f, lock));

    // 輪の外を回る4枚の葉。定まると内側へ閉じて止まる
    float2 q = Rotate(p, gScreen.time * 0.6f * (1.0f - lock) + 0.7854f * lock);
    float quarter = 1.5708f;
    float leafAngle = frac((atan2(q.y, q.x) + 0.7854f) / quarter) * quarter - 0.7854f;
    float2 leaf = float2(r * cos(leafAngle), r * sin(leafAngle));
    float leafStart = lerp(0.098f, 0.058f, lock), leafEnd = lerp(0.140f, 0.100f, lock);
    float v = (leaf.x - leafStart) / (leafEnd - leafStart);
    if (v > 0.0f && v < 1.0f)
    {
        float halfWidth = 0.0125f * sin(v * 3.14159f) * (1.25f - v * 0.5f);
        float outline = Stroke(abs(leaf.y) - halfWidth, 0.0036f, pixel);
        float fill = smoothstep(halfWidth + pixel, halfWidth - pixel, abs(leaf.y)) * lerp(0.28f, 0.85f, lock);
        shape = max(shape, max(outline, fill));
    }

    // 定まった瞬間に外側から寄ってくる括弧
    if (lock > 0.02f)
    {
        float size = lerp(0.26f, 0.135f, smoothstep(0.0f, 1.0f, lock)) * (1.0f + 0.03f * sin(gScreen.time * 7.0f));
        shape = max(shape, Brackets(p, size, size * 0.32f, 0.0055f, pixel) * lock);
    }
    // 頭を狙っているときは、上下左右に印を足す
    if (gScreen.isHead > 0.5f)
    {
        float2 a = abs(p);
        float tick = max(Stroke(a.x, 0.0045f, pixel) * step(0.150f, a.y) * step(a.y, 0.178f), Stroke(a.y, 0.0045f, pixel) * step(0.150f, a.x) * step(a.x, 0.178f));
        shape = max(shape, tick * lock);
    }
    float halo = exp(-abs(r - ringRadius) * 34.0f) * 0.35f + exp(-r * 20.0f) * 0.25f * lock;
    return float2(shape, halo);
}

// 出力は乗算済みα: a = 0 なら光として足し、a = 1 なら奥を隠す
float4 main(VSOutput input) : SV_TARGET0
{
    float2 ndc = float2(input.texcoord.x * 2.0f - 1.0f, 1.0f - input.texcoord.y * 2.0f);
    float2 p = float2(ndc.x * gScreen.aspect, ndc.y); // 画面の高さの半分を 1 とする座標
    float pixel = abs(ddy(p.y)) * 0.75f;
    float3 light = float3(0.0f, 0.0f, 0.0f);
    float keep = 1.0f; // 奥の景色を残す割合

    // 突進の速度線: 流れる向きに引き伸ばしたノイズを、画面の端ほど濃く描く
    if (gScreen.speedLines > 0.01f)
    {
        float2 dir = gScreen.speedDirection;
        float amount = length(dir);
        float2 flow;
        float edge;
        if (amount > 0.3f)
        {
            dir /= amount;
            float across = dot(p, float2(-dir.y, dir.x));
            flow = float2(across * 34.0f, dot(p, dir) * 1.3f + gScreen.time * 11.0f);
            edge = smoothstep(0.30f, 0.95f, abs(across));
        }
        else
        {
            flow = float2(atan2(p.y, p.x) * 26.0f, length(p) * 1.2f - gScreen.time * 7.0f);
            edge = smoothstep(0.55f, 1.35f, length(p));
        }
        float lines = pow(EnvNoise(flow), 5.0f) * 1.3f + pow(EnvNoise(flow * float2(2.7f, 1.4f) + 9.0f), 7.0f);
        light += lerp(float3(0.75f, 1.0f, 0.78f), float3(0.35f, 1.0f, 0.35f), EnvNoise(flow.xx * 0.4f)) * (lines * edge * gScreen.speedLines * 0.50f);
        keep *= 1.0f - edge * gScreen.speedLines * 0.18f;
    }

    // 森の力: 画面の縁から葉脈が伸び、緑の光がにじむ
    if (gScreen.lifeGlow > 0.01f)
    {
        float2 q = abs(ndc);
        float border = max(q.x, q.y) + (EnvNoise(p * 2.3f + gScreen.time * 0.25f) - 0.5f) * 0.30f;
        float reach = smoothstep(1.02f - 0.34f * gScreen.lifeGlow, 1.12f, border);
        float vein = pow(1.0f - abs(EnvNoise(p * 4.6f) * 2.0f - 1.0f), 10.0f) + pow(1.0f - abs(EnvNoise(p * 9.5f + 5.0f) * 2.0f - 1.0f), 12.0f) * 0.6f;
        light += (float3(0.16f, 0.52f, 0.13f) * reach * 0.55f + float3(0.55f, 1.0f, 0.38f) * vein * reach * 0.75f) * gScreen.lifeGlow;
    }

    // 命中の光: 中心から放射状に走る
    if (gScreen.impact > 0.01f)
    {
        float angle = atan2(p.y, p.x);
        float rays = pow(EnvNoise(float2(angle * 9.0f + 40.0f, 3.0f)), 3.0f);
        light += float3(0.75f, 1.0f, 0.68f) * (gScreen.impact * (0.10f + rays * smoothstep(0.15f, 1.2f, length(p)) * 0.9f));
    }

    // 狙える部位の印
    if (gScreen.reticle > 0.01f)
    {
        [unroll]
        for (uint i = 0; i < kMaxMarkers; ++i)
        {
            float4 marker = gScreen.markers[i];
            if (marker.w <= 0.01f)
            {
                continue;
            }
            float2 rel = p - float2(marker.x * gScreen.aspect, marker.y);
            float size = clamp(marker.z * 0.16f, 0.016f, 0.05f);
            float diamond = abs(rel.x) + abs(rel.y);
            float pulse = frac(gScreen.time * 0.7f + i * 0.5f);
            float shape = Stroke(diamond - size, 0.0048f, pixel) + Stroke(diamond - size * (1.0f + pulse * 1.3f), 0.003f, pixel) * (1.0f - pulse) * 0.6f;
            shape = saturate(shape + smoothstep(size * 0.35f + pixel, size * 0.35f - pixel, diamond));
            float alpha = shape * marker.w * gScreen.reticle;
            keep *= 1.0f - alpha * 0.75f;
            light = light * (1.0f - alpha) + float3(1.0f, 0.42f, 0.16f) * (alpha * 1.15f);
        }

        float2 reticle = ReticleShape(p, pixel) * gScreen.reticle;
        // 明るい背景でも見えるよう、線の周りをわずかに暗くする
        float shadow = ReticleShape(p + float2(-0.0035f, 0.0035f), pixel * 2.0f).x * gScreen.reticle;
        keep *= (1.0f - shadow * 0.55f) * (1.0f - reticle.x);
        light *= 1.0f - reticle.x;
        float3 color = lerp(float3(0.80f, 1.0f, 0.76f), float3(1.0f, 0.74f, 0.20f), gScreen.lock);
        light += color * (reticle.x * 1.25f + reticle.y * 0.28f);
    }

    // 黒帯
    if (gScreen.letterbox > 0.0f)
    {
        float bar = smoothstep(1.0f - 0.22f * gScreen.letterbox - pixel, 1.0f - 0.22f * gScreen.letterbox + pixel, abs(ndc.y));
        light *= 1.0f - bar;
        keep *= 1.0f - bar;
    }
    return float4(light, 1.0f - keep);
}
