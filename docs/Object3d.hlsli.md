---
tags: [shader, hlsl]
file: Engine/shaders/Object3D.hlsli
---

# Object3d.hlsli

← [[00_Index]] | 使用先: [[Object3d_VS]] / [[Object3d_PS]]

VS・PS共通のヘッダー。スキニング用セマンティクス・`worldPosition`・`Material::waterTime` / `shininess` に対応している。

| 構造体 | 主なメンバー / セマンティクス | 役割 |
|---|---|---|
| `VertexShaderInput` | `POSITION0` / `TEXCOORD0` / `NORMAL0` / `int4 boneIndices : INDEX0` / `float4 boneWeights : WEIGHT0` | IA(頂点バッファ)→VS。C++の `VertexData` と対応 |
| `VertexShaderOutput` | `SV_POSITION` / `TEXCOORD0` / `NORMAL0` / `worldPosition : POSITION0` | VS→PS。`worldPosition` は点光源・スポットライト・鏡面反射計算で使用 |
| `Material` | `float4 color` / `uint enableLighting` / `float waterTime` / `float translucency` / `float padding` / `float4x4 uvTransform` / `float shininess` / `float3 padding2` | PSの `b0`。C++ `Material` と同レイアウト |

> [!note]
> - C++側の `padding` / `padding2[3]` はHLSL側にも同じ並びで書かれている（16byte境界を明示）。
> - `boneWeights` は植物モデルでは重みではなく「ピボット座標＋有効フラグ」として使い回す → [[Object3d_VS]]
> - 実ファイル名は `Object3D.hlsli` だが、VS / PS の `#include` は `"Object3d.hlsli"`。Windows では大文字小文字を区別しないため動作する。