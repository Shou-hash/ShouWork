---
tags: [class, scene, lighting, texture]
file: SceneLighting.h / SceneLighting.cpp
---

# SceneLighting

← [[00_Index]] | 関連: [[GameScene]] [[LightManager]] [[ModelLoader]] [[SrvManager]] [[TextureManager]] [[GameSceneSerializer]] [[SceneEnvironment]]

[[GameScene]] から分離された**平行光源（`DirectionalLight`）とデフォルト用 1×1 白テクスチャ**の管理クラス（アプリ層）。

## クラス図
```mermaid
classDiagram
  class SceneLighting {
    +Initialize(device, srvManager)
    +Finalize()
    +Update()
    +DrawDirectionalLightImGui()
    +GetWhiteTextureHandle() D3D12_GPU_DESCRIPTOR_HANDLE
    +GetDirectionalLightResource() ID3D12Resource*
    +GetDirectionalLightData() DirectionalLight*
    +GetUiLightDirection() array~float, 3~
    +SetUiLightDirection(x, y, z)
    +SetLightColor(color)
    +SetLightIntensity(intensity)
    -InitializeWhiteTexture(device)
    -srvManager_ : SrvManager*
    -whiteTextureHandle_ : D3D12_GPU_DESCRIPTOR_HANDLE
    -whiteTextureResource_ : ComPtr~ID3D12Resource~
    -whiteSrvIndex_ : uint32_t
    -directionalLightResource_ : ComPtr~ID3D12Resource~
    -directionalLightData_ : DirectionalLight*
    -uiLightDirection_[3] : float
  }
  SceneLighting --> SrvManager
  SceneLighting --> TextureManager
```

## 主な処理
- **`InitializeWhiteTexture`**: `Resources/white1x1.png` が存在すれば [[TextureManager]] 経由で読込。存在しない場合は `WRITE_BACK` / `L0` の 1×1 `R8G8B8A8_UNORM_SRGB`（`0xFFFFFFFF`）をメモリ生成し、`srvManager_->Allocate()` で SRV を作成。テクスチャ無しマテリアル用のデフォルトハンドルとして `ModelLoader::Initialize` へ渡す。
- **平行光源初期化**: 既定値は `color = {1.0, 0.98, 0.92, 1.0}`、`direction = {-0.252, -0.755, -0.605}`（奥の上空から手前へ差す逆光）、`intensity = 5.0`。点光源とスポットライトの強さは 0 にし、太陽と環境光を主役にする。リソースは `ModelDraw::Initialize` 経由で `LightManger` の外部平行光源スロットへ渡される。
- **`Update`**: `uiLightDirection_` を正規化して `directionalLightData_->direction` へ反映（長さ 0 付近は `{0, -1, 0}` にフォールバック）。
- **`DrawDirectionalLightImGui`**: 平行光源の欄に続けて、影・霧・空の調整（[[SceneEnvironment]]）も表示する。
- **`Finalize`**: メモリ生成した白テクスチャの SRV（`whiteSrvIndex_ != UINT32_MAX`）を `srvManager_->Free()` で解放し、各種リソースをリセット。

> [!warning] 白テクスチャの解放とモデルキャッシュ
> `white1x1.png` が無い環境では、`Finalize` で白テクスチャの SRV を解放しても、[[ModelLoader]] のキャッシュに残ったモデルが古いハンドルを持ち続ける。シーンへ入り直すと、別のテクスチャが表示される恐れがある。画像がある通常の環境では、[[TextureManager]] が終了まで保持するため起きない。

> [!note] 以前のセーブデータ
> `save_data.json` は光の向き・色・強さを含むため、この既定値へ変える前に保存したデータを読み込むと、当時の光に戻る。
