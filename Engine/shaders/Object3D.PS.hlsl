#include "Object3d.hlsli"

ConstantBuffer<Material> gMaterial : register(b0);

struct DirectionalLight
{
    float4 color;
    float3 direction;
    float intensity;
};
ConstantBuffer<DirectionalLight> gDirectionalLight : register(b1);

struct Camera
{
    float3 worldPosition;
};
ConstantBuffer<Camera> gCamera : register(b2);

struct PointLight
{
    float4 color;
    float3 position;
    float intensity;
    float radius;
    float decay;
};
ConstantBuffer<PointLight> gPointLight : register(b3);

struct SpotLight
{
    float4 color;
    float3 position;
    float intensity;
    float3 direction;
    float distance;
    float decay;
    float cosAngle;
    float cosFalloffStart;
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

    float4 transformedUV = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);

    // 2値抜き (Binary Alpha) 処理: M_Foliage 等で使用
    if (textureColor.a <= 0.5f)
    {
        discard;
    }

    if (gMaterial.enableLighting == 0)
    {
        output.color = gMaterial.color * textureColor;
        return output;
    }

    float nLenSq = dot(input.normal, input.normal);
    float3 normal = (nLenSq > 1e-10f) ? (input.normal * rsqrt(nLenSq)) : float3(0.0f, 1.0f, 0.0f);

    float lLenSq = dot(gDirectionalLight.direction, gDirectionalLight.direction);
    float3 lightDir = (lLenSq > 1e-10f) ? (gDirectionalLight.direction * rsqrt(lLenSq)) : float3(0.0f, -1.0f, 0.0f);

    float3 baseColor = gMaterial.color.rgb * textureColor.rgb;
    float outAlpha = gMaterial.color.a * textureColor.a;

    if (gMaterial.enableLighting == 1) // Lambert
    {
        float lambert = max(dot(normal, -lightDir), 0.0f);
        output.color.rgb = baseColor * gDirectionalLight.color.rgb * (lambert * gDirectionalLight.intensity);
        output.color.a = outAlpha;
    }
    else if (gMaterial.enableLighting == 2) // Half Lambert
    {
        float halfLambert = saturate(dot(normal, -lightDir) * 0.5f + 0.5f);
        halfLambert *= halfLambert;
        output.color.rgb = baseColor * gDirectionalLight.color.rgb * (halfLambert * gDirectionalLight.intensity);
        output.color.a = outAlpha;
    }
    else if (gMaterial.enableLighting == 3) // Phong
    {
        float cosVal = saturate(dot(normal, -lightDir) * 0.5f + 0.5f);
        cosVal *= cosVal;

        float3 eyeVec = gCamera.worldPosition - input.worldPosition;
        float eyeLenSq = dot(eyeVec, eyeVec);
        float3 toEye = (eyeLenSq > 1e-10f) ? (eyeVec * rsqrt(eyeLenSq)) : float3(0.0f, 0.0f, -1.0f);
        float3 reflectLight = reflect(lightDir, normal);
        float RdotE = dot(reflectLight, toEye);
        float specularPow = (RdotE > 0.0f) ? pow(RdotE, max(gMaterial.shininess, 1.0f)) : 0.0f;

        float3 dirColor = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
        output.color.rgb = baseColor * dirColor * cosVal + dirColor * specularPow;
        output.color.a = outAlpha;
    }
    else if (gMaterial.enableLighting == 4) // Blinn-Phong (intensity > 0 のライトのみ計算)
    {
        float3 totalRgb = float3(0.0f, 0.0f, 0.0f);

        float3 eyeVec = gCamera.worldPosition - input.worldPosition;
        float eyeLenSq = dot(eyeVec, eyeVec);
        float3 toEye = (eyeLenSq > 1e-10f) ? (eyeVec * rsqrt(eyeLenSq)) : float3(0.0f, 0.0f, -1.0f);
        float shininess = max(gMaterial.shininess, 1.0f);

        // 1. DirectionalLight
        if (gDirectionalLight.intensity > 0.0f)
        {
            float cosVal = saturate(dot(normal, -lightDir) * 0.5f + 0.5f);
            cosVal *= cosVal;

            float3 hRaw = -lightDir + toEye;
            float hLenSq = dot(hRaw, hRaw);
            float3 halfVector = (hLenSq > 1e-10f) ? (hRaw * rsqrt(hLenSq)) : normal;
            float NDotH = dot(normal, halfVector);
            float specularPow = (NDotH > 0.0f) ? pow(NDotH, shininess) : 0.0f;

            float3 dirColor = gDirectionalLight.color.rgb * gDirectionalLight.intensity;
            totalRgb += baseColor * dirColor * cosVal + dirColor * specularPow;
        }

        // 2. PointLight
        if (gPointLight.intensity > 0.0f)
        {
            float3 toPointLight = gPointLight.position - input.worldPosition;
            float distance = length(toPointLight);
            float baseAtten = saturate(-distance / max(gPointLight.radius, 1e-4f) + 1.0f);
            if (baseAtten > 0.0f)
            {
                float3 pointLightDirection = (distance > 1e-5f) ? (-toPointLight / distance) : float3(0.0f, -1.0f, 0.0f);
                float factor = pow(baseAtten, max(gPointLight.decay, 0.01f));

                float pointCos = saturate(dot(normal, -pointLightDirection) * 0.5f + 0.5f);
                pointCos *= pointCos;

                float3 hRaw = -pointLightDirection + toEye;
                float hLenSq = dot(hRaw, hRaw);
                float3 pointHalfVector = (hLenSq > 1e-10f) ? (hRaw * rsqrt(hLenSq)) : normal;
                float pointNDotH = dot(normal, pointHalfVector);
                float pointSpecularPow = (pointNDotH > 0.0f) ? pow(pointNDotH, shininess) : 0.0f;

                float3 pointLightColor = gPointLight.color.rgb * (gPointLight.intensity * factor);
                totalRgb += baseColor * pointLightColor * pointCos + pointLightColor * pointSpecularPow;
            }
        }

        // 3. SpotLight
        if (gSpotLight.intensity > 0.0f)
        {
            float3 toSurfaceFromSpot = input.worldPosition - gSpotLight.position;
            float spotDistance = length(toSurfaceFromSpot);
            float spotBaseAtten = saturate(-spotDistance / max(gSpotLight.distance, 1e-4f) + 1.0f);
            if (spotBaseAtten > 0.0f)
            {
                float3 spotLightDirOnSurface = (spotDistance > 1e-5f) ? (toSurfaceFromSpot / spotDistance) : float3(0.0f, -1.0f, 0.0f);
                float spotDirLenSq = dot(gSpotLight.direction, gSpotLight.direction);
                float3 spotDir = (spotDirLenSq > 1e-10f) ? (gSpotLight.direction * rsqrt(spotDirLenSq)) : float3(0.0f, -1.0f, 0.0f);
                float spotCosAngle = dot(spotLightDirOnSurface, spotDir);
                float spotFalloffDenom = max(gSpotLight.cosFalloffStart - gSpotLight.cosAngle, 1e-5f);
                float falloffFactor = saturate((spotCosAngle - gSpotLight.cosAngle) / spotFalloffDenom);

                if (falloffFactor > 0.0f)
                {
                    float attenuationFactor = pow(spotBaseAtten, max(gSpotLight.decay, 0.01f));
                    float spotCos = saturate(dot(normal, -spotLightDirOnSurface) * 0.5f + 0.5f);
                    spotCos *= spotCos;

                    float3 hRaw = -spotLightDirOnSurface + toEye;
                    float hLenSq = dot(hRaw, hRaw);
                    float3 spotHalfVector = (hLenSq > 1e-10f) ? (hRaw * rsqrt(hLenSq)) : normal;
                    float spotNDotH = dot(normal, spotHalfVector);
                    float spotSpecularPow = (spotNDotH > 0.0f) ? pow(spotNDotH, shininess) : 0.0f;

                    float3 spotLightColor = gSpotLight.color.rgb * (gSpotLight.intensity * attenuationFactor * falloffFactor);
                    totalRgb += baseColor * spotLightColor * spotCos + spotLightColor * spotSpecularPow;
                }
            }
        }

        output.color.rgb = totalRgb;
        output.color.a = outAlpha;
    }
    else
    {
        output.color = gMaterial.color * textureColor;
    }

    return output;
}