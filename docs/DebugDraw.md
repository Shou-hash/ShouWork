---
tags: [class, engine, debug, rendering]
file: Engine/3d/DebugDraw.h / Engine/3d/DebugDraw.cpp
---

# DebugDraw

← [[00_Index]] | 関連: [[DebugLineシェーダー]] [[Collision]] [[RootSignatureとCBV対応表]] [[Framework]] [[フレームループ]] [[描画フロー]]

デバッグラインを一括描画するシングルトンクラス。毎フレーム `Clear()` でリセットし、`Update` / `Draw` 中にキューへ登録されたラインを `Render()` で1回の `DrawInstanced` にまとめて描画する。

```mermaid
classDiagram
  class DebugDraw {
    <<singleton>>
    +GetInstance()$ DebugDraw*
    +Initialize(dxCommon, dxcUtils, dxcCompiler, dxcIncludeHandler)
    +Finalize()
    +Clear()
    +DrawLine(start, end, color)
    +DrawGrid(halfExtent, step, color)
    +DrawAxis(origin, length)
    +DrawBox(min, max, color)
    +DrawAABB(aabb, color)
    +DrawSphere(center, radius, color, segments)
    +DrawRay(origin, direction, length, color)
    +Render(cmdList, viewMatrix, projectionMatrix, restoreRootSignature)
    +SetEnabled(enabled)
    +IsEnabled() bool
    -kMaxLines = 16384$
    -kMaxVertices = 32768$
    -vertices_ : vector~LineVertex~
    -enabled_ : bool = true
  }
  DebugDraw ..> Collision : AABB
```

## 定数・バッファ
| 項目 | 内容 |
|---|---|
| `kMaxLines` / `kMaxVertices` | `16384` 本 / `32768` 頂点 |
| `LineVertex` | `Vector3 position` + `Vector4 color`（28B/頂点） |
| 頂点バッファ | `CreateBufferResource`（UPLOAD ヒープ・常時 Map）。`sizeof(LineVertex) * kMaxVertices`（約 896 KB） |
| ViewProjection CBV | 256B アラインメント・常時 Map。初期値は単位行列 |
| `vertices_` 予約容量 | `Initialize` で `reserve(4096)` |

## 独自 RootSignature / PSO
| 項目 | 設定 |
|---|---|
| RootSignature | 1 スロットのみ: `[0] CBV (b0 / VERTEX)`、`ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT` |
| シェーダー | `Engine/Shaders/DebugLine.VS.hlsl` (`vs_6_0`) / `DebugLine.PS.hlsl` (`ps_6_0`) |
| InputLayout | 2 要素: `POSITION` (`R32G32B32_FLOAT`) / `COLOR` (`R32G32B32A32_FLOAT`) |
| Blend | αブレンド有効（`SRC_ALPHA` / `INV_SRC_ALPHA`, `ADD`, alpha: `ONE` / `ZERO`） |
| Rasterizer | `CULL_MODE_NONE` / `FILL_MODE_SOLID` |
| DepthStencil | `DepthEnable = TRUE`, `DepthWriteMask = ALL`, `LESS_EQUAL`, Stencil 無効 |
| Format / Topology | `R8G8B8A8_UNORM_SRGB` / `D24_UNORM_S8_UINT` / `PRIMITIVE_TOPOLOGY_TYPE_LINE` / MSAA 1 |

## 描画プリミティブ API
| 関数 | 既定値・仕様 |
|---|---|
| `DrawLine(start, end, color)` | `color = {1,1,1,1}`。`!enabled_` または上限超過時は無視 |
| `DrawGrid(halfExtent, step, color)` | `halfExtent = 10.0f`, `step = 1.0f`, `color = {0.35,0.35,0.35,0.85}`。中央軸線（`i == 0`）のみ `{0.55,0.55,0.55,color.w}` |
| `DrawAxis(origin, length)` | `origin = {0,0,0}`, `length = 2.0f`。X=赤 / Y=緑 / Z=青 |
| `DrawBox(min, max, color)` | `color = {0.2,1,0.4,1}`。手前面4 + 奥面4 + 柱4 の計12本 |
| `DrawAABB(aabb, color)` | `DrawBox(aabb.min, aabb.max, color)` へ委譲 |
| `DrawSphere(center, radius, color, segments)` | `color = {0.2,0.9,1,1}`, `segments = 20`。XZ / XY / YZ の3大円を描画（`radius <= 0` または `segments < 4` は無視） |
| `DrawRay(origin, direction, length, color)` | `color = {1,0.85,0.1,1}`。`origin` → `origin + direction * length` |

## `Render()` の処理手順
1. `!initialized_ || !enabled_ || !commandList || vertices_.empty()` なら `vertices_.clear()` して終了
2. `mappedVertices_` へ `memcpy`、`*mappedViewProj_ = Multiply(viewMatrix, projectionMatrix)`
3. 独自 RS・PSO・`D3D_PRIMITIVE_TOPOLOGY_LINELIST`・CBV `[0]`・VB をセットして `DrawInstanced(vertexCount, 1, 0, 0)`
4. `restoreRootSignature` が渡されていれば `SetGraphicsRootSignature` で復帰
5. `vertices_.clear()`

## 注意点
> [!warning]
> - `Render()` はプリミティブトポロジを `LINELIST` へ変更するが、`restoreRootSignature` 指定時も **RootSignature しか戻さない**。後続で三角形描画を行う場合は `TRIANGLELIST` の再設定が必要。
> - 頂点バッファ・CBV を常時 Map して毎フレーム直接上書きするため、フレームインフライト導入時はフレームごとのリングバッファ分離が必要（現状は GPU 待機前提）。
> - PSO の `RTVFormats[0]` は `DXGI_FORMAT_R8G8B8A8_UNORM_SRGB` 指定だが、Scene RT の RTV は `R8G8B8A8_UNORM`（→ [[DirectXCommon関数群]]）で**一致していない**。
> - α ブレンドが `ONE` / `ZERO`・書き込みマスク ALL のため、Scene RT の α 値を上書きする（[[BlendManager]] の PSO は α を保護している）。
> - **`Render()` はどこからも呼ばれていない**。[[Framework]] が `Initialize` / `Clear` / `Finalize` を呼ぶだけなので、現状は `DrawLine` 等で登録しても画面に出ない。シーンの `Draw` で `Render()` を呼ぶ必要がある。