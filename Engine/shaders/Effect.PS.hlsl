#include "Environment.hlsli"
#include "Effect.hlsli"

Texture2D<float> gSceneDepth : register(t2);

// 出力は乗算済みα: a = 0 なら光として足し、a = 1 なら奥を隠す
float4 Opaque(float3 color, float alpha)
{
    return float4(color * alpha, alpha);
}

float4 main(EffectVSOutput input) : SV_TARGET0
{
    // 奥の景色の深度と比べ、隠れる部分を消し、交わる縁をぼかす
    float depth = gSceneDepth.Load(int3(input.position.xy, 0));
    float sceneDepth = 1.0f / max(depth * gEnv.invViewProj._34 + gEnv.invViewProj._44, 1e-6f);
    float behind = sceneDepth - input.viewDepth;
    clip(behind);
    float soft = saturate(behind / input.info.w) * saturate((input.viewDepth - 0.15f) * 2.0f);

    float2 uv = input.local;
    float distSq = dot(uv, uv);
    float seed = input.info.x;
    float desert = input.info.z;
    float3 waterLight = gEnv.ambientSky * 1.5f + gEnv.sunColor * 0.20f;
    float3 sandLight = SandAlbedo(input.worldPosition.xz * 0.35f) * (gEnv.ambientSky * 1.1f + gEnv.sunColor * 0.26f);
    float3 nearLight = EffectLighting(input.worldPosition, float3(0.0f, 1.0f, 0.0f));

    if (input.shape == kShapeGlow)
    {
        clip(1.0f - distSq);
        float falloff = (1.0f - distSq) * (1.0f - distSq);
        float core = smoothstep(0.35f, 0.0f, distSq);
        return float4((input.color.rgb * falloff + input.color.rgb * core * 1.2f + core * dot(input.color.rgb, 0.05f)) * soft, 0.0f);
    }

    if (input.shape == kShapePuff)
    {
        clip(1.0f - distSq);
        float2 q = uv * 1.7f + seed * 37.0f;
        float cloud = EnvNoise(q + input.info.y * 0.7f) * 0.55f + EnvNoise(q * 2.7f) * 0.30f + EnvNoise(q * 6.3f) * 0.15f;
        float alpha = input.color.a * smoothstep(0.06f, 0.60f, (1.0f - distSq) * (cloud * 1.7f - 0.15f)) * soft;
        // 球のように上側を明るく、下側を暗くする
        float3 normal = float3(uv.x, sqrt(saturate(1.0f - distSq)), uv.y);
        float shade = 0.62f + 0.38f * saturate(normal.y * 0.5f + uv.y * 0.5f + cloud * 0.4f);
        float3 light = gEnv.ambientSky * 1.35f + gEnv.sunColor * 0.26f;
        return Opaque(input.color.rgb * (light * shade + nearLight * 0.6f), alpha);
    }

    if (input.shape == kShapeDrop)
    {
        clip(1.0f - distSq);
        float rim = smoothstep(0.25f, 0.95f, distSq);
        float highlight = saturate(1.0f - length(uv - float2(-0.3f, 0.35f)) * 2.4f);
        float3 color = waterLight * (0.65f + rim * 0.7f) + highlight * (gEnv.sunColor * 0.4f + 0.3f) + nearLight * 0.5f;
        color = lerp(color, sandLight, desert);
        return Opaque(color, input.color.a * smoothstep(1.0f, 0.75f, distSq) * soft);
    }

    if (input.shape == kShapeSheet)
    {
        // 縦に引き伸ばしたノイズで、ちぎれる水の筋を作る。時間とともに穴が広がる
        float2 q = float2(uv.x * 2.8f, uv.y * 1.6f - input.info.y * 1.5f) + seed * 51.0f;
        float strands = EnvNoise(q) * 0.55f + EnvNoise(q * float2(3.1f, 2.2f)) * 0.45f;
        float taper = (1.0f - uv.x * uv.x) * (1.0f - uv.y * uv.y);
        float body = strands * (0.35f + taper) - lerp(0.36f, 0.74f, input.info.y);
        clip(body);
        float edge = 1.0f - smoothstep(0.0f, 0.16f, body);
        float3 color = waterLight * (0.30f + 0.55f * edge + 0.40f * strands * strands) + nearLight * 0.4f;
        color = lerp(color, sandLight * (0.75f + 0.5f * strands), desert);
        float alpha = input.color.a * lerp(0.28f, 0.72f, max(edge, desert)) * smoothstep(0.0f, 0.05f, body) * soft;
        return Opaque(color, alpha);
    }

    if (input.shape == kShapeLeaf)
    {
        // 両端がとがった葉の形
        float width = 1.0f - uv.y * uv.y;
        clip(width - abs(uv.x) * 1.15f);
        float vein = smoothstep(0.10f, 0.02f, abs(uv.x));
        float3 albedo = lerp(float3(0.30f, 0.12f, 0.03f), float3(0.62f, 0.36f, 0.10f), seed) * (1.0f - vein * 0.4f);
        float3 light = gEnv.ambientSky * 1.2f + gEnv.sunColor * 0.35f;
        return Opaque(albedo * (light + nearLight), input.color.a * soft);
    }

    if (input.shape == kShapeFreshLeaf)
    {
        float width = 1.0f - uv.y * uv.y;
        clip(width - abs(uv.x) * 1.15f);
        float vein = smoothstep(0.10f, 0.02f, abs(uv.x)) + smoothstep(0.12f, 0.0f, abs(frac(uv.y * 3.0f + abs(uv.x) * 1.5f) - 0.5f)) * 0.35f;
        float3 light = gEnv.ambientSky * 1.6f + gEnv.sunColor * 0.45f; // 日を透かした明るい若葉
        float3 color = input.color.rgb * (light + nearLight) * (1.0f + vein * 0.5f) + input.color.rgb * 0.06f;
        float nearFade = saturate((input.viewDepth - 0.5f) / 1.6f); // 目の前の葉で視界を塞がない
        return Opaque(color, input.color.a * soft * nearFade);
    }

    if (input.shape == kShapeBlade)
    {
        // 根元から先へ細くなる葉
        float v = uv.y * 0.5f + 0.5f;
        float halfWidth = pow(1.0f - v, 0.7f) * (0.55f + 0.45f * saturate(v * 5.0f));
        clip(halfWidth - abs(uv.x));
        float rib = smoothstep(0.25f, 0.0f, abs(uv.x) / max(halfWidth, 1e-3f));
        float3 albedo = lerp(float3(0.04f, 0.13f, 0.03f), float3(0.17f, 0.42f, 0.08f), v);
        float3 color = albedo * (gEnv.ambientSky * 1.5f + gEnv.sunColor * 0.4f + nearLight) + input.color.rgb * (v * v * 0.12f + rib * 0.03f);
        float alpha = input.color.a * soft;
        return float4(color * alpha, alpha * 0.9f);
    }

    if (input.shape == kShapeRing)
    {
        float r = sqrt(distSq);
        clip(1.0f - r);
        float n = input.info.y;
        float angle = atan2(uv.y, uv.x);
        float gust = EnvNoise(float2(angle * 2.5f + seed * 30.0f, r * 3.0f - n * 4.0f)) * 0.6f + EnvNoise(float2(angle * 7.0f - seed * 9.0f, r * 8.0f)) * 0.4f;
        float band = exp(-pow((r - 0.86f) * lerp(7.0f, 16.0f, n), 2.0f));
        float inner = smoothstep(0.35f, 0.86f, r) * step(r, 0.86f) * 0.25f;
        float fade = (1.0f - n) * (1.0f - n) * input.color.a;
        float light = (band + inner) * smoothstep(0.25f, 0.75f, gust);
        return float4(lerp(input.color.rgb, float3(0.9f, 1.0f, 0.9f), band * 0.4f) * (light * fade * 1.5f * soft), 0.0f);
    }

    if (input.shape == kShapeVine)
    {
        // 丸い茎。根元から先へ光の脈が流れる
        float round = sqrt(saturate(1.0f - uv.x * uv.x));
        float bark = EnvNoise(float2(uv.x * 2.0f + seed * 40.0f, uv.y * 9.0f));
        float3 albedo = lerp(float3(0.07f, 0.15f, 0.03f), float3(0.20f, 0.36f, 0.08f), bark);
        float pulse = pow(saturate(sin(uv.y * 1.6f - gEnv.time * 16.0f + seed * 6.0f) * 0.5f + 0.5f), 6.0f);
        float3 color = albedo * (gEnv.ambientSky * 1.4f + gEnv.sunColor * 0.35f + nearLight) * (0.35f + 0.65f * round);
        color += input.color.rgb * (pulse * (0.3f + 0.7f * round) * 0.9f + 0.06f);
        float alpha = smoothstep(0.0f, 0.35f, round) * soft;
        return Opaque(color, alpha);
    }

    if (input.shape == kShapeGrain)
    {
        clip(1.0f - distSq);
        return Opaque(sandLight * 1.25f + nearLight * 0.3f, input.color.a * (1.0f - distSq) * soft);
    }

    if (input.shape == kShapeWall)
    {
        float v = uv.y;
        float2 q = float2(uv.x * 1.8f, v * 1.2f - gEnv.time * 1.4f) + seed;
        float strands = EnvNoise(q) * 0.5f + EnvNoise(q * float2(2.9f, 1.7f)) * 0.5f;
        float body = strands + (1.0f - v) * 0.75f - 0.52f - input.info.y * 0.25f;
        clip(body);
        float foam = 1.0f - smoothstep(0.0f, 0.22f, body);
        float3 deep = lerp(float3(0.05f, 0.14f, 0.17f), input.color.rgb, 0.35f) * (gEnv.ambientSky * 2.0f + gEnv.sunColor * 0.2f);
        float3 color = lerp(deep, waterLight * 1.35f, saturate(foam + v * 0.35f));
        color = lerp(color, sandLight * (0.7f + 0.6f * strands), desert) + nearLight * 0.35f;
        color += input.color.rgb * foam * 0.5f;
        float alpha = input.color.a * lerp(0.62f, 0.95f, max(foam, desert)) * smoothstep(0.0f, 0.04f, body) * soft;
        alpha *= saturate((input.viewDepth - 1.5f) / 5.0f); // カメラの目の前を通る・止まる波は透かす
        return Opaque(color, alpha);
    }

    if (input.shape == kShapeOrb)
    {
        // 本体は半径 1/2.4 の球。表面を渦巻く模様と、外側の光のにじみで描く
        float r = sqrt(distSq) * 2.4f;
        float3 glow = input.color.rgb * (0.13f / (0.12f + r * r * 0.60f)) * saturate(1.0f - distSq) * saturate(1.0f - distSq);
        float alpha = 0.0f;
        if (r < 1.0f)
        {
            float z = sqrt(1.0f - r * r);
            float2 s = uv * 2.4f / (0.55f + z); // 球面らしく中央を膨らませる
            float spin = gEnv.time * 3.2f + length(s) * 2.2f;
            float sinA, cosA;
            sincos(spin, sinA, cosA);
            s = float2(s.x * cosA - s.y * sinA, s.x * sinA + s.y * cosA);
            float swirl = EnvNoise(s * 2.6f + gEnv.time * 1.3f) * 0.6f + EnvNoise(s * 6.1f - gEnv.time * 2.1f) * 0.4f;
            float veins = pow(saturate(1.0f - abs(swirl - 0.5f) * 5.0f), 2.0f);
            float rim = pow(1.0f - z, 1.6f);
            alpha = smoothstep(1.0f, 0.90f, r);
            float3 body = input.color.rgb * (0.06f + 1.5f * veins + 1.3f * rim) + veins * 0.25f;
            glow = lerp(glow, body, alpha);
        }
        return float4(glow * input.color.a, alpha * 0.92f * input.color.a) * soft;
    }

    // kShapeFlash: 中心の光と放射状の筋、広がる輪
    clip(1.0f - distSq);
    float r = sqrt(distSq);
    float n = input.info.y;
    float angle = atan2(uv.y, uv.x);
    float rays = pow(EnvNoise(float2(angle * 3.2f + 20.0f, seed * 17.0f)), 3.0f) * 2.0f;
    float center = exp(-r * r * lerp(7.0f, 16.0f, n));
    float ring = exp(-pow((r - n * 0.85f) * 11.0f, 2.0f)) * 0.5f;
    float fade = (1.0f - n) * (1.0f - n) * (1.0f - r);
    float3 flash = input.color.rgb * (center * 1.6f + rays * (1.0f - r) * 0.7f + ring) + center * 0.9f;
    return float4(flash * fade * soft, 0.0f);
}
