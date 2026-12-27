#include "Environment.hlsli"

Texture2D<float> gSceneDepth : register(t2);

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

// カメラから見える物までの空気を区切って進み、日の当たる区間だけ明るくする（光の筋）
// 出力は乗算済みα: rgb = 霧が足す光, a = 奥の景色を隠す割合
float4 main(VSOutput input) : SV_TARGET0
{
    static const int kSteps = 64;
    static const float kMaxDistance = 75.0f;

    float depth = gSceneDepth.Load(int3(input.position.xy, 0));
    float2 ndc = float2(input.texcoord.x * 2.0f - 1.0f, 1.0f - input.texcoord.y * 2.0f);
    float4 world = mul(float4(ndc, depth, 1.0f), gEnv.invViewProj);
    float3 toPixel = world.xyz / world.w - gEnv.cameraPosition;
    float pixelDistance = length(toPixel);
    float3 dir = toPixel / max(pixelDistance, 1e-4f);
    float rayLength = min(pixelDistance, kMaxDistance);

    // 前方散乱: 太陽の方を向くほど強く光る
    float cosTheta = dot(dir, -gEnv.sunDirection);
    static const float g = 0.62f;
    float phase = (1.0f - g * g) / pow(max(1.0f + g * g - 2.0f * g * cosTheta, 1e-3f), 1.5f) * 0.25f + 0.10f;
    float3 sunScatter = gEnv.sunColor * (phase * gEnv.shaftIntensity);

    // 区切りの縞をぼかすため、画素ごとに開始位置をずらす
    float jitter = frac(52.9829189f * frac(dot(input.position.xy, float2(0.06711056f, 0.00583715f))));
    float stepLength = rayLength / kSteps;
    float transmittance = 1.0f;
    float3 scattered = float3(0.0f, 0.0f, 0.0f);

    [loop]
    for (int i = 0; i < kSteps; ++i)
    {
        float3 p = gEnv.cameraPosition + dir * ((i + jitter) * stepLength);
        float heightFade = exp(-max(p.y - gEnv.waterY, 0.0f) * gEnv.fogHeightFalloff);
        float absorbed = 1.0f - exp(-gEnv.fogDensity * heightFade * stepLength);
        // 手前の空気は薄く見せ、足元と水面の色を保つ
        float nearFade = smoothstep(2.0f, 18.0f, (i + jitter) * stepLength);
        float3 light = gEnv.hazeColor + sunScatter * (nearFade * SampleShadowOnce(p));
        scattered += light * (absorbed * transmittance);
        transmittance *= 1.0f - absorbed;
    }
    // 光の筋が重なっても奥の建物が白く飛ばないよう、明るい側をなだらかに抑える
    scattered /= 1.0f + max(scattered.r, max(scattered.g, scattered.b)) * 1.2f;
    return float4(scattered, 1.0f - transmittance);
}
