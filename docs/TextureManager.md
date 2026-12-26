---
tags: [class, texture, srv]
file: Engine/2d/TextureManager.h / Engine/2d/TextureManager.cpp
---

# TextureManager

← [[00_Index]] | 関連: [[SrvManager]] [[テクスチャアップロード]] [[ModelLoader]] [[DirectXCommon関数群]] [[初期化フロー]]

**シングルトン** (`GetInstance()`) のテクスチャ管理クラス。ファイル読込とメモリ上画像バイナリ（`.glb` 埋め込みテクスチャ等）の両方に対応し、キャッシュと SRV 管理を行う。コピー禁止。

```mermaid
classDiagram
  class TextureManager {
    <<singleton>>
    +GetInstance()$ TextureManager*
    +Initialize(dxCommon, srvManager)
    +LoadTexture(filePath)
    +LoadTextureAndCreateSRV(filePath) GPUHandle
    +LoadTextureFromMemoryAndCreateSRV(cacheKey, data, dataSize, w, h, formatHint) GPUHandle
    +GetMetaData(filePath) TexMetadata
    +GetSrvIndex(filePath) uint32_t
    +GetSrvHandleGPU(filePath) GPUHandle
    +Finalize()
    -NormalizePath(filePath)$ string
    -LoadTextureFile(filePath, outImages) bool
    -CreateTextureResource(device, metadata) ComPtr
    -UploadTextureData(tex, mipImages, device, cmdList)
    -directXCommon_ : DirectXCommon*
    -srvManager_ : SrvManager*
    -textureDatas_ : unordered_map~string, TextureData~
  }
  class TextureData {
    +metadata : TexMetadata
    +resource : ComPtr~ID3D12Resource~
    +srvIndex : uint32_t
    +srvHandleCPU : CPUHandle
    +srvHandleGPU : GPUHandle
  }
  TextureManager *-- TextureData
```

## 読み込みフロー
### `LoadTexture(filePath)` / `LoadTextureAndCreateSRV(filePath)`
1. `NormalizePath()` (`std::filesystem::path(filePath).lexically_normal().generic_string()`) でキーを生成し、`textureDatas_.contains(key)` ならスキップ。
2. `LoadTextureFile()`: 拡張子を小文字化し `.dds` (`LoadFromDDSFile` / `DDS_FLAGS_NONE`)・`.tga` (`LoadFromTGAFile`)・その他 (`LoadFromWICFile` / `WIC_FLAGS_NONE`) で読込。失敗時は `false` を返してスキップ（`assert` なし、`LoadTextureAndCreateSRV` は `{0}` を返す）。
3. ミップマップ生成: `mipLevels > 1`・圧縮形式・`1×1` 画像はそのまま。それ以外は `GenerateMipMaps(..., TEX_FILTER_DEFAULT, 0, mipImages)` を試み、失敗時は元画像をそのまま使う。
4. `CreateTextureResource()` → `UploadTextureData()` → `srvManager_->Allocate()` → `srvManager_->CreateSRVforTexture2D(...)` → `textureDatas_[key]` へ格納。

### `LoadTextureFromMemoryAndCreateSRV(...)`
- `cacheKey` は正規化せずそのままキャッシュキーに使う。
- `uncompressedWidth > 0 && uncompressedHeight > 0` のときは `DXGI_FORMAT_R8G8B8A8_UNORM` で 2D 初期化して行コピー。
- それ以外は `formatHint`（`dds` / `.dds` / `tga` / `.tga` / その他 WIC）でメモリ読込し、同様にミップ生成・リソース生成・転送・SRV 作成を行う。

### Getter / 終了処理
- `GetMetaData` / `GetSrvIndex` / `GetSrvHandleGPU`: `NormalizePath` 後に `assert(textureDatas_.contains(key))` してから返す。
- `Finalize()`: `textureDatas_.clear()` とポインタの `nullptr` 化のみ実行。

## 実装の特徴（DirectXCommon 版との違い）
| | TextureManager (**実際に使われる**) | [[DirectXCommon関数群]] の同名関数 (未使用) |
|---|---|---|
| WIC 読込 | `WIC_FLAGS_NONE` | `WIC_FLAGS_FORCE_SRGB` |
| ミップ生成 | `TEX_FILTER_DEFAULT` | `TEX_FILTER_SRGB` |
| ヒープ | `CUSTOM` / `WRITE_BACK` / `L0` | `DEFAULT` |
| 初期ステート | `GENERIC_READ` | `COPY_DEST` |
| 転送 | `WriteToSubresource`（CPU から直接） | `UpdateSubresources`（GPU コピー） |
| 中間バッファ | 不要 | 必要 |

> [!warning] 気づき
> - **sRGB 指定が無い**ため画像は線形扱い（非圧縮メモリ読込も `R8G8B8A8_UNORM`）。[[DirectXCommon関数群]] 側の `FORCE_SRGB` / `TEX_FILTER_SRGB` と挙動が異なる。→ [[テクスチャアップロード]]
> - **`WriteToSubresource` はスライス 0 固定**: `DepthOrArraySize = metadata.arraySize` で確保しているが、ループは `GetImage(mip, 0, 0)` のみ転送するため、キューブマップや配列テクスチャのスライス 1 以降は転送されない。
> - `UploadTextureData` の引数 `device` / `commandList` は未使用。
> - `WriteToSubresource` はテクスチャ＋カスタムヒープの組み合わせで GPU / ドライバ依存の機能。
> - `Finalize()` は `textureDatas_.clear()` のみで、`srvManager_->Free(srvIndex)` は呼ばない（終了時全体破棄前提）。