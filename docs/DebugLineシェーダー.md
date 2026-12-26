---
tags: [shader, hlsl, debug]
file: Engine/Shaders/DebugLine.VS.hlsl / Engine/Shaders/DebugLine.PS.hlsl
---

# DebugLineシェーダー

← [[00_Index]] | 関連: [[DebugDraw]] [[RootSignatureとCBV対応表]]

[[DebugDraw]] の一括デバッグライン描画（独自ルートシグネチャ・`LINELIST`）で使用する頂点・ピクセルシェーダー。

## レジスタ・入出力
| ファイル | プロファイル | レジスタ / 構造体 | 処理 |
|---|---|---|---|
| `DebugLine.VS.hlsl` | `vs_6_0` | `cbuffer DebugViewProjection : register(b0) { row_major float4x4 gViewProjection; };` | `mul(float4(input.position, 1.0f), gViewProjection)` でクリップ空間へ変換し、`color` をそのまま出力 |
| `DebugLine.PS.hlsl` | `ps_6_0` | `PSInput { float4 position : SV_POSITION; float4 color : COLOR; }` | `input.color` をそのまま `SV_TARGET` へ返す |

## `DebugLine.VS.hlsl` の入出力構造体
| 構造体 | メンバー | 対応する InputLayout (`DebugDraw.cpp`) |
|---|---|---|
| `VSInput` | `float3 position : POSITION;` / `float4 color : COLOR;` | `R32G32B32_FLOAT` / `R32G32B32A32_FLOAT` |
| `VSOutput` | `float4 position : SV_POSITION;` / `float4 color : COLOR;` | PS の `PSInput` へ渡す |

`DebugViewProjection` の行列は `row_major` 指定で、C++ 側の `Multiply(viewMatrix, projectionMatrix)` と行ベクトル規約（`mul(vec, mat)`）で一致する。