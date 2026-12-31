---
tags: [class, model, obj, gltf, assimp, animation]
file: Engine/3d/ModelLoader.h / Engine/3d/ModelLoader.cpp
---

# ModelLoader / Model / RenderMeshInstance

← [[00_Index]] | 関連: [[ModelDraw]] [[OBJ読み込みフロー]] [[TextureManager]] [[PalaceStage]] [[FoliageGrowController]] [[Player]] [[ExtraModelManager]]

`ModelLoader.h` に3つの型と `ClusterPivotMode` がある。

```mermaid
classDiagram
  class Model {
    +name / sourcePath : string
    +instances : vector~RenderMeshInstance~
    +mergedInstances : vector~RenderMeshInstance~
    +foliagePivots : vector~Vector3~
    +useMergedDraw / allHidden : bool
    +skeleton : Skeleton
    +animations : vector~Animation~
    +hasSkinning / isPlayingAnimation / loopAnimation : bool
    +currentAnimationIndex / animationTime
    +skinningResource / skinningData
    +CreateFromOBJ(name, smoothing)$ shared_ptr~Model~
    +CreateFromFile(filePath, name)$ shared_ptr~Model~
    +SetRenderState(blendMode, doubleSided, alphaCutout)
    +UpdateAnimation(deltaTime)
    +UpdateSkinningBuffer()
    +PlayAnimation(index, loop, resetTime)
    +StopAnimation()
    +GetAnimationCount() / GetAnimationName(index)
    +PreDraw()$
    +PostDraw()$
    +Draw(transform, camera, overrideTex)
    +Draw(overrideTex)
  }
  class RenderMeshInstance {
    vertexResource / vertexGpuResource
    vertexBufferView / vertexCount
    materialResource / materialData
    wvpResource / wvpData
    transform
    uvScale, uvRotate, uvTranslate
    uiUVScale[2], uiUVRotate, uiUVTranslate[2]
    textureIndex
    defaultSrvGpuHandle
    visible
    blendMode = kBlendModeNormal
    doubleSided = false / alphaCutout = true
    name / materialName / pivot
    useLocalMatrix / localMatrix / localMatrixDirty
    行列キャッシュ / UVキャッシュ
  }
  class ModelLoader {
    -sDevice_ : ID3D12Device*$
    -sCommandList_ : ID3D12GraphicsCommandList*$
    -sDefaultTextureSrvHandleGPU_ : D3D12_GPU_DESCRIPTOR_HANDLE$
    -sModelMap_ : unordered_map~string, shared_ptr~Model~~$
    +Initialize(device, cmdList, defaultTex)$
    +LoadModel(dir, file, name)$
    +LoadOBJ(dir, file, name)$
    +CreateFromFile(filePath, name)$
    +CreateFromOBJ(name, smoothing)$
    +LoadClusteredModel(filePath, name, pivotMode, maxClusters)$
    +LoadTextureAndCreateSRV(path)$
    +Finalize()$
  }
  Model "1" *-- "n" RenderMeshInstance
  Model ..> ModelLoader : CreateFrom系を委譲
  Model ..> ModelDraw : Draw委譲
  ModelLoader ..> TextureManager
```

## Model = メッシュ(マテリアル)ごとの RenderMeshInstance の束
Assimp がマテリアル単位で分割した `aiMesh`（`ModelData.meshes`）1 つにつき、1 つの `RenderMeshInstance`（= 描画 1 回分）が生成される。各 instance が **自分専用の頂点・Material・WVP バッファ** を持ち、UV / Transform / BlendMode / 表示フラグも個別に管理する。

> [!note] 頂点バッファは2つ
> `vertexResource` は CPU から読める元データ（UPLOAD ヒープ。[[StageCollision]] の作成にも使う）、`vertexGpuResource` は描画用の GPU 専用メモリ（DEFAULT ヒープ）。読み込み時に `CopyToGpuMemory` が転送し、`vertexBufferView` は後者を指す。UPLOAD のまま描くと毎フレーム全頂点が転送され、大きなモデルで重くなる。読み込み後に `vertexResource` を書き換えても描画には反映されない。

| 描画リスト | 作る関数 | 用途 |
|---|---|---|
| `instances` | `LoadModel` | 通常のモデル |
| `mergedInstances` | `LoadClusteredModel` | 植物。頂点にピボットを焼き込んだ結合メッシュ（この場合 `instances` は空） |

どちらを描くかは `useMergedDraw` で決まり、`allHidden` が `true` なら何も描かない → [[ModelDraw]]。

## 読み込み関数
| 関数 | 内容 |
|---|---|
| `CreateFromOBJ(name)` | `name` が実在するパスならそのまま `CreateFromFile`。違えば `Resources/名前/名前{.obj, .glb, .gltf}` → `Resources/名前{.obj, .glb, .gltf}` の順に探す |
| `CreateFromFile(filePath, name)` | パスをフォルダとファイル名に分けて `LoadModel` へ |
| `LoadOBJ(dir, file, name)` | `LoadModel` へのラッパー |
| `LoadModel(dir, file, name)` | 下図の本体 |
| `LoadClusteredModel(...)` | 植物用（後述） |

```mermaid
flowchart TD
  A["LoadModel: パスを正規化してキーにする"] --> D{"sModelMap_ に<br/>キャッシュあり?"}
  D -->|Yes| E["キャッシュ済み shared_ptr<Model> を返却"]
  D -->|No| F["LoadModelFile (Assimp) → ModelData<br/>(meshes / skeleton / animations)"]
  F --> K["SkinningBuffer を作成（骨が無くても useSkinning=0 で作る）"]
  K --> G["各メッシュ: VB / Material / WVP のUploadバッファ作成"]
  G --> H["Material初期値: baseColor / LightManger既定のLightingMode・Shininess / UV単位"]
  H --> I["テクスチャ: 埋め込みがあればメモリから、<br/>無ければファイル、どちらも無ければデフォルト"]
  I --> J["instances に追加 → sModelMap_ に登録して返却"]
```

デフォルトテクスチャは `Initialize` に渡されたハンドル。[[GameScene]] では白テクスチャ（[[SceneLighting]]）、[[TitleScene]] では `monsterBall.png`。詳細は [[OBJ読み込みフロー]]。

## LoadClusteredModel（植物用）
繋がった三角形の塊（連結成分）ごとにピボットを求め、頂点へ焼き込む。1モデルを1ドローコールのまま、塊ごとに成長アニメーションさせるための仕組み → [[FoliageGrowController]]

1. 頂点位置を `max(最大スパン × 0.0001, 0.01)` の格子に丸めて溶接し、`DisjointSet`（Union-Find）で三角形を連結成分へ分ける
2. 塊の AABB からピボットを決める: `Bottom` = 底面中心 / `Center` = 中心 / `Top` = 上面中心
3. ピボットを `boneWeights[0..2]`、有効フラグ `1.0` を `boneWeights[3]` に書く（`boneIndices` は 0）。`foliagePivots` にも追加
4. メッシュごとに `mergedInstances` を1つ作り、`useMergedDraw = true`・`hasSkinning = false` にする

キャッシュキーは `正規化パス#vspivot#ピボット番号`。通常読み込みとは別の `Model` になる。

## スキニング / アニメーション
- `UpdateAnimation(dt)`: 時間を進める（ループは `fmod`、非ループは終端で停止）→ キーフレーム補間（移動・拡縮は Lerp、回転は Slerp）→ 親子順にスケルトン空間行列を計算 → `UpdateSkinningBuffer`
- `UpdateSkinningBuffer`: `useSkinning` に `hasSkinning` を反映し、`inverseBindPose × skeletonSpace` と逆転置行列を最大 `kMaxBones`(256) 本ぶん書く
- `useSkinning == 2`（植物の成長）は [[FoliageGrowController]] が直接書き込む
- [[Player]] は `UpdateAnimation` を使わず、自前のクロスフェード結果を `skinningData` へ書く

## メモ
- `Model::CreateFromOBJ` / `CreateFromFile` は `ModelLoader` に委譲、`Model::Draw/PreDraw/PostDraw` は [[ModelDraw]] に委譲（ヘッダーは `Model`、実装は `ModelLoader.cpp`）
- `sModelMap_` で同一ファイルパスの読み込み結果をキャッシュしている（同一モデルを複数回ロードすると同じ `shared_ptr<Model>` を共有する点に注意。Transform やマテリアルも共有される）
- キャッシュは強参照なので、シーンを抜けても `ModelLoader::Finalize()` までモデルは解放されない
- `ModelLoader::Finalize()` は `sModelMap_.clear()` とポインタのリセットを実装済み（`sDefaultTextureSrvHandleGPU_` はリセットしない）
- 第2引数 `smoothing` は**受け取るだけで未使用**
- `sCommandList_` を保持するが未使用
- `RenderMeshInstance::textureIndex` は [[ModelDraw]] が参照していないので**描画には反映されない** → [[気づき・改善候補]]

> [!warning] `maxClusters` は無視される
> `LoadClusteredModel` の `maxClusters` は `(void)` で捨てられ、塊は統合されない（コード内コメントに「上限統合を廃止」とある）。塊が増えてもドローコールは増えない。[[PalaceStage]] 側の「クラスタ数を計 164 以下に削減」というコメントは現在の動作と合っていない。
