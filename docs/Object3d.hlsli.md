---
tags: [shader, hlsl]
file: Object3D.hlsli
---

# Object3d.hlsli

← [[00_Index]] | 使用先: [[Object3d_VS]] / [[Object3d_PS]]

VS・PS共通のヘッダー。スキニング用セマンティクス・`worldPosition`・`Material::shininess` に対応している。

| 構造体 | 主なメンバー / セマンティクス | 役割 |
|---|---|---|
| `VertexShaderInput` | `POSITION0` / `TEXCOORD0` / `NORMAL0` / `boneIndices : INDEX0` / `boneWeights : WEIGHT0` | IA(頂点バッファ)→VS。C++の `VertexData` と対応 |
| `VertexShaderOutput` | `SV_POSITION` / `TEXCOORD0` / `NORMAL0` / `worldPosition : POSITION0` | VS→PS。`worldPosition` は点光源・スポットライト・鏡面反射計算で使用 |
| `Material` | `color` / `enableLighting` / `uvTransform` / `shininess` | PSの `b0`。C++ `Material` と同レイアウト |

> [!note]
> - C++側の `padding[3]` / `padding2[3]` はHLSLに書かれていなくても、cbufferの16byte境界ルールにより結果としてレイアウトが一致する。
> - `INDEX0` / `WEIGHT0` の厳密なHLSL型表記および `Material` の詳細定義は、`Object3D.hlsli` 再確認時に追記する。