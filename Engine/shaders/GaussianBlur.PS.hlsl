struct VSOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
};

struct BlurParams
{
    float2 texelSize;
    float2 direction;
    float spread;
    float3 padding;
};

ConstantBuffer<BlurParams> gBlur : register(b0);
Texture2D<float4> gInputTex : register(t0);
SamplerState gSampler : register(s0);

static const float kWeights[5] =
{
    0.2270270f,
    0.1945946f,
    0.1216216f,
    0.0540540f,
    0.0162160f
};

float4 main(VSOutput input) : SV_TARGET0
{
    float2 stepOffset = gBlur.texelSize * gBlur.direction * gBlur.spread;
    float3 result = gInputTex.Sample(gSampler, input.texcoord).rgb * kWeights[0];

    [unroll]
    for (int i = 1; i < 5; ++i)
    {
        float2 offset = stepOffset * (float) i;
        result += gInputTex.Sample(gSampler, input.texcoord + offset).rgb * kWeights[i];
        result += gInputTex.Sample(gSampler, input.texcoord - offset).rgb * kWeights[i];
    }

    return float4(result, 1.0f);
}