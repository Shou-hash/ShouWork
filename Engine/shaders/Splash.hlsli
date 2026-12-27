struct SplashVSOutput
{
    float4 position : SV_POSITION;
    float2 local : TEXCOORD0;               // 粒の中の位置 (-1〜1)
    nointerpolation float2 alphaAndType : TEXCOORD1; // x: 濃さ, y: 0=水滴 1=霧状のしぶき
};
