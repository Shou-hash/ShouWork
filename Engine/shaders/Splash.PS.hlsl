#include "Environment.hlsli"
#include "Splash.hlsli"

float4 main(SplashVSOutput input) : SV_TARGET0
{
    float distSq = dot(input.local, input.local);
    clip(1.0f - distSq);

    float3 light = gEnv.ambientSky * 1.6f + gEnv.sunColor * 0.22f;
    if (input.alphaAndType.y > 0.5f)
    {
        // 霧状のしぶき: 中心が濃く縁へ消える
        float soft = 1.0f - distSq;
        return float4(light, input.alphaAndType.x * soft * soft);
    }

    // 水滴: 縁が明るく、上側に小さな照り返し
    float rim = smoothstep(0.25f, 0.95f, distSq);
    float highlight = saturate(1.0f - length(input.local - float2(-0.3f, 0.35f)) * 2.4f);
    float3 color = light * (0.65f + rim * 0.7f) + highlight * (gEnv.sunColor * 0.4f + 0.35f);
    float alpha = input.alphaAndType.x * smoothstep(1.0f, 0.75f, distSq);
    return float4(color, alpha);
}
