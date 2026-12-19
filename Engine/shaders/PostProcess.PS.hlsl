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
Texture2D<float4> gBloomTex : register(t1);
SamplerState gSampler : register(s0);

float3 ACESFilm(float3 x)
{
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return saturate((x * (a * x + b)) / (x * (c * x + d) + e));
}

float3 SampleSceneColor(float2 uv)
{
    if (gParams.chromaticAberration > 1e-5f)
    {
        float2 dir = uv - float2(0.5f, 0.5f);
        float2 shift = dir * gParams.chromaticAberration;
        float r = gSceneTex.Sample(gSampler, uv + shift).r;
        float g = gSceneTex.Sample(gSampler, uv).g;
        float b = gSceneTex.Sample(gSampler, uv - shift).b;
        return float3(r, g, b);
    }
    return gSceneTex.Sample(gSampler, uv).rgb;
}

float4 main(VSOutput input) : SV_TARGET0
{
    float2 uv = input.texcoord;
    float4 rawSample = gSceneTex.Sample(gSampler, uv);

    if (gParams.enablePostProcess == 0)
    {
        return rawSample;
    }

    // 1. ベース色 + 放射状ブラー / 色収差
    float3 color = float3(0.0f, 0.0f, 0.0f);
    if (gParams.radialBlurStrength > 1e-5f)
    {
        const int kSamples = 8;
        float2 center = float2(gParams.radialBlurCenterX, gParams.radialBlurCenterY);
        float2 toCenter = center - uv;
        [unroll]
        for (int i = 0; i < kSamples; ++i)
        {
            float t = (float) i / (float) kSamples;
            float2 sampleUV = uv + toCenter * (t * gParams.radialBlurStrength);
            color += SampleSceneColor(sampleUV);
        }
        color /= (float) kSamples;
    }
    else
    {
        color = SampleSceneColor(uv);
    }

    // 2. Bloom 加算合成
    if (gParams.enableBloom != 0)
    {
        float3 bloom = gBloomTex.Sample(gSampler, uv).rgb;
        color += bloom * gParams.bloomIntensity;
    }

    // 3. 露出 & ACES Filmic トーンマッピング
    color *= gParams.exposure;
    if (gParams.enableToneMapping != 0)
    {
        color = ACESFilm(color);
    }

    // 4. カラーグレーディング (明度・コントラスト・彩度・グレースケール・セピア)
    color += gParams.brightness;
    color = (color - 0.5f) * gParams.contrast + 0.5f;

    float luma = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
    color = lerp(float3(luma, luma, luma), color, gParams.saturation);

    if (gParams.grayscale > 1e-4f)
    {
        float g = dot(color, float3(0.2126f, 0.7152f, 0.0722f));
        color = lerp(color, float3(g, g, g), saturate(gParams.grayscale));
    }
    if (gParams.sepia > 1e-4f)
    {
        float3 sepiaColor;
        sepiaColor.r = dot(color, float3(0.393f, 0.769f, 0.189f));
        sepiaColor.g = dot(color, float3(0.349f, 0.686f, 0.168f));
        sepiaColor.b = dot(color, float3(0.272f, 0.534f, 0.131f));
        color = lerp(color, sepiaColor, saturate(gParams.sepia));
    }

    // 5. ヴィネット
    if (gParams.enableVignette != 0 && gParams.vignetteIntensity > 1e-4f)
    {
        float2 centered = uv * 2.0f - 1.0f;
        float dist = length(centered);
        float vig = saturate(1.0f - pow(saturate(dist * 0.75f), max(gParams.vignettePower, 0.1f)) * gParams.vignetteIntensity);
        color *= vig;
    }

    // 6. 任意のガンマ補正
    color = max(color, 0.0f);
    if (abs(gParams.gamma - 1.0f) > 1e-4f)
    {
        color = pow(color, 1.0f / max(gParams.gamma, 0.05f));
    }

    return float4(saturate(color), rawSample.a);
}