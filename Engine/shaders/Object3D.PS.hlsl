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

// =====================================================================
// 写実的水面用ヘルパー関数（解析的微分ノイズ・多層波・環境反射）
// =====================================================================

float WaterHash21(float2 p)
{
    p = frac(p * float2(123.34f, 456.21f));
    p += dot(p, p + 45.32f);
    return frac(p.x * p.y);
}

// x: ノイズ値 [0,1], yz: (d/dx, d/dz) の解析的勾配
float3 ValueNoise2DWithDeriv(float2 p)
{
    float2 i = floor(p);
    float2 f = frac(p);

    float2 u = f * f * f * (f * (f * 6.0f - 15.0f) + 10.0f);
    float2 du = 30.0f * f * f * (f * (f - 2.0f) + 1.0f);

    float a = WaterHash21(i + float2(0.0f, 0.0f));
    float b = WaterHash21(i + float2(1.0f, 0.0f));
    float c = WaterHash21(i + float2(0.0f, 1.0f));
    float d = WaterHash21(i + float2(1.0f, 1.0f));

    float k0 = a;
    float k1 = b - a;
    float k2 = c - a;
    float k3 = a - b - c + d;

    float val = k0 + k1 * u.x + k2 * u.y + k3 * u.x * u.y;
    float2 grad = du * float2(k1 + k3 * u.y, k2 + k3 * u.x);
    return float3(val, grad.x, grad.y);
}

// 1オクターブ分の回転波（勾配も正確にワールドXZ座標へ戻す）
void AddWaveOctave(
    float2 worldXZ,
    float t,
    float freq,
    float amp,
    float cosA,
    float sinA,
    float2 drift,
    inout float heightSum,
    inout float2 gradSum)
{
    float2 rotP = float2(cosA * worldXZ.x - sinA * worldXZ.y, sinA * worldXZ.x + cosA * worldXZ.y);
    float3 n = ValueNoise2DWithDeriv(rotP * freq + drift * t);
    heightSum += (n.x - 0.5f) * amp;

    float2 g = n.yz * (freq * amp);
    gradSum += float2(cosA * g.x + sinA * g.y, -sinA * g.x + cosA * g.y);
}

// 多層FBMによる自然な水面法線と波高（遠距離のチラつき減衰付き）
float3 ComputeRealisticWaterNormal(float3 baseNormal, float2 worldXZ, float t, float camDist, out float waveHeight)
{
    // 遠距離では細かい波の強度を抑えてリアルに見せる
    float detailFade = 1.0f / (1.0f + camDist * 0.025f);
    float microFade = 1.0f / (1.0f + camDist * 0.08f);

    float h = 0.0f;
    float2 grad = float2(0.0f, 0.0f);

    // 1. 大きくて緩やかな運河のうねり
    AddWaveOctave(worldXZ, t, 0.28f, 0.34f, 0.96f, 0.28f, float2(0.18f, 0.07f), h, grad);
    // 2. 交差する中規模の波
    AddWaveOctave(worldXZ, t, 0.62f, 0.20f, 0.42f, -0.91f, float2(-0.24f, 0.19f), h, grad);
    // 3. 風によるさざ波（中）
    AddWaveOctave(worldXZ, t, 1.35f, 0.10f * detailFade, -0.78f, 0.62f, float2(0.42f, -0.31f), h, grad);
    // 4. 風によるさざ波（細）
    AddWaveOctave(worldXZ, t, 2.80f, 0.048f * detailFade, 0.24f, 0.97f, float2(-0.65f, -0.48f), h, grad);
    // 5. 表面の微細な揺らぎ（近距離のキラメキ用）
    AddWaveOctave(worldXZ, t, 5.80f, 0.020f * microFade, -0.92f, -0.39f, float2(0.95f, 0.72f), h, grad);

    waveHeight = h;

    // 勾配の強さを調整して水面法線を構築
    float normalStrength = 0.72f;
    float3 perturbed = baseNormal + float3(-grad.x * normalStrength, 0.0f, -grad.y * normalStrength);
    return normalize(perturbed);
}

// 水の物理フレネル（屈折率 1.333 -> F0 = 0.02）
float FresnelWater(float cosTheta)
{
    const float f0 = 0.02f;
    return f0 + (1.0f - f0) * pow(saturate(1.0f - cosTheta), 5.0f);
}

// キューブマップ無しで周囲の森・建物・空の映り込みを近似する環境反射
float3 SampleCanalEnvironment(float3 reflDir, float3 lightDir, float3 lightColor)
{
    float up = saturate(reflDir.y);

    // 天頂の空・水平線の明るい霞み・周囲の森/石造宮殿の暗い映り込み
    float3 horizonColor = float3(0.68f, 0.77f, 0.82f);
    float3 zenithColor = float3(0.24f, 0.45f, 0.68f);
    float3 canopyShadowColor = float3(0.06f, 0.11f, 0.09f);

    // 水平線付近は明るく、上空に向かって青く
    float3 skyGrad = lerp(horizonColor, zenithColor, pow(up, 0.55f));

    // 低仰角（運河の両岸の壁・森のシルエット）を柔らかく混ぜる
    float shorelineMask = smoothstep(0.02f, 0.26f, up);
    float3 envColor = lerp(canopyShadowColor, skyGrad, shorelineMask);

    // 反射方向にある太陽周辺の柔らかい大気散乱（グロー）
    float sunAlign = saturate(dot(reflDir, -lightDir));
    envColor += lightColor * pow(sunAlign, 12.0f) * 0.25f;

    return envColor;
}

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
    else if (gMaterial.enableLighting == 5) // Realistic Water Mode
    {
        float3 eyeVec = gCamera.worldPosition - input.worldPosition;
        float camDist = length(eyeVec);
        float3 toEye = (camDist > 1e-5f) ? (eyeVec / camDist) : float3(0.0f, 1.0f, 0.0f);

        float t = gMaterial.waterTime;
        float waveHeight = 0.0f;
        float3 waterNormal = ComputeRealisticWaterNormal(normal, input.worldPosition.xz, t, camDist, waveHeight);

        // 物理フレネル（正面は透過・深みが見え、浅い角度ほど鏡面反射になる）
        float ndotv = saturate(dot(waterNormal, toEye));
        float fresnel = FresnelWater(ndotv);

        // 水そのものの色（深い青緑〜わずかな水面下の散乱）
        float3 dirColor = gDirectionalLight.color.rgb * max(gDirectionalLight.intensity, 0.0f);
        float sunHeight = saturate(-lightDir.y);

        float3 deepWater = baseColor * 0.28f;
        float3 bodyWater = baseColor * (0.45f + 0.35f * sunHeight);
        float3 waterAbsorption = lerp(deepWater, bodyWater, pow(ndotv, 0.8f));

        // 逆光時の水中散乱（波の山がわずかにエメラルド色に透ける）
        float backLight = pow(saturate(dot(toEye, lightDir + waterNormal * 0.35f)), 4.0f);
        float crestFactor = saturate(waveHeight * 2.2f + 0.4f);
        float3 sssColor = float3(0.04f, 0.26f, 0.24f) * (backLight * crestFactor * 0.55f) * dirColor;

        // 反射ベクトルによる環境反射（空・水平線・森のシルエット）
        float3 reflDir = reflect(-toEye, waterNormal);
        reflDir.y = abs(reflDir.y); // 下向き反射の破綻を防止
        float3 envReflection = SampleCanalEnvironment(reflDir, lightDir, dirColor);

        // 屈折（水の色＋散乱）と環境反射をフレネルで合成
        float3 totalRgb = lerp(waterAbsorption + sssColor, envReflection, saturate(fresnel * 1.15f));

        // 1. DirectionalLight の2層鏡面反射（柔らかい光の帯＋鋭い太陽グリント）
        if (gDirectionalLight.intensity > 0.0f)
        {
            float3 hRaw = -lightDir + toEye;
            float hLenSq = dot(hRaw, hRaw);
            float3 halfVector = (hLenSq > 1e-10f) ? (hRaw * rsqrt(hLenSq)) : waterNormal;
            float ndoth = saturate(dot(waterNormal, halfVector));

            float broadSpec = pow(ndoth, max(gMaterial.shininess * 0.35f, 32.0f)) * 0.28f;
            float sharpGlint = pow(ndoth, max(gMaterial.shininess * 2.5f, 420.0f)) * 2.2f;
            totalRgb += dirColor * (broadSpec + sharpGlint) * (0.25f + fresnel * 0.9f);
        }

        // 2. PointLight の水面反射
        if (gPointLight.intensity > 0.0f)
        {
            float3 toPointLight = gPointLight.position - input.worldPosition;
            float distance = length(toPointLight);
            float baseAtten = saturate(-distance / max(gPointLight.radius, 1e-4f) + 1.0f);
            if (baseAtten > 0.0f)
            {
                float3 pointLightDirection = (distance > 1e-5f) ? (-toPointLight / distance) : float3(0.0f, -1.0f, 0.0f);
                float factor = pow(baseAtten, max(gPointLight.decay, 0.01f));
                float3 hRaw = -pointLightDirection + toEye;
                float hLenSq = dot(hRaw, hRaw);
                float3 halfVector = (hLenSq > 1e-10f) ? (hRaw * rsqrt(hLenSq)) : waterNormal;
                float specularPow = pow(saturate(dot(waterNormal, halfVector)), max(gMaterial.shininess, 128.0f));
                totalRgb += gPointLight.color.rgb * (gPointLight.intensity * factor * specularPow * 1.4f);
            }
        }

        // 3. SpotLight の水面反射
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
                    float3 hRaw = -spotLightDirOnSurface + toEye;
                    float hLenSq = dot(hRaw, hRaw);
                    float3 halfVector = (hLenSq > 1e-10f) ? (hRaw * rsqrt(hLenSq)) : waterNormal;
                    float specularPow = pow(saturate(dot(waterNormal, halfVector)), max(gMaterial.shininess, 128.0f));
                    totalRgb += gSpotLight.color.rgb * (gSpotLight.intensity * attenuationFactor * falloffFactor * specularPow * 1.4f);
                }
            }
        }

        output.color.rgb = totalRgb;
        // 正面はわずかに透過し、斜めからの反射時はしっかり不透明になる
        output.color.a = saturate(lerp(outAlpha * 0.85f, 1.0f, fresnel));
    }
    else
    {
        output.color = gMaterial.color * textureColor;
    }

    return output;
}