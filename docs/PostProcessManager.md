---
tags: [class, engine, postprocess, bloom]
file: Engine/PostProcess/PostProcessManager.h / Engine/PostProcess/PostProcessManager.cpp
---

# PostProcessManager

← [[00_Index]] | 関連: [[PostProcessシェーダー]] [[SrvManager]] [[DirectXCommon関数群]] [[Framework]] [[RootSignatureとCBV対応表]] [[描画フロー]]

シーンのオフスクリーン RT に対して **4 パス構成**のポストプロセス（Bloom 抽出 → 水平ブラー → 垂直ブラー → 最終合成）を適用するシングルトンクラス。

```mermaid
classDiagram
  class PostProcessManager {
    <<singleton>>
    +GetInstance()$ PostProcessManager*
    +Initialize(dxCommon, srvManager, dxcUtils, dxcCompiler, dxcIncludeHandler)
    +Finalize()
    +PrepareBloom(cmdList, sceneSrvHandle)
    +ExecuteToOffscreen(cmdList, sceneSrvHandle)
    +ExecuteToCurrentRenderTarget(cmdList, sceneSrvHandle, targetWidth, targetHeight)
    +DrawImGui()
    +ApplyPresetDefault()
    +ApplyPresetCyberpunk()
    +ApplyPresetCinematic()
    +ApplyPresetRetro()
    +GetParams() PostProcessParams&
    +GetBloomSpread() float&
    +GetOutputSrvHandle() D3D12_GPU_DESCRIPTOR_HANDLE
    -bloomSpread_ : float = 1.5f
    -initialized_ : bool = false
  }
  class PostProcessParams {
    uint32_t enablePostProcess / enableBloom / enableToneMapping / enableVignette
    float bloomThreshold / bloomSoftKnee / bloomIntensity / exposure
    float vignetteIntensity / vignettePower / chromaticAberration / radialBlurStrength
    float radialBlurCenterX / radialBlurCenterY / grayscale / sepia
    float contrast / saturation / brightness / gamma
  }
  class BlurParams {
    float texelSizeX / texelSizeY
    float directionX / directionY
    float spread
    float padding[3]
  }
  PostProcessManager *-- PostProcessParams
  PostProcessManager ..> BlurParams
```

## 定数バッファ構造体（256B アラインメント確保・常時 Map）
### `PostProcessParams`（80B）
| メンバー | 型 | 既定値 | 備考 |
|---|---|---|---|
| `enablePostProcess` | `uint32_t` | `1` | 全体 ON/OFF |
| `enableBloom` | `uint32_t` | `1` | Bloom ON/OFF |
| `enableToneMapping` | `uint32_t` | `1` | ACES トーンマッピング ON/OFF |
| `enableVignette` | `uint32_t` | `1` | ビネット ON/OFF |
| `bloomThreshold` / `bloomSoftKnee` / `bloomIntensity` | `float` | `0.85f` / `0.5f` / `0.65f` | 高輝度抽出・合成強度 |
| `exposure` | `float` | `1.0f` | 露出 |
| `vignetteIntensity` / `vignettePower` | `float` | `0.30f` / `1.6f` | ビネット強さ・減衰指数 |
| `chromaticAberration` | `float` | `0.0f` | 色収差 |
| `radialBlurStrength` | `float` | `0.0f` | 放射状ブラー強度 |
| `radialBlurCenterX` / `radialBlurCenterY` | `float` | `0.5f` / `0.5f` | 放射状ブラー中心 UV |
| `grayscale` / `sepia` | `float` | `0.0f` / `0.0f` | モノクロ・セピア強度 |
| `contrast` / `saturation` / `brightness` / `gamma` | `float` | `1.0f` / `1.05f` / `0.0f` / `1.0f` | カラーグレーディング・ガンマ |

### `BlurParams`（32B）
| メンバー | 型 | 既定値 / `SyncConstantBuffers()` 時 |
|---|---|---|
| `texelSizeX` / `texelSizeY` | `float` | `1.0f / 640.0f`, `1.0f / 360.0f`（実行時は `1.0f / bloomWidth_`, `1.0f / bloomHeight_`） |
| `directionX` / `directionY` | `float` | H-Blur 用 `(1.0f, 0.0f)` / V-Blur 用 `(0.0f, 1.0f)` |
| `spread` | `float` | `bloomSpread_`（既定 `1.5f`） |
| `padding[3]` | `float[3]` | `{ 0.0f, 0.0f, 0.0f }` |

H-Blur と V-Blur の間で GPU-CPU 上書き競合を避けるため、`paramsResource_`・`blurHResource_`・`blurVResource_` の **3 つの CBV を分離**している。

## 独自 RootSignature / PSO
| 項目 | 設定 |
|---|---|
| RootSignature（3 スロット） | `[0] CBV b0 (Pixel)` / `[1] DescriptorTable SRV t0 (Pixel)` / `[2] DescriptorTable SRV t1 (Pixel)` |
| StaticSampler | `s0 (Pixel)`: `MIN_MAG_MIP_LINEAR`, `CLAMP / CLAMP / CLAMP`, `COMPARISON_FUNC_NEVER`, `MaxLOD = D3D12_FLOAT32_MAX` |
| Flag | `D3D12_ROOT_SIGNATURE_FLAG_NONE`（頂点バッファレスのため InputLayout は `{ nullptr, 0 }`） |
| 共通 VS | `Engine/Shaders/Fullscreen.VS.hlsl` (`vs_6_0`) |
| PSO 3 種 | `bloomExtractPso_` (`BloomExtract.PS.hlsl`, `R16G16B16A16_FLOAT`) / `blurPso_` (`GaussianBlur.PS.hlsl`, `R16G16B16A16_FLOAT`) / `compositePso_` (`PostProcess.PS.hlsl`, `R8G8B8A8_UNORM`) |
| その他ステート | Blend 無効（全色書込） / `CULL_MODE_NONE` / `SOLID` / Depth・Stencil 無効 / `TRIANGLE` / MSAA 1 |

## レンダーターゲット（独自 RTV ヒープ 4 枠）
初期ステートはすべて `PIXEL_SHADER_RESOURCE`、クリア値は `(0, 0, 0, 1)`。それぞれ `SrvManager` から SRV を 1 枠確保し、`Finalize()` で 4 枠すべて `Free()` する。

| RTV Slot | リソース | サイズ | フォーマット |
|---|---|---|---|
| 0 | `bloomExtractTex_` | `bloomWidth_ × bloomHeight_`（1/2 解像度、下限 `1`） | `DXGI_FORMAT_R16G16B16A16_FLOAT` |
| 1 | `bloomBlurHTex_` | `bloomWidth_ × bloomHeight_`（1/2 解像度） | `DXGI_FORMAT_R16G16B16A16_FLOAT` |
| 2 | `bloomBlurVTex_` | `bloomWidth_ × bloomHeight_`（1/2 解像度） | `DXGI_FORMAT_R16G16B16A16_FLOAT` |
| 3 | `outputTex_` | `width_ × height_`（`WinApp::kWindowWidth × kWindowHeight`） | `DXGI_FORMAT_R8G8B8A8_UNORM` |

## 4 パスの実行フロー
1. **Pass 1（高輝度抽出）**: 1/2 Viewport/Scissor、`bloomExtractPso_`、`b0 = paramsResource_`、`t0 = sceneSrvHandle` → `bloomExtractTex_`（`DrawInstanced(3, 1, 0, 0)`）
2. **Pass 2（水平ブラー）**: `blurPso_`、`b0 = blurHResource_`、`t0 = bloomExtractSrvGPU_` → `bloomBlurHTex_`
3. **Pass 3（垂直ブラー）**: `blurPso_`、`b0 = blurVResource_`、`t0 = bloomBlurHSrvGPU_` → `bloomBlurVTex_`
4. **Pass 4（最終合成）**: フル Viewport/Scissor、`compositePso_`、`b0 = paramsResource_`、`t0 = sceneSrvHandle`、`t1 = bloomBlurVSrvGPU_` → `outputTex_`（または現在の RT）

各パスは `PIXEL_SHADER_RESOURCE → RENDER_TARGET → 描画 → PIXEL_SHADER_RESOURCE` のバリア遷移を行う。

### 実行関数の使い分け
- **`ExecuteToOffscreen(cmdList, sceneSrvHandle)`**: ImGui Scene ビュー用。`enablePostProcess != 0 && enableBloom != 0` のとき Pass 1〜3 を実行し、続けて Pass 4 で `outputTex_` へ書き込む（結果は `GetOutputSrvHandle()`）。
- **`PrepareBloom(cmdList, sceneSrvHandle)`**: Pass 1〜3 のみ先行実行（バックバッファをバインドする前に呼ぶ用途）。
- **`ExecuteToCurrentRenderTarget(cmdList, sceneSrvHandle, targetWidth, targetHeight)`**: Release 時などのバックバッファ出力用。Pass 4 のみ実行するため、Bloom 有効時は事前に `PrepareBloom()` を呼ぶ必要がある。

## プリセット 4 種（未指定項目は `PostProcessParams{}` 既定値）
| プリセット | 変更されるパラメータ | `bloomSpread_` |
|---|---|---|
| `Default` | すべて既定値 | `1.5f` |
| `Cyberpunk` | `bloomThreshold = 0.55`, `bloomSoftKnee = 0.6`, `bloomIntensity = 1.35`, `exposure = 1.15`, `vignetteIntensity = 0.45`, `chromaticAberration = 0.008`, `contrast = 1.15`, `saturation = 1.35` | `2.2f` |
| `Cinematic` | `bloomThreshold = 0.9`, `bloomIntensity = 0.45`, `exposure = 0.95`, `vignetteIntensity = 0.55`, `vignettePower = 1.4`, `contrast = 1.12`, `saturation = 0.88` | `1.6f` |
| `Retro` | `enableBloom = 0`, `vignetteIntensity = 0.65`, `chromaticAberration = 0.005`, `sepia = 0.75`, `contrast = 1.08` | `1.2f` |

## ImGui UI (`DrawImGui()`, `#ifdef USE_IMGUI`)
- ヘッダ `"Post-Processing Stack"`、`Enable Post Process` チェックボックス、4 プリセットボタン（無効時は以降を非表示）。
- **Bloom**: `Enable Bloom`, `Threshold` (`0〜2`), `Soft Knee` (`0〜1`), `Intensity` (`0〜3`), `Blur Spread` (`0.5〜4`)
- **Tone Mapping & Exposure**: `ACES Filmic Tone Mapping`, `Exposure` (`0.1〜3`), `Gamma` (`0.5〜2.5`)
- **Lens & Screen Effects**: `Enable Vignette`, `Vignette Intensity` (`0〜1.5`), `Vignette Power` (`0.5〜4`), `Chromatic Aberration` (`0〜0.05`, `%.4f`), `Radial Blur Strength` (`0〜0.5`), `Radial Blur Center` (`0〜1`, 強度 `> 0` のときのみ表示)
- **Color Grading**: `Brightness` (`-0.5〜0.5`), `Contrast` (`0.2〜2.5`), `Saturation` (`0〜2.5`), `Grayscale` (`0〜1`), `Sepia` (`0〜1`)

## `Finalize()` の解放処理
`dxCommon_->SetSceneDisplaySrvHandle({})` → 確保済み SRV 4 枠を `srvManager_->Free()` → CBV / マップポインタ / テクスチャ 4 枚 / `rtvHeap_` / PSO 3 種 / `rootSignature_` を解放。

## 注意点
> [!warning]
> - **リサイズ用再生成メソッドなし**: `width_` / `height_` は `Initialize()` 時の `WinApp::kWindowWidth` / `kWindowHeight` で固定されている。
> - **`ExecuteToCurrentRenderTarget()` は Bloom パスを実行しない**: Release 等で Bloom を使う場合は呼び出し前に `PrepareBloom()` が必要。
> - **`enableBloom == 0` / `enablePostProcess == 0` 時も Pass 4 は実行**: `t1` には `bloomBlurVSrvGPU_` がバインドされたままとなり、無効化は `PostProcess.PS.hlsl` 側の分岐に依存する。
> - **SRGB フォーマット**: `outputTex_` は `DXGI_FORMAT_R8G8B8A8_UNORM`（非 SRGB）。`PostProcess.PS.hlsl` も SRGB 変換を行わず、`gamma` が 1 以外のときだけ `pow` で補正する → [[PostProcessシェーダー]]
> - **`SetSceneDisplaySrvHandle`**: `Finalize()` ではクリアするが、`Initialize()` 内では登録しない（呼び出し元で登録する構成）。