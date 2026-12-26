---
tags: [class, pso, blend]
file: Engine/Base/BlendManager.h / Engine/Base/BlendManager.cpp
---

# BlendManager

← [[00_Index]] | 関連: [[Framework]] [[ModelDraw]] [[GameScene]] [[DirectXCommon関数群]] [[初期化フロー]] [[描画フロー]]

**ブレンドモード × カリング × 不透明 Early-Z（任意）ごとに PSO を保持・切替するシングルトン。**

```mermaid
classDiagram
  class BlendManager {
    <<singleton>>
    +GetInstance()$ BlendManager*
    +CreateBlendDesc(BlendMode)$ D3D12_BLEND_DESC
    +Initialize(device, rootSig, VS, PS, rtvFmt, dsvFmt)
    +InitializeOpaquePipelineStates(device, rootSig, VS, opaquePS, rtvFmt, dsvFmt)
    +GetPipelineState(blendMode, doubleSided, alphaCutout) ID3D12PipelineState*
    +SetPipelineState(cmdList, blendMode, doubleSided, alphaCutout)
    +Finalize()
    -BuildPipelineSet(...)
    -pipelineStates_ : array~ComPtr~PSO~, kCountOfBlendMode~
    -pipelineStatesNoCull_ : array~ComPtr~PSO~, kCountOfBlendMode~
    -opaquePipelineStates_ : array~ComPtr~PSO~, kCountOfBlendMode~
    -opaquePipelineStatesNoCull_ : array~ComPtr~PSO~, kCountOfBlendMode~
  }
  class BlendMode {
    <<enum>>
    kBlendModeNone
    kBlendModeNormal
    kBlendModeAdd
    kBlendModeSubtract
    kBlendModeMultily
    kBlendModeScreen
    kCountOfBlendMode
  }
  BlendManager ..> BlendMode
```

## ブレンド式一覧
カラー = `Src * SrcBlend (op) Dest * DestBlend`。
全モード共通で **`RenderTargetWriteMask = R | G | B`**（オフスクリーン RT の α=1.0 を保護）および α ブレンド **`SrcBlendAlpha = ZERO` / `BlendOpAlpha = ADD` / `DestBlendAlpha = ONE`**（既存 RT の α 値を維持）。

| モード | BlendEnable | SrcBlend | BlendOp | DestBlend | 結果 |
|---|---|---|---|---|---|
| None | FALSE | - | - | - | 上書き |
| Normal | TRUE | SRC_ALPHA | ADD | INV_SRC_ALPHA | `Src*a + Dest*(1-a)` |
| Add | TRUE | SRC_ALPHA | ADD | ONE | `Src*a + Dest` |
| Subtract | TRUE | SRC_ALPHA | **REV_SUBTRACT** | ONE | `Dest - Src*a` |
| Multiply | TRUE | ZERO | ADD | SRC_COLOR | `Dest*Src` |
| Screen | TRUE | INV_DEST_COLOR | ADD | ONE | `Src*(1-Dest) + Dest` |

> [!tip] REV_SUBTRACT
> `D3D12_BLEND_OP_SUBTRACT` は `Src - Dest`。`Dest - Src` にしたいので **REV**_SUBTRACT を使う。

## Initialize / PSO 配列（4種 × 6モード＝最大24個）
- InputLayout（**5 要素**、すべて `PER_VERTEX_DATA` / `D3D12_APPEND_ALIGNED_ELEMENT`）:
  - `POSITION` (`R32G32B32A32_FLOAT`)
  - `TEXCOORD` (`R32G32_FLOAT`)
  - `NORMAL` (`R32G32B32_FLOAT`)
  - **`INDEX`** (`R32G32B32A32_SINT`)
  - **`WEIGHT`** (`R32G32B32A32_FLOAT`)
  → C++ の [[Common構造体|VertexData]] と一致。
- Rasterizer: `D3D12_FILL_MODE_SOLID`、`CULL_MODE_BACK`（通常）と `CULL_MODE_NONE`（両面）の 2 セットを自動生成。
- DepthStencil: **Depth 有効・書き込み ALL・LESS**（全モード共通）。
- `InitializeOpaquePipelineStates()`: `opaquePixelShaderBlob` が null なら早期 return。任意で `discard` を含まない不透明専用 PS 用 PSO（背面 / 両面）を追加生成。

## GetPipelineState / SetPipelineState / Finalize
- `GetPipelineState(blendMode, doubleSided = false, alphaCutout = true)`: `static_cast<uint32_t>(blendMode) >= kCountOfBlendMode` なら `nullptr`。`!alphaCutout` で不透明 PSO が生成済みならそれを返し、無ければ標準配列（`NoCull` or `Back`）→ `pipelineStates_[index]` へフォールバック。キャッシュ比較（[[ModelDraw]] の `sLastPso_`）にも使用。
- `SetPipelineState(...)`: 取得した PSO が非 null なら `commandList->SetPipelineState()`。
- `Finalize()`: 4 配列すべて `Reset()`。

> [!warning] 注意点
> - enum 名が `kBlendModeMultily`（typo: Multiply）。
> - [[Framework]] では `InitializeOpaquePipelineStates()` を呼んでいないため、`alphaCutout = false` 指定時も現状は標準 PS の PSO へフォールバックする。
> - [[Framework]] から `DXGI_FORMAT_R8G8B8A8_UNORM_SRGB` が渡されているが、[[DirectXCommon関数群|DirectXCommon]] の `sceneRenderTarget_` はリソース本体が `TYPELESS`（クリア値 `UNORM_SRGB`）である一方、**RTV/SRV は `DXGI_FORMAT_R8G8B8A8_UNORM` で生成されておりフォーマット不整合がある**。
> - 透明描画でも Depth 書き込み ON なので、描画順次第で後ろの物体が消える → [[気づき・改善候補]]。