struct VertexShaderOutput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD0;
    float3 normal : NORMAL0;
    float3 worldPosition : POSITION0;
};

struct VertexShaderInput
{
    float4 position : POSITION0;
    float2 texcoord : TEXCOORD0;
    float3 normal : NORMAL0;
    int4 boneIndices : INDEX0;
    float4 boneWeights : WEIGHT0;
};

struct Material
{
    float4 color;
    uint enableLighting;
    float waterTime;
    float translucency; // 葉のように裏からの光を通す度合い (0〜1)
    float padding;
    float4x4 uvTransform;
    float shininess;
    float3 padding2;
};