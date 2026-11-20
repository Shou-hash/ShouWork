#include "Object3d.hlsli"

ConstantBuffer<Material> gMaterial : register(b0);

// 平行光源の構造体と定数バッファ
struct DirectionalLight
{
    float4 color;
    float3 direction;
    float intensity;
};
ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

// カメラの構造体と定数バッファ
struct Camera
{
    float3 worldPosition;
};
ConstantBuffer<Camera> gCamera : register(b2);

Texture2D<float4> gTexture : register(t0);
SamplerState gSampler : register(s0);

struct PixelShaderOutput
{
    float4 color : SV_TARGET0;
};

PixelShaderOutput main(VertexShaderOutput input)
{
    PixelShaderOutput output;

    // UV座標変換とテクスチャサンプリング
    float4 transformedUV = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);

    // 2値抜き (Binary Alpha) 処理
    if (textureColor.a <= 0.5f)
    {
        discard;
    }

    float3 normal = normalize(input.normal);
    float3 lightDir = normalize(gDirectionalLight.direction);

    // === Lighting方式の分岐 ===
    if (gMaterial.enableLighting == 1) // Lambert
    {
        float NdotL = dot(normal, -lightDir);
        float lambert = max(NdotL, 0.0f);

        output.color.rgb = gMaterial.color.rgb * textureColor.rgb * gDirectionalLight.color.rgb * lambert * gDirectionalLight.intensity;
        output.color.a = gMaterial.color.a * textureColor.a;
    }
    else if (gMaterial.enableLighting == 2) // Half Lambert
    {
        float NdotL = dot(normal, -lightDir);
        float halfLambert = saturate(NdotL * 0.5f + 0.5f);
        halfLambert = halfLambert * halfLambert;

        output.color.rgb = gMaterial.color.rgb * textureColor.rgb * gDirectionalLight.color.rgb * halfLambert * gDirectionalLight.intensity;
        output.color.a = gMaterial.color.a * textureColor.a;
    }
    else if (gMaterial.enableLighting == 3) // Phong Reflection Model
    {
        float NdotL = dot(normal, -lightDir);
        float cos = saturate(NdotL * 0.5f + 0.5f);
        cos = cos * cos;

        // カメラへの方向を算出
        float3 toEye = normalize(gCamera.worldPosition - input.worldPosition);
        // 入射光の反射ベクトルを求める
        float3 reflectLight = reflect(lightDir, normal);
        // 鏡面反射の強度を求める（pow(0, x)によるNaN発生を防止）
        float RdotE = dot(reflectLight, toEye);
        float specularPow = 0.0f;
        if (RdotE > 0.0f)
        {
            specularPow = pow(RdotE, max(gMaterial.shininess, 1.0f));
        }

        // 拡散反射
        float3 diffuse = gMaterial.color.rgb * textureColor.rgb * gDirectionalLight.color.rgb * cos * gDirectionalLight.intensity;
        // 鏡面反射
        float3 specular = gDirectionalLight.color.rgb * gDirectionalLight.intensity * specularPow * float3(1.0f, 1.0f, 1.0f);

        // 拡散反射 + 鏡面反射
        output.color.rgb = diffuse + specular;
        output.color.a = gMaterial.color.a * textureColor.a;
    }
    else if (gMaterial.enableLighting == 4) // Blinn-Phong Reflection Model
    {
        float NdotL = dot(normal, -lightDir);
        float cos = saturate(NdotL * 0.5f + 0.5f);
        cos = cos * cos;

        // カメラへの方向を算出
        float3 toEye = normalize(gCamera.worldPosition - input.worldPosition);
        // ハーフベクトルを求める
        float3 halfVector = normalize(-lightDir + toEye);
        // 鏡面反射の強度を求める（pow(0, x)によるNaN発生を防止）
        float NDotH = dot(normal, halfVector);
        float specularPow = 0.0f;
        if (NDotH > 0.0f)
        {
            specularPow = pow(NDotH, max(gMaterial.shininess, 1.0f));
        }

        // 拡散反射
        float3 diffuse = gMaterial.color.rgb * textureColor.rgb * gDirectionalLight.color.rgb * cos * gDirectionalLight.intensity;
        // 鏡面反射
        float3 specular = gDirectionalLight.color.rgb * gDirectionalLight.intensity * specularPow * float3(1.0f, 1.0f, 1.0f);

        // 拡散反射 + 鏡面反射
        output.color.rgb = diffuse + specular;
        output.color.a = gMaterial.color.a * textureColor.a;
    }
    else // 0: Lighting なし
    {
        output.color = gMaterial.color * textureColor;
    }

    return output;
}