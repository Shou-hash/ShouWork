---
tags: [class, scene, stage, foliage]
file: PalaceStage.h / PalaceStage.cpp
---

# PalaceStage

← [[00_Index]] | 関連: [[GameScene]] [[FoliageGrowController]] [[Player]] [[ModelLoader]] [[ModelDraw]] [[SceneModelUtils]] [[GameSceneSerializer]] [[StageCollision]] [[SceneEnvironment]]

`ForestCanal_Palace_v2` ステージ一式（静的本体＋植物 5 パーツ）の読み込み・水面アニメーション・植物成長コントローラ（[[FoliageGrowController]]）・木ターゲット座標収集・ImGui 編集を担当するクラス（アプリ層）。

## クラス図
```mermaid
classDiagram
  class PalaceStage {
    +Initialize(palaceDir)
    +Update(dt)
    +Draw(viewMatrix, projectionMatrix, cameraPosition)
    +CollectTreeTargets() vector~Vector3~
    +GetCollision() / GetTreeCollision() StageCollision
    +GetSizeRatio() float
    +GetPlacementVersion() / CarryToNewPlacement(position)
    +RebuildCollision()
    +RaycastCameraObstacle(from, to, outT) bool
    +ToggleFoliage()
    +GrowFoliageIfHidden()
    +IsFoliageTargetVisible() bool
    +GetTransform() Transform
    +SetTransform(t)
    +GetFoliage() FoliageGrowController
    +DrawTransformImGui()
    +DrawStaticInspectorImGui(selectedMeshIndex)
    +DrawFoliageInspectorImGui()
    -palaceStatic_ : shared_ptr~Model~
    -treeBark_ / folLeafCore_ / folCanopy_ / folHanging_ / folBushes_ : shared_ptr~Model~
    -transform_ : Transform
    -foliage_ : FoliageGrowController
    -waterTime_ : float
    -collision_ / treeCollision_ : StageCollision
    -AreTreesGrown() bool
    -InvalidateShadowIfChanged()
  }
  PalaceStage *-- FoliageGrowController
  PalaceStage *-- StageCollision
  PalaceStage --> Model
```

## 管理モデルと描画ステート
| メンバ | ファイル名（`Resources/ForestCanal_Palace_v2/`） | 読込 / ピボット / 役割 | 描画ステート (`blend`, `doubleSided`, `alphaCutout`) |
|---|---|---|---|
| `palaceStatic_` | `..._Static.obj` | `Model::CreateFromFile` | 通常不透明。名前に `"Foliage"` を含むと両面＋2値抜き。`"Water"` を含むと **Waterモード(`enableLighting = 5`, `Normal`ブレンド, 両面, `shininess = 220`, `color = {0.04, 0.14, 0.16, 0.90}`)** |
| `treeBark_` | `..._TREE_Bark.obj` | `LoadClusteredModel` / `Bottom` / `Trunk` | `None, false, false` |
| `folBushes_` | `..._FOL_Bushes.obj` | `LoadClusteredModel` / `Bottom` / `Bush` | `None, true, true` |
| `folLeafCore_` | `..._FOL_LeafCore.obj` | `LoadClusteredModel` / `Center` / `LeafCore` | `None, false, false` |
| `folCanopy_` | `..._FOL_Canopy.obj` | `LoadClusteredModel` / `Center` / `Canopy` | `None, true, true` |
| `folHanging_` | `..._FOL_Hanging.obj` | `LoadClusteredModel` / `Top` / `Hanging` | `None, true, true` |

## 主な処理
- **`Update(dt)`**: `waterTime_` を加算して `enableLighting == 5` のマテリアルへ書き込み → `foliage_.Update(dt)` → `SceneModelUtils::UpdateModelUV(palaceStatic_)` → `InvalidateShadowIfChanged()`。
- **`CollectTreeTargets()`**: `treeBark_->foliagePivots` を `transform_` のワールド行列で変換し、プレイヤーのスキル／演出等へ渡す木ターゲット座標配列を生成。**植物が非表示、または成長度 0.6 未満の間は空を返す**（スキル2が使えない条件になる）。
- **`RebuildCollision()`**: 宮殿本体（`collision_`）と幹・枝（`treeCollision_`）から [[StageCollision]] を作り、[[SceneEnvironment]] へ影の範囲と水面の高さを渡す。Transform を動かし終わったときにも呼ぶ。作り直すたびに `GetPlacementVersion()` が増え、[[GameScene]] が `CarryToNewPlacement()` でプレイヤーを同じ場所へ移す。
- **`GetSizeRatio()`**: 宮殿の Scale が既定（`kBaseScale` = 0.05）の何倍か。[[Player]]・[[Boss]]・[[GameCameraController]]・[[SceneEnvironment]] の判定や距離は、すべてこの値に追従する。
- **`RaycastCameraObstacle()`**: 追従カメラを遮る物を調べる。木は植物が育っている間（成長度 0.6 以上）だけ対象になる → [[GameCameraController]]
- **`InvalidateShadowIfChanged()`**: 配置・成長度・静的メッシュの表示設定が変わったときだけ、影の描き直しを [[SceneEnvironment]] へ頼む。
- **葉の透過**: `folBushes_` / `folCanopy_` / `folHanging_` は `Material::translucency = 0.7`、`folLeafCore_` は `0.25`。逆光で葉が透けて見え、木漏れ日の穴も空く。
- **`GrowFoliageIfHidden()`**: 植物が非表示状態なら成長アニメーションを発火（[[Player]] の Skill1 コールバックから呼ばれる）。

> [!note] `waveOrigin` の算出
> `Initialize` では `treeBark_->instances` の `pivot` 平均で `waveOrigin` を更新しようとしているが、現行 `ModelLoader::LoadClusteredModel` は `mergedInstances`＋`foliagePivots` 方式のため `instances` が空になり、既定値 `{13.38f, 0.0f, -25.08f}` が使われる（`foliagePivots` から平均を取る形へ統一可能）。

> [!warning] 注意点
> - **水面の描画順**: 半透明の水面を含む `palaceStatic_` を最初に描き、深度も書き込むため、水面越しの植物は隠れる → [[描画フロー]]
> - `LoadClusteredModel` に渡す最大クラスタ数（32 / 36）は現在無視される → [[ModelLoader]]
> - `CollectTreeTargets()` は毎フレーム新しい `vector` を作る（[[GameScene]] が毎フレーム呼ぶ）。
