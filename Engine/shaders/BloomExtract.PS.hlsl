struct VSOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

struct PostProcessParams
{
    uint enablePostProcess;
    uint enableBloom;
    uint enableToneMapping;
    uint enableVignette;

    float bloomThreshold;
    float bloomSoftKnee;
    float bloomIntensity;
    float exposure;

    float vignetteIntensity;
    float vignettePower;
    float chromaticAberration;
    float radialBlurStrength;

    float radialBlurCenterX;
    float radialBlurCenterY;
    float grayscale;
    float sepia;

    float contrast;
    float saturation;
    float brightness;
    float gamma;
};

ConstantBuffer<PostProcessParams> gParams : register(b0);
Texture2D<float4> gSceneTex : register(t0);
SamplerState gSampler : register(s0);

float4 main(VSOutput input) : SV_TARGET0
{
    float3 color = gSceneTex.Sample(gSampler, input.texcoord).rgb;
    float brightness = max(color.r, max(color.g, color.b));

    // ソフトニー付き高輝度抽出
    float knee = gParams.bloomThreshold * gParams.bloomSoftKnee + 1e-5f;
    float soft = brightness - gParams.bloomThreshold + knee;
    soft = clamp(soft, 0.0f, 2.0f * knee);
    soft = (soft * soft) / (4.0f * knee + 1e-5f);

    float contribution = max(soft, brightness - gParams.bloomThreshold);
    contribution /= max(brightness, 1e-5f);

    return float4(color * max(contribution, 0.0f), 1.0f);
}