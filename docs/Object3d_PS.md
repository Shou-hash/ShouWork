---
tags: [shader, hlsl, pixel, lighting]
file: Engine/shaders/Object3D.PS.hlsl
---

# Object3d_PS (ピクセルシェーダー)

← [[00_Index]] | include: [[Object3d.hlsli]] [[SceneEnvironment|Environment.hlsli]] | 関連: [[LightManager]] [[RootSignatureとCBV対応表]]

## リソース
| 名前 | レジスタ | 内容 |
|---|---|---|
| `gMaterial` | b0 | `color` / `enableLighting` / `waterTime` / `translucency` / `surfaceType` / `uvTransform` / `shininess` / `glow` / `flash` / `dissolve` |
| `gDirectionalLight` | b1 | `color` / `direction` / `intensity` |
| `gCamera` | b2 | `worldPosition`（鏡面反射の視線ベクトル計算用） |
| `gPointLight` | b3 | `color` / `position` / `intensity` / `radius` / `decay` |
| `gSpotLight` | b4 | `color` / `position` / `intensity` / `direction` / `distance` / `decay` / `cosAngle` / `cosFalloffStart` |
| `gTexture` | t0 | `Texture2D<float4>` |
| `gSampler` | s0 | 静的サンプラー(Linear, Wrap) |
| `gEnv` | b5 | 影・環境光・霧・波紋・葉を消す範囲（`EnvironmentData`） |
| `gShadowMap` / `gShadowSampler` | t1 / s1 | 影マップと比較サンプラー |

## 処理フロー
```mermaid
flowchart TD
  A["texcoord を (u,v,0,1) として<br/>uvTransform で変換"] --> B["テクスチャをSample"]
  B --> C{"tex.a <= 0.5 ?"}
  C -->|Yes| D["discard(2値抜き)"]
  C -->|No| C2{"葉で、視界を空ける範囲内？<br/>(ComputeLeafVisibility)"}
  C2 -->|"間引き対象"| D
  C2 -->|No| E{"enableLighting"}
  E -->|"1 Lambert"| F["DirectionalLight 拡散反射(max(N·-L, 0))"]
  E -->|"2 HalfLambert"| G["DirectionalLight 拡散反射(Half Lambert²)"]
  E -->|"3 Phong"| P["DirectionalLight Half Lambert²<br/>+ reflect() 鏡面反射"]
  E -->|"4 Blinn-Phong"| BP["DirectionalLight + PointLight + SpotLight<br/>Half Lambert² + ハーフベクトル鏡面反射を合算"]
  E -->|"5 Water"| WT["多層波の法線 + フレネル + 疑似環境反射<br/>+ 3光源の鏡面反射"]
  E -->|"0 それ以外"| H["color = mat.color × tex"]
  F --> I["a = mat.a × tex.a"]
  G --> I
  P --> I
  BP --> I
  WT --> WA["a = lerp(mat.a × tex.a × 0.85, 1, fresnel)"]
  WA --> J
  H --> J["return"]
  I --> J
```

## ライティング6種の比較
| 値 | 名前 | 対象ライト | 特徴 |
|---|---|---|---|
| 0 | なし | ― | テクスチャ×マテリアル色のみ |
| 1 | Lambert | DirectionalLight | `max(dot(N, -L), 0)`。影側は真っ黒 |
| 2 | Half Lambert | DirectionalLight | `pow(saturate(dot(N, -L) * 0.5 + 0.5), 2)`。影側も明るさが残る |
| 3 | Phong | DirectionalLight | Half Lambert 拡散反射 + `reflect` 鏡面反射 |
| 4 | Blinn-Phong | DirectionalLight + PointLight + SpotLight | Half Lambert 拡散反射 + ハーフベクトル鏡面反射。**`intensity > 0.0f` のライトを合算** |
| 5 | Water | DirectionalLight + PointLight + SpotLight | 水面専用。`waterTime` とワールド座標 XZ で波を動かす |

`L` = ライトから表面へ向かう入射光方向（光が**進む向き**）なので `-L` と法線 `N` の内積を取る。

## 環境が有効なとき (`gEnv.enabled > 0.5`)
[[GameScene]] では、モード 1〜4 の平行光源の計算を次の式に置き換える（点光源・スポットライトは従来どおり）。
1. **環境光**: 法線の上下で `ambientGround` と `ambientSky` を混ぜ、太陽側の霞の照り返しを足す
2. **太陽光**: `max(N·-L, 0)` と弱い鏡面反射に、ぼかした影（`SampleShadowSoft`）を掛ける
3. **葉の透過**: `translucency` に応じて、裏から当たる光を黄緑がかった色で足す

両面描画の裏側では `SV_IsFrontFace` で法線を反転する。無効なシーン（[[TitleScene]]）は従来の計算のまま。

