---
tags: [shader, hlsl, vertex]
file: Object3D.VS.hlsl
---

# Object3d_VS (頂点シェーダー)

← [[00_Index]] | include: [[Object3d.hlsli]] | 関連: [[RootSignatureとCBV対応表]] [[カメラと座標変換]]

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
| `useSkinning == 1` | 通常スキニング。`skeletonSpaceInverseTransposeMatrix` も用いて法線を変換 |
| `useSkinning == 2` | 植生ウェーブ成長アニメーション（`localNormal = input.normal / s`） |
| `worldPosition` | ワールド座標として出力（PSの鏡面反射・点光源・スポットライトで使用） |
| 法線変換 | `WorldInverseTranspose` を使用し、非均一スケール時の法線歪みを防止 |
| 行列規約 | `-Zpr`(row-major)コンパイル + `mul(ベクトル, 行列)` = **行ベクトル規約** |

> [!note]
> `gSkinning` の詳細構造体レイアウト・`useSkinning == 0` 時の分岐式・`useSkinning == 2` の計算式は、`Object3D.VS.hlsl` 再確認時に追記する。