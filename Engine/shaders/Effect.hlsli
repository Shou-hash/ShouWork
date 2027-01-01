#ifndef EFFECT_HLSLI
#define EFFECT_HLSLI

// EffectRenderer.h の EffectType と同じ並び
static const uint kTypeWaterColumn = 0; // 水柱（砂漠では砂柱）
static const uint kTypeSparks = 1;      // 弾ける火花
static const uint kTypeCotton = 2;      // 縫い目から飛び出す綿
static const uint kTypeGather = 3;      // 中心へ吸い込まれる光の粒
static const uint kTypeSandWind = 4;    // カメラの周りを流れる砂
static const uint kTypeDust = 5;        // 広がる砂煙・水煙
static const uint kTypeAura = 6;        // 周りを渦巻いて昇る光の粒
static const uint kTypeTrail = 7;       // 動く物の後ろに残る光の尾
static const uint kTypeBubbles = 8;     // 水面の泡
static const uint kTypeEmbers = 9;      // 体から昇る燃えかす
static const uint kTypeLeaves = 10;     // 枯れて舞う葉
static const uint kTypeOrb = 11;        // エネルギー弾の本体
static const uint kTypeWaterWall = 12;  // 輪になって広がる水の壁
static const uint kTypeFlash = 13;      // 衝撃の閃光
static const uint kTypeLifeMotes = 14;  // 地面から昇る花粉の光
static const uint kTypeSprouts = 15;    // 足元から芽吹く草
static const uint kTypeLeafSpiral = 16; // 動く物の周りを巻く若葉
static const uint kTypeLeafBurst = 17;  // 弾け飛ぶ若葉
static const uint kTypeWindRing = 18;   // 向きに垂直な面で広がる風の輪
static const uint kTypeVine = 19;       // 伸びる蔓

// 粒の描き方
static const uint kShapeGlow = 0;  // 光る点
static const uint kShapePuff = 1;  // 煙・綿
static const uint kShapeDrop = 2;  // 水滴
static const uint kShapeSheet = 3; // ちぎれた水の膜
static const uint kShapeLeaf = 4;
static const uint kShapeOrb = 5;
static const uint kShapeWall = 6;
static const uint kShapeFlash = 7;
static const uint kShapeGrain = 8; // 流れる砂粒
static const uint kShapeFreshLeaf = 9; // 若葉（色は粒ごとに指定）
static const uint kShapeBlade = 10;    // 草の葉
static const uint kShapeRing = 11;     // 風の輪
static const uint kShapeVine = 12;     // 蔓の節

// EffectRenderer.h の EffectData と同じ並び
struct EffectData
{
    float3 position;
    float age;
    float3 direction; // 向き・速度。水の壁では x: 広がる速さ, y: 最大半径
    float duration;   // 粒を出し続ける秒数（一度に弾ける種類では使わない）
    float3 color;
    float size;
    uint type;
    float seed;
    float strength;
    float padding;
};

struct EffectVSOutput
{
    float4 position : SV_POSITION;
    float2 local : TEXCOORD0;                  // 粒の中の位置 (-1〜1)
    float3 worldPosition : TEXCOORD1;
    float viewDepth : TEXCOORD2;
    nointerpolation float4 color : TEXCOORD3;  // rgb: 色, a: 濃さ
    nointerpolation float4 info : TEXCOORD4;   // x: 粒ごとの乱数, y: 粒の進み具合(0〜1), z: 砂漠の度合い, w: 奥の物と交わる縁をぼかす幅
    nointerpolation uint shape : TEXCOORD5;
};

#endif