## ボス戦の表現
| 項目 | 内容 |
|---|---|
| `surfaceType = 0`（地形・建物） | 砂漠の範囲では、上を向いた面に砂が積もる。水面は `ShadeSandSurface` で砂丘の波模様に、葉は枯れて消える |
| `surfaceType = 1`（キャラクター） | 砂に覆われない |
| `glow` | テクスチャの赤・橙の部分（目・縫い目）だけを光らせる（`GlowMask`） |
| `flash` / `dissolve` | 攻撃を受けた瞬間の白い光 / 縁を燃やしながら溶かす |
| 大きな波 | `ComputeLargeWaves` が衝撃波・渦・手足の周りの泡・突進の航跡を水面に加える |
| 命の波 | `LifeWaveLight` が Skill1 の光の帯・葉脈・花を加える。葉は元の色のまま明るくする |

砂漠の範囲や光の計算は `Environment.hlsli` にあり、値は [[SceneEnvironment]] が渡す。

## スポットライト計算 (`enableLighting == 4`)
1. **有効判定**: `intensity > 0.0f` のライトのみ計算する。
2. **入射光ベクトル**: `toSurfaceFromSpot = input.worldPosition - gSpotLight.position` を正規化（ゼロベクトルガードあり）。
3. **距離減衰 (`attenuationFactor`)**: `PointLight` と同様に `saturate(-spotDistance / max(gSpotLight.distance, 1e-4f) + 1.0f)` を `max(gSpotLight.decay, 0.01f)` 乗（基底が `0` のとき `pow` を避けて NaN 防止）。
4. **角度フォールオフ (`falloffFactor`)**: 入射光と正規化済み `gSpotLight.direction` の内積 `spotCosAngle` を使い、`saturate((spotCosAngle - gSpotLight.cosAngle) / max(gSpotLight.cosFalloffStart - gSpotLight.cosAngle, 1e-5f))` を計算（0除算防止）。
5. **合成光色**: `gSpotLight.color.rgb * gSpotLight.intensity * attenuationFactor * falloffFactor`。これを用いて Half Lambert 拡散反射と Blinn-Phong 鏡面反射を計算し、`DirectionalLight`・`PointLight` の結果に加算する。
6. **単体確認のコツ**: `DirectionalLight` と `PointLight` の `intensity` を `0` にするとスポットライトのみを確認できる。

## 水面計算 (`enableLighting == 5`)
[[PalaceStage]] が、マテリアル名に `Water` を含むメッシュへ設定する。
1. **波の法線**: `ValueNoise2DWithDeriv` を向き・速さの違う5層で重ねる。細かい波はカメラから遠いほど弱め、チラつきを抑える。
2. **フレネル**: `FresnelWater`（`F0 = 0.02`）。正面からは水の色、浅い角度では反射が強く見える。
3. **水の色**: `baseColor` を基に、波の山が逆光で透ける緑がかった散乱光を加える。
4. **環境反射**: `SampleCanalEnvironment`。キューブマップを使わず、空・水平線・岸の影の色を反射方向から近似する。
5. **鏡面反射**: 平行光源は2層（指数 `max(shininess × 0.35, 32)` と `max(shininess × 2.5, 420)`）。点光源・スポットライトは指数 `max(shininess, 128)`。
6. **環境が有効なとき**: 反射を `SampleBackdrop`（空と森）に替え、太陽の反射に影を掛ける。`ComputeRipples` が `gEnv.ripples` の輪を水面の傾きと明るさに加え、踏み込んだ直後は白く泡立たせる
7. **α**: `lerp(outAlpha × 0.85, 1.0, fresnel)`。

`WaterHash21` は整数で計算する。実数の `frac` を使っていた頃は、隣のマスと値がずれて水面に継ぎ目が出ていた。

## UV変換
`uvTransform` は 4x4。`float4(uv, 0, 1)` に掛けて `.xy` を使う。C++ の `MakeUVTransformMatrix(scale, rotate, translate)` で作成（`SceneModelUtils::UpdateModelUV` → [[SceneModelUtils]]）。

> [!note] 気づき・安全対策
> - 法線・視線・光方向などの正規化前にゼロベクトルガード（`1e-10f`）を備えている。
> - `shininess` の `pow(0, x)` NaN 対策として `max(gMaterial.shininess, 1.0f)` と内積 `> 0.0f` 分岐を入れている。
> - 以前あった末尾のデッドコード `if (textureColor.a == 0.0f) discard;` は解消済み。
> - `tex.a <= 0.5` の `discard` は全モード共通で、`alphaCutout = false` のメッシュや水面にも効く（不透明専用 PSO は未生成 → [[BlendManager]]）。
> - `discard` で2値抜きしているので、[[BlendManager]] のアルファブレンドが効くのは `tex.a > 0.5` かつ `material.a < 1` の場合が中心。
> → [[気づき・改善候補]]