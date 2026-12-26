---
tags: [shader, hlsl, pixel, lighting]
file: Object3D.PS.hlsl
---

# Object3d_PS (ピクセルシェーダー)

← [[00_Index]] | include: [[Object3d.hlsli]] | 関連: [[LightManager]] [[RootSignatureとCBV対応表]]

## リソース
| 名前 | レジスタ | 内容 |
|---|---|---|
| `gMaterial` | b0 | `color` / `enableLighting` / `uvTransform` / `shininess` |
| `gDirectionalLight` | b1 | `color` / `direction` / `intensity` |
| `gCamera` | b2 | `worldPosition`（鏡面反射の視線ベクトル計算用） |
| `gPointLight` | b3 | `color` / `position` / `intensity` / `radius` / `decay` |
| `gSpotLight` | b4 | `color` / `position` / `intensity` / `direction` / `distance` / `decay` / `cosAngle` / `cosFalloffStart` |
| `gTexture` | t0 | `Texture2D<float4>` |
| `gSampler` | s0 | 静的サンプラー(Linear, Wrap) |

## 処理フロー
```mermaid
flowchart TD
  A["texcoord を (u,v,0,1) として<br/>uvTransform で変換"] --> B["テクスチャをSample"]
  B --> C{"tex.a <= 0.5 ?"}
  C -->|Yes| D["discard(2値抜き)"]
  C -->|No| E{"enableLighting"}
  E -->|"1 Lambert"| F["DirectionalLight 拡散反射(max(N·-L, 0))"]
  E -->|"2 HalfLambert"| G["DirectionalLight 拡散反射(Half Lambert²)"]
  E -->|"3 Phong"| P["DirectionalLight Half Lambert²<br/>+ reflect() 鏡面反射"]
  E -->|"4 Blinn-Phong"| BP["DirectionalLight + PointLight + SpotLight<br/>Half Lambert² + ハーフベクトル鏡面反射を合算"]
  E -->|"0 それ以外"| H["color = mat.color × tex"]
  F --> I["a = mat.a × tex.a"]
  G --> I
  P --> I
  BP --> I
  H --> J["return"]
  I --> J
```

## ライティング5種の比較
| 値 | 名前 | 対象ライト | 特徴 |
|---|---|---|---|
| 0 | なし | ― | テクスチャ×マテリアル色のみ |
| 1 | Lambert | DirectionalLight | `max(dot(N, -L), 0)`。影側は真っ黒 |
| 2 | Half Lambert | DirectionalLight | `pow(saturate(dot(N, -L) * 0.5 + 0.5), 2)`。影側も明るさが残る |
| 3 | Phong | DirectionalLight | Half Lambert 拡散反射 + `reflect` 鏡面反射 |
| 4 | Blinn-Phong | DirectionalLight + PointLight + SpotLight | Half Lambert 拡散反射 + ハーフベクトル鏡面反射。**`intensity > 0.0f` のライトを合算** |

`L` = ライトから表面へ向かう入射光方向（光が**進む向き**）なので `-L` と法線 `N` の内積を取る。

## スポットライト計算 (`enableLighting == 4`)
1. **有効判定**: `intensity > 0.0f` のライトのみ計算する。
2. **入射光ベクトル**: `toSurfaceFromSpot = input.worldPosition - gSpotLight.position` を正規化（ゼロベクトルガードあり）。
3. **距離減衰 (`attenuationFactor`)**: `PointLight` と同様に `saturate(-spotDistance / max(gSpotLight.distance, 1e-4f) + 1.0f)` を `max(gSpotLight.decay, 0.01f)` 乗（基底が `0` のとき `pow` を避けて NaN 防止）。
4. **角度フォールオフ (`falloffFactor`)**: 入射光と正規化済み `gSpotLight.direction` の内積 `spotCosAngle` を使い、`saturate((spotCosAngle - gSpotLight.cosAngle) / max(gSpotLight.cosFalloffStart - gSpotLight.cosAngle, 1e-5f))` を計算（0除算防止）。
5. **合成光色**: `gSpotLight.color.rgb * gSpotLight.intensity * attenuationFactor * falloffFactor`。これを用いて Half Lambert 拡散反射と Blinn-Phong 鏡面反射を計算し、`DirectionalLight`・`PointLight` の結果に加算する。
6. **単体確認のコツ**: `DirectionalLight` と `PointLight` の `intensity` を `0` にするとスポットライトのみを確認できる。

## UV変換
`uvTransform` は 4x4。`float4(uv, 0, 1)` に掛けて `.xy` を使う。C++ の `MakeUVTransformMatrix(scale, rotate, translate)` で作成（[[GameScene]] Update）。

> [!note] 気づき・安全対策
> - 法線・視線・光方向などの正規化前にゼロベクトルガード（`1e-10f`）を備えている。
> - `shininess` の `pow(0, x)` NaN 対策として `max(gMaterial.shininess, 1.0f)` と内積 `> 0.0f` 分岐を入れている。
> - 以前あった末尾のデッドコード `if (textureColor.a == 0.0f) discard;` は解消済み。
> - `discard` で2値抜きしているので、[[BlendManager]] のアルファブレンドが効くのは `tex.a > 0.5` かつ `material.a < 1` の場合が中心。
> → [[気づき・改善候補]]