#include "Object3d.hlsli"
#include "Environment.hlsli"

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
    // 整数で計算する。実数の frac だと隣のマスと値がずれ、模様に継ぎ目が出ることがある
    uint2 q = asuint(int2(p));
    uint h = q.x * 374761393u + q.y * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float) ((h ^ (h >> 16)) & 0xffffffu) / 16777216.0f;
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

// 足元から広がる波紋。xy: 水面の傾き, z: 波の高さ, w: 踏み込み直後の白い泡
float4 ComputeRipples(float2 worldXZ)
{
    static const float kLife = 3.2f;
    static const float kSpeed = 1.15f;
    float2 grad = float2(0.0f, 0.0f);
    float height = 0.0f;
    float foam = 0.0f;

    [loop]
    for (uint i = 0; i < kMaxRipples; ++i)
    {
        float4 ripple = gEnv.ripples[i];
        float age = ripple.z;
        if (age >= kLife)
        {
            continue;
        }
        float2 toPixel = worldXZ - ripple.xy;
        float dist = length(toPixel);
        float front = age * kSpeed;
        float width = 0.16f + age * 0.16f;
        float x = dist - front;
        if (abs(x) > width * 2.5f)
        {
            continue;
        }
        float2 dir = toPixel / max(dist, 1e-3f);

        // 波の先頭付近だけに山を作り、広がるほど弱める
        float wave = 6.2831853f / (0.20f + age * 0.07f);
        float envelope = exp(-(x * x) / (width * width));
        float fade = saturate(1.0f - age / kLife);
        float amp = ripple.w * 0.055f * fade * fade / (1.0f + front * 0.8f) * smoothstep(0.0f, 0.08f, dist);
        float phase = x * wave;
        height += amp * envelope * cos(phase);
        grad += dir * (amp * envelope * (-wave * sin(phase) - 2.0f * x / (width * width) * cos(phase)));
        foam += ripple.w * envelope * saturate(1.0f - age / 0.55f) * 0.5f;
    }
    return float4(grad, height, saturate(foam));
}

// 葉を残す割合 (0: 消す 〜 1: 残す)。掴まっている木の周りと、カメラからプレイヤーまでの視界を空ける
float ComputeLeafVisibility(float3 worldPos)
{
    float visibility = 1.0f;
    if (gEnv.leafClearRadius > 0.05f)
    {
        float edge = min(gEnv.leafClearRadius * 0.4f, 1.5f);
        visibility = saturate((distance(worldPos, gEnv.leafClearCenter) - gEnv.leafClearRadius) / edge + 1.0f);
    }
    if (gEnv.leafViewRadius > 0.05f)
    {
        float3 toTarget = gEnv.leafViewTarget - gEnv.cameraPosition;
        float viewLength = length(toTarget);
        float3 dir = toTarget / max(viewLength, 1e-3f);
        // プレイヤーの足元や背後の葉まで消えないよう、少し手前で終える
        float along = clamp(dot(worldPos - gEnv.cameraPosition, dir), 0.0f, max(viewLength - gEnv.leafViewRadius * 0.7f, 0.0f));
        float dist = distance(worldPos, gEnv.cameraPosition + dir * along);
        visibility = min(visibility, smoothstep(0.65f, 1.0f, dist / gEnv.leafViewRadius));
    }
    return visibility;
}

PixelShaderOutput main(VertexShaderOutput input, bool isFrontFace : SV_IsFrontFace)
{
    PixelShaderOutput output;

    float4 transformedUV = mul(float4(input.texcoord, 0.0f, 1.0f), gMaterial.uvTransform);
    float4 textureColor = gTexture.Sample(gSampler, transformedUV.xy);

    // 2値抜き (Binary Alpha) 処理: M_Foliage 等で使用
    if (textureColor.a <= 0.5f)
    {
        discard;
    }

    // 視界を塞ぐ葉は、点描のように間引いてなめらかに消す
    if (gMaterial.translucency > 0.0f && gEnv.enabled > 0.5f)
    {
        float threshold = frac(52.9829189f * frac(dot(input.position.xy, float2(0.06711056f, 0.00583715f))));
        clip(ComputeLeafVisibility(input.worldPosition) - threshold - 0.001f);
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
        if (gEnv.enabled > 0.5f)
        {
            // 環境光（空と地面の色）＋ 影付きの太陽光
            float3 n = isFrontFace ? normal : -normal;
            float shadow = SampleShadowSoft(input.worldPosition, n);
            float NdotL = dot(n, -lightDir);
            float3 ambient = lerp(gEnv.ambientGround, gEnv.ambientSky, n.y * 0.5f + 0.5f);
            // 太陽側の霞からの弱い照り返し
            ambient += gEnv.hazeColor * 0.25f * saturate(dot(n, normalize(float3(-lightDir.x, 0.15f, -lightDir.z))));

            // 葉を透ける光
            float through = gMaterial.translucency * saturate(-NdotL * 0.7f + 0.3f);
            float3 throughColor = baseColor * float3(1.15f, 1.25f, 0.55f);

            float3 hRaw = -lightDir + toEye;
            float hLenSq = dot(hRaw, hRaw);
            float NdotH = (hLenSq > 1e-10f) ? saturate(dot(n, hRaw * rsqrt(hLenSq))) : 0.0f;
            float specular = pow(NdotH, shininess) * 0.12f * saturate(NdotL * 4.0f);

            totalRgb += baseColor * ambient;
            totalRgb += gEnv.sunColor * shadow * (baseColor * saturate(NdotL) + throughColor * through + specular);
        }
        else if (gDirectionalLight.intensity > 0.0f)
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

        // 足元から広がる波紋を水面の傾きへ加える
        float4 ripples = float4(0.0f, 0.0f, 0.0f, 0.0f);
        float sunShadow = 1.0f;
        if (gEnv.enabled > 0.5f)
        {
            ripples = ComputeRipples(input.worldPosition.xz);
            waterNormal = normalize(waterNormal + float3(-ripples.x, 0.0f, -ripples.y));
            sunShadow = SampleShadowSoft(input.worldPosition, float3(0.0f, 1.0f, 0.0f));
        }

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
        float3 envReflection = (gEnv.enabled > 0.5f)
            ? SampleBackdrop(reflDir) * 0.75f
            : SampleCanalEnvironment(reflDir, lightDir, dirColor);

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
            totalRgb += dirColor * (broadSpec + sharpGlint) * (0.25f + fresnel * 0.9f) * sunShadow;
        }

        if (gEnv.enabled > 0.5f)
        {
            // 波紋の山は光を拾い、谷は沈む。踏み込んだ直後は白く泡立つ
            float3 crestLight = gEnv.ambientSky * 1.2f + gEnv.sunColor * (0.10f + 0.25f * sunShadow);
            float slope = dot(ripples.xy, normalize(toEye.xz + float2(1e-4f, 0.0f)));
            totalRgb += crestLight * (max(slope, 0.0f) * 0.55f + max(ripples.z, 0.0f) * 2.5f);
            totalRgb *= 1.0f - saturate(-slope * 0.45f);
            float bubbles = smoothstep(0.35f, 0.75f, EnvNoise(input.worldPosition.xz * 22.0f + t * 0.6f));
            totalRgb = lerp(totalRgb, crestLight * 1.3f, ripples.w * bubbles * 0.65f);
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