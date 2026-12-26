---
tags: [class, scene, editor, model]
file: ExtraModelManager.h / ExtraModelManager.cpp
---

# ExtraModelManager

← [[00_Index]] | 関連: [[GameScene]] [[GameSceneEditorUI]] [[ContentBrowserPanel]] [[SceneModelUtils]] [[ModelLoader]] [[ModelDraw]]

[[ContentBrowserPanel]] から Hierarchy へドラッグ＆ドロップされた任意の 3D モデルを管理するクラス（アプリ層）。

## クラス図
```mermaid
classDiagram
  class ExtraModelManager {
    +Clear()
    +AddFromFile(filePath) int
    +RemoveAt(index)
    +Update(dt, viewMatrix, projectionMatrix)
    +Draw()
    +DrawInspectorImGui(modelIndex, selectedMeshIndex)
    +IsEmpty() bool
    +GetCount() int
    +GetModel(index) shared_ptr~Model~
    -models_ : vector~shared_ptr~Model~~
  }
  ExtraModelManager --> Model
```

## 主な処理
- **`AddFromFile`**: 拡張子を小文字化し `.obj` / `.gltf` / `.glb` のみ許可。`Model::CreateFromFile(filePath)` で読み込み、追加先インデックスを返す（非対応または失敗時は `-1`）。
- **`Update`**:
  - 同一 `Model*` が複数登録されていても `std::unordered_set<Model*>` でアニメーション更新（`UpdateAnimation`）の重複実行を防止。
  - `SceneModelUtils::UpdateModelUV(model)` で UV 行列を更新。
  - 各 `RenderMeshInstance` の `WVP`・`World`・`WorldInverseTranspose`（`SceneModelUtils::MakeInverseTranspose`）を毎フレーム更新。
- **`Draw`**: 全モデルを `ModelDraw::Draw(model.get())`（各インスタンス個別の `wvpData` を使用）で描画。
- **`DrawInspectorImGui`**: サブメッシュ切替、Visible / Double Sided / Alpha Cutout / BlendMode、Transform、Material・ライティングモード（0〜5: Water 含む）を編集。

> [!warning] 注意点
> - [[ModelLoader]] のキャッシュにより、同じファイルを2回追加すると**同じ `Model` を共有する**。Transform も共有されるため、2個目を別の場所には置けない。
> - `RemoveAt` で一覧から消しても、モデルはキャッシュに残る（再追加すると以前の Transform やマテリアルのまま）。
> - 追加したモデルは [[GameSceneSerializer]] の保存対象外。
