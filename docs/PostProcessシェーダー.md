---
tags: [shader, hlsl, postprocess, bloom]
file: Engine/shaders/Fullscreen.VS.hlsl / Engine/shaders/BloomExtract.PS.hlsl / Engine/shaders/GaussianBlur.PS.hlsl / Engine/shaders/PostProcess.PS.hlsl
---

# PostProcessシェーダー

← [[00_Index]] | 関連: [[PostProcessManager]] [[RootSignatureとCBV対応表]] [[描画フロー]]

[[PostProcessManager]] の 4 パス構成（Bloom 抽出 → H-Blur → V-Blur → 最終合成）で使用するシェーダー群。すべて `vs_6_0` / `ps_6_0` でコンパイルされ、独自 RootSignature（`b0` / `t0` / `t1` / 静的サンプラー `s0` Linear・Clamp）で動作する。

## シェーダー一覧
| ファイル | プロファイル | 出力 RTV フォーマット | 役割 |
|---|---|---|---|
| `Engine/Shaders/Fullscreen.VS.hlsl` | `vs_6_0` | ― | 頂点バッファレス（`DrawInstanced(3, 1, 0, 0)`）で全画面三角形を生成 |
| `Engine/Shaders/BloomExtract.PS.hlsl` | `ps_6_0` | `R16G16B16A16_FLOAT` | ソフトニー付き高輝度抽出 |
| `Engine/Shaders/GaussianBlur.PS.hlsl` | `ps_6_0` | `R16G16B16A16_FLOAT` | 9 タップ分離ガウスブラー（中心1＋左右4組。水平・垂直パスで共用、`b0` は `BlurParams`） |
| `Engine/Shaders/PostProcess.PS.hlsl` | `ps_6_0` | `R8G8B8A8_UNORM` | 色収差・放射状ブラー・Bloom 合成・ACES トーンマッピング・カラーグレーディング・ビネット・ガンマ補正 |

## `Fullscreen.VS.hlsl`
`SV_VertexID` だけで画面全体を覆う三角形を作る。
- `uv = ((id << 1) & 2, id & 2)`
- `position = (uv.x * 2 - 1, 1 - uv.y * 2, 0, 1)`

## `BloomExtract.PS.hlsl`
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

## `GaussianBlur.PS.hlsl`
- 1歩の幅: `texelSize * direction * spread`（`direction` で水平・垂直を切り替える）
- 重み: 中心 `0.2270270`、外側へ `0.1945946` / `0.1216216` / `0.0540540` / `0.0162160`（左右対称）

## `PostProcess.PS.hlsl` の処理順
`enablePostProcess == 0` なら Scene をサンプルした色をそのまま返す。
1. 放射状ブラー（中心へ向かう8サンプル）または色収差（中心からの方向へ R / B をずらす）
2. Bloom 加算
3. 露出 → ACES トーンマッピング（係数 `2.51 / 0.03 / 2.43 / 0.59 / 0.14`）
4. 明るさ → コントラスト（`0.5` 基準）→ 彩度（輝度係数 `0.2126 / 0.7152 / 0.0722`）
5. グレースケール → セピア
6. ビネット: `1 - pow(saturate(dist * 0.75), max(power, 0.1)) * intensity`
7. ガンマ: `gamma` が 1 と異なるときだけ `pow(color, 1 / max(gamma, 0.05))`

α は Scene の元サンプルの値を返す。

> [!note]
> 出力先は `UNORM`（非 SRGB）で、シェーダー内でも SRGB 変換は行わない。`gamma = 1` ならトーンマッピング後の値がそのまま表示される。