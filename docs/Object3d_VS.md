---
tags: [shader, hlsl, vertex]
file: Engine/shaders/Object3D.VS.hlsl
---

# Object3d_VS (頂点シェーダー)

← [[00_Index]] | include: [[Object3d.hlsli]] | 関連: [[FoliageGrowController]] [[RootSignatureとCBV対応表]] [[カメラと座標変換]] [[SceneEnvironment]]

## 入出力

```mermaid
flowchart LR
  VB["頂点バッファ<br/>POSITION0 / TEXCOORD0 / NORMAL0 / INDEX0 / WEIGHT0"] --> VS["main()"]
  CB0["b0: TransformationMatrix<br/>WVP, World, WorldInverseTranspose"] --> VS
  CB1["b1: gSkinning<br/>(kMaxBones = 256 / useSkinning)"] --> VS
  VS --> OUT["SV_POSITION<br/>TEXCOORD0<br/>NORMAL0(ワールド空間)<br/>worldPosition(POSITION0)"]
```

## レジスタ
| レジスタ | 名前 | RootSignature | 内容 |
|---|---|---|---|
| `b0` | `gTransformationMatrix` | スロット `[2]` (VS可視) | `WVP` / `World` / `WorldInverseTranspose` |
| `b1` | `gSkinning` | スロット `[7]` (VS可視) | ボーン行列配列（`kMaxBones = 256`）・`useSkinning` |

## 処理
| 項目 | 内容 |
|---|---|
| `useSkinning == 0` | 頂点・法線をそのまま使う |
| `useSkinning == 1` | 通常スキニング。重みの合計で正規化し、最大4ボーンをブレンド（番号は 0〜255 にクランプ）。`skeletonSpaceInverseTransposeMatrix` も用いて法線を変換。重みの合計が 0 なら変形しない |
| `useSkinning == 2` かつ `boneWeights.w > 0.5` | 植生ウェーブ成長アニメーション（`localNormal = input.normal / s`）。下記 |
| `worldPosition` | ワールド座標として出力（PSの鏡面反射・点光源・スポットライトで使用） |
| 法線変換 | `WorldInverseTranspose` を使用し、非均一スケール時の法線歪みを防止。長さがほぼ 0 なら `(0, 1, 0)` |
| 行列規約 | `-Zpr`(row-major)コンパイル + `mul(ベクトル, 行列)` = **行ベクトル規約** |
| `SHADOW_PASS` 定義時 | `Shadow.VS.hlsl` から取り込まれ、`World × gEnv.lightViewProj` で光源から見た位置を出力する（変形の計算は共通） |

## `gSkinning` のレイアウト
```hlsl
struct SkinningBuffer { uint useSkinning; uint3 padding; WellForGPU bones[256]; };
struct WellForGPU     { float4x4 skeletonSpaceMatrix; float4x4 skeletonSpaceInverseTransposeMatrix; };
```

`useSkinning == 2` のときは、ボーンの代わりに成長パラメータを詰めて渡す（書き込みは [[FoliageGrowController]]）。

| 格納場所 | 意味 |
|---|---|
| `padding.x` / `padding.y` | `progress` / `waveSpread`（`asfloat` で取り出す） |
| `padding.z` | 役割 `role`（0 Trunk / 1 Bush / 2 LeafCore / 3 Canopy / 4 Hanging） |
| `bones[0].skeletonSpaceMatrix` の `[0][0]` `[1][1]` `[2][2]` | `waveOrigin` の x / y / z |
| `bones[0].skeletonSpaceMatrix` の `[3][3]` | `invMaxDist` |
| 頂点の `boneWeights.xyz` / `.w` | 塊のピボット / 有効フラグ |

## 植物の成長計算 (`useSkinning == 2`)
1. `waveFactor = saturate(length(pivot.xz - waveOrigin.xz) * invMaxDist)`（起点から遠いほど遅れて生える）
2. `start = min(start + waveFactor * waveSpread, 0.90)`、`span = max(min(span, 1 - start), 0.05)`
3. `localT = saturate((progress - start) / span)`。`0.001` 以下ならピボット1点へ潰し、面積 0 にして描かない
4. 役割ごとの倍率 `s`（下限 `0.001`）でピボットを中心に拡大する

| role | start / span | X・Z | Y |
|---|---|---|---|
| 0 Trunk | 0.00 / 0.45 | EaseOutCubic | EaseOutBack |
| 1 Bush | 0.14 / 0.42 | EaseOutBack | EaseOutBack |
| 2 LeafCore | 0.28 / 0.40 | EaseOutBack | EaseOutBack |
| 3 Canopy | 0.36 / 0.38 | EaseOutBack | EaseOutCubic |
| 4 Hanging | 0.48 / 0.32 | EaseOutCubic（`localT × 1.4`） | EaseOutCubic |

> [!warning] 同じ数値が C++ にもある
> `start` / `span` とイージング式は `FoliageGrowController.cpp` の CPU 方式にも書かれている。調整するときは両方を直す。