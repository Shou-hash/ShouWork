---
tags: [shader, hlsl, postprocess, bloom]
file: Engine/Shaders/Fullscreen.VS.hlsl / BloomExtract.PS.hlsl / GaussianBlur.PS.hlsl / PostProcess.PS.hlsl
---

# PostProcessシェーダー

← [[00_Index]] | 関連: [[PostProcessManager]] [[RootSignatureとCBV対応表]] [[描画フロー]]

[[PostProcessManager]] の 4 パス構成（Bloom 抽出 → H-Blur → V-Blur → 最終合成）で使用するシェーダー群。すべて `vs_6_0` / `ps_6_0` でコンパイルされ、独自 RootSignature（`b0` / `t0` / `t1` / 静的サンプラー `s0` Linear・Clamp）で動作する。

## シェーダー一覧
| ファイル | プロファイル | 出力 RTV フォーマット | 役割 |
|---|---|---|---|
| `Engine/Shaders/Fullscreen.VS.hlsl` | `vs_6_0` | ― | 頂点バッファレス（`DrawInstanced(3, 1, 0, 0)`）で全画面三角形を生成 |
| `Engine/Shaders/BloomExtract.PS.hlsl` | `ps_6_0` | `R16G16B16A16_FLOAT` | ソフトニー付き高輝度抽出 |
| `Engine/Shaders/GaussianBlur.PS.hlsl` | `ps_6_0` | `R16G16B16A16_FLOAT` | 5 タップ分離ガウスブラー（水平・垂直パスで共用、`b0` は `BlurParams`） |
| `Engine/Shaders/PostProcess.PS.hlsl` | `ps_6_0` | `R8G8B8A8_UNORM` | 色収差・放射状ブラー・Bloom 合成・ACES トーンマッピング・カラーグレーディング・ビネット・ガンマ補正 |

## `BloomExtract.PS.hlsl`（コード確認済み）
- **入力**: `VSOutput { float4 position : SV_POSITION; float2 texcoord : TEXCOORD0; }`
- **リソース**:
  - `ConstantBuffer<PostProcessParams> gParams : register(b0);`（C++ `PostProcessParams` と同一の 20 フィールド・80B）
  - `Texture2D<float4> gSceneTex : register(t0);`
  - `SamplerState gSampler : register(s0);`
- **抽出アルゴリズム**:
  1. `color = gSceneTex.Sample(gSampler, input.texcoord).rgb`
  2. 輝度 `brightness = max(color.r, max(color.g, color.b))`（RGB 最大値）
  3. ソフトニー計算:
     - `knee = gParams.bloomThreshold * gParams.bloomSoftKnee + 1e-5f`
     - `soft = clamp(brightness - gParams.bloomThreshold + knee, 0.0f, 2.0f * knee)`
     - `soft = (soft * soft) / (4.0f * knee + 1e-5f)`
  4. 寄与率 `contribution = max(soft, brightness - gParams.bloomThreshold) / max(brightness, 1e-5f)`
  5. `float4(color * max(contribution, 0.0f), 1.0f)` を `SV_TARGET0` へ出力

> [!note]
> - 以前アップロードされた `BloomExtract.PS_2.hlsl` は `BloomExtract.PS.hlsl` と同一内容。
> - `Fullscreen.VS.hlsl` / `GaussianBlur.PS.hlsl` / `PostProcess.PS.hlsl` の HLSL 本文は現在コンテキスト外のため、定数・重み・数式などの詳細を追記したい場合は該当 3 ファイルを再添付すること。