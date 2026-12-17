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

// ポイントライトの構造体と定数バッファ
struct PointLight
{
    float4 color; //!< ライトの色
    float3 position; //!< ライトの位置
    float intensity; //!< 輝度
    float radius; //!< ライトの届く最大距離
    float decay; //!< 減衰率
};
ConstantBuffer<PointLight> gPointLight : register(b3);

// スポットライトの構造体と定数バッファ
struct SpotLight
{
    float4 color; //!< ライトの色
    float3 position; //!< ライトの位置
    float intensity; //!< 輝度
    float3 direction; //!< スポットライトの方向
    float distance; //!< ライトの届く最大距離
    float decay; //!< 減衰率
    float cosAngle; //!< スポットライトの余弦（外角）
    float cosFalloffStart; //!< Falloff開始角度の余弦（内角）
};
ConstantBuffer<SpotLight> gSpotLight : register(b4);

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
    else if (gMaterial.enableLighting == 4) // Blinn-Phong Reflection Model (DirectionalLight + PointLight)
    {
        // カメラへの方向を算出
        float3 toEye = normalize(gCamera.worldPosition - input.worldPosition);

        // --- 1. 平行光源 (DirectionalLight) ---
        float NdotL = dot(normal, -lightDir);
        float cos = saturate(NdotL * 0.5f + 0.5f);
        cos = cos * cos;

        float3 halfVector = normalize(-lightDir + toEye);
        float NDotH = dot(normal, halfVector);
        float specularPow = 0.0f;
        if (NDotH > 0.0f)
        {
            specularPow = pow(NDotH, max(gMaterial.shininess, 1.0f));
        }

        float3 diffuseDirectionalLight = gMaterial.color.rgb * textureColor.rgb * gDirectionalLight.color.rgb * cos * gDirectionalLight.intensity;
        float3 specularDirectionalLight = gDirectionalLight.color.rgb * gDirectionalLight.intensity * specularPow * float3(1.0f, 1.0f, 1.0f);

        // --- 2. ポイントライト (PointLight) ---
        float3 toPointLight = gPointLight.position - input.worldPosition;
        float distance = length(toPointLight); // ポイントライトへの距離
        float3 pointLightDirection = (distance > 1e-5f) ? (-toPointLight / distance) : float3(0.0f, -1.0f, 0.0f);

        // 距離による減衰係数（pow(0, x)によるNaN発生を防止）
        float baseAtten = saturate(-distance / max(gPointLight.radius, 1e-4f) + 1.0f);
        float factor = (baseAtten > 0.0f) ? pow(baseAtten, max(gPointLight.decay, 0.01f)) : 0.0f;

        float pointNdotL = dot(normal, -pointLightDirection);
        float pointCos = saturate(pointNdotL * 0.5f + 0.5f);
        pointCos = pointCos * pointCos;

        float3 pointHalfVector = normalize(-pointLightDirection + toEye);
        float pointNDotH = dot(normal, pointHalfVector);
        float pointSpecularPow = 0.0f;
        if (pointNDotH > 0.0f)
        {
            pointSpecularPow = pow(pointNDotH, max(gMaterial.shininess, 1.0f));
        }

        float3 pointLightColor = gPointLight.color.rgb * gPointLight.intensity * factor;
        float3 diffusePointLight = gMaterial.color.rgb * textureColor.rgb * pointLightColor * pointCos;
        float3 specularPointLight = pointLightColor * pointSpecularPow * float3(1.0f, 1.0f, 1.0f);

       // --- 3. スポットライト (SpotLight) ---
        float3 toSurfaceFromSpot = input.worldPosition - gSpotLight.position;
        float spotDistance = length(toSurfaceFromSpot);
        float3 spotLightDirectionOnSurface = (spotDistance > 1e-5f) ? (toSurfaceFromSpot / spotDistance) : float3(0.0f, -1.0f, 0.0f);

        // 距離による減衰係数（PointLightと同様。pow(0, x)によるNaN発生を防止）
        float spotBaseAtten = saturate(-spotDistance / max(gSpotLight.distance, 1e-4f) + 1.0f);
        float attenuationFactor = (spotBaseAtten > 0.0f) ? pow(spotBaseAtten, max(gSpotLight.decay, 0.01f)) : 0.0f;

        // 角度によるフォールオフ（cosFalloffStart > cosAngle を前提に0除算を防止）
        float spotDirLen = length(gSpotLight.direction);
        float3 spotDir = (spotDirLen > 1e-5f) ? (gSpotLight.direction / spotDirLen) : float3(0.0f, -1.0f, 0.0f);
        float spotCosAngle = dot(spotLightDirectionOnSurface, spotDir);
        float spotFalloffDenom = max(gSpotLight.cosFalloffStart - gSpotLight.cosAngle, 1e-5f);
        float falloffFactor = saturate((spotCosAngle - gSpotLight.cosAngle) / spotFalloffDenom);

        // 拡散反射 (Half Lambert)
        float spotNdotL = dot(normal, -spotLightDirectionOnSurface);
        float spotCos = saturate(spotNdotL * 0.5f + 0.5f);
        spotCos = spotCos * spotCos;

        // 鏡面反射 (Blinn-Phong)
        float3 spotHalfVecRaw = -spotLightDirectionOnSurface + toEye;
        float3 spotHalfVector = (dot(spotHalfVecRaw, spotHalfVecRaw) > 1e-10f) ? normalize(spotHalfVecRaw) : normal;
        float spotNDotH = dot(normal, spotHalfVector);
        float spotSpecularPow = 0.0f;
        if (spotNDotH > 0.0f)
        {
            spotSpecularPow = pow(spotNDotH, max(gMaterial.shininess, 1.0f));
        }

        // 距離減衰とフォールオフを考慮したスポットライトの色
        float3 spotLightColor = gSpotLight.color.rgb * gSpotLight.intensity * attenuationFactor * falloffFactor;
        float3 diffuseSpotLight = gMaterial.color.rgb * textureColor.rgb * spotLightColor * spotCos;
        float3 specularSpotLight = spotLightColor * spotSpecularPow * float3(1.0f, 1.0f, 1.0f);

        // 平行光源・ポイントライト・スポットライトの拡散反射・鏡面反射をすべて合算
        output.color.rgb = diffuseDirectionalLight + specularDirectionalLight
                         + diffusePointLight + specularPointLight
                         + diffuseSpotLight + specularSpotLight;
        output.color.a = gMaterial.color.a * textureColor.a;
    }
    else // 0: Lighting なし
    {
        output.color = gMaterial.color * textureColor;
    }

    return output;
}