---
tags: [class, model, obj, assimp]
file: ModelLoader.h / ModelLoader.cpp
---

# ModelLoader / Model / RenderMeshInstance

← [[00_Index]] | 関連: [[ModelDraw]] [[OBJ読み込みフロー]] [[TextureManager]] [[GameScene]]

`ModelLoader.h` に3つの型がある。

```mermaid
classDiagram
  class Model {
    +name : string
    +instances : vector~RenderMeshInstance~
    +CreateFromOBJ(name, smoothing)$ shared_ptr~Model~
    +PreDraw()$+PostDraw()$
    +Draw(transform, camera, overrideTex)
    +Draw(overrideTex)
  }
  class RenderMeshInstance {
    vertexResource / vertexBufferView / vertexCount
    materialResource / materialData
    wvpResource / wvpData
    transform
    uvScale, uvRotate, uvTranslate
    uiUVScale[2], uiUVRotate, uiUVTranslate[2]
    textureIndex
    defaultSrvGpuHandle
    visible
    blendMode = kBlendModeNormal
  }
  class ModelLoader {
    -sDevice_ : ID3D12Device*$
    -sCommandList_ : ID3D12GraphicsCommandList*$-sDefaultTextureSrvHandleGPU_ : D3D12_GPU_DESCRIPTOR_HANDLE$
    -sModelMap_ : unordered_map~string, shared_ptr~Model~~$+Initialize(device, cmdList, defaultTex)$
    +LoadOBJ(dir, file, name)$+CreateFromOBJ(name, smoothing)$
    +LoadTextureAndCreateSRV(path)$+Finalize()$
  }
  Model "1" *-- "n" RenderMeshInstance
  Model ..> ModelLoader : CreateFromOBJ委譲
  Model ..> ModelDraw : Draw委譲
  ModelLoader ..> TextureManager
```

## Model = メッシュ(マテリアル)ごとの RenderMeshInstance の束
Assimp がマテリアル単位で分割した `aiMesh`（`ModelData.meshes`）1 つにつき、1 つの `RenderMeshInstance`（= 描画 1 回分）が生成される。各 instance が **自分専用の頂点・Material・WVP バッファ** を持ち、UV / Transform / BlendMode / 表示フラグも個別に管理する。

## CreateFromOBJ(modelName)

```mermaid
flowchart TD
  A["Resources/名前/名前.obj を探す"] -->|無ければ| B["Resources/名前.obj"]
  A -->|あれば| C["LoadOBJ"]
  B --> C
  C --> D{"sModelMap_ に<br/>キャッシュあり?"}
  D -->|Yes| E["キャッシュ済み shared_ptr<Model> を返却"]
  D -->|No| F["LoadObjFile (Assimp) → ModelData(meshes)"]
  F --> G["各メッシュ: VB / Material / WVP のUploadバッファ作成"]
  G --> H["Material初期値: 白 / LightManger既定のLightingMode・Shininess / UV単位"]
  H --> I["テクスチャ: パスが存在すれば TextureManager、無ければデフォルト(uvChecker)"]
  I --> J["instances に追加 → sModelMap_ に登録して返却"]
```

詳細は [[OBJ読み込みフロー]]。

## メモ
- `Model::CreateFromOBJ` は `ModelLoader::CreateFromOBJ` に委譲、`Model::Draw/PreDraw/PostDraw` は [[ModelDraw]] に委譲（ヘッダーは `Model`、実装は `ModelLoader.cpp`）
- `sModelMap_` で同一ファイルパスの読み込み結果をキャッシュしている（同一モデルを複数回ロードすると同じ `shared_ptr<Model>` を共有する点に注意）
- `ModelLoader::Finalize()` は `sModelMap_.clear()` とポインタのリセットを実装済み
- 第2引数 `smoothing` は**受け取るだけで未使用**
- `sCommandList_` を保持するが未使用
- `RenderMeshInstance::textureIndex` は GameScene の ImGui で変更できるが、[[ModelDraw]] が参照していないので**描画には反映されない** → [[気づき・改善候補]] #3