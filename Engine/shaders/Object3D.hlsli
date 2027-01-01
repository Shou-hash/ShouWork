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
    float surfaceType; // 0: 地形・建物（砂漠化で砂に覆われる） / 1: キャラクター
    float4x4 uvTransform;
    float shininess;
    float glow;     // キャラクターの赤・橙の部分を光らせる強さ
    float flash;    // 攻撃を受けた瞬間に白く光る度合い (0〜1)
    float dissolve; // 燃え尽きるように消える度合い (0〜1)
};