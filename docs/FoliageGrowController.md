---
tags: [class, scene, foliage, animation]
file: FoliageGrowController.h / FoliageGrowController.cpp
---

# FoliageGrowController

← [[00_Index]] | 関連: [[PalaceStage]] [[Player]] [[ModelLoader]] [[ModelDraw]] [[Object3d_VS]] [[GameSceneSerializer]]

植物が起点から波のように生えてくる演出の進行度を管理するクラス（アプリ層）。[[PalaceStage]] が値として所有する。頂点の拡縮そのものは [[Object3d_VS]]（`useSkinning == 2`）が行い、このクラスは進行度などのパラメータを SkinningBuffer に書き込む。

## クラス図
```mermaid
classDiagram
  class FoliageGrowController {
    +Clear()
    +RegisterPlant(model, instanceIndex, pivot, role, waveFactor)
    +RegisterClusteredModel(model, role, waveOrigin)
    +SetTotalDuration(seconds) / GetTotalDuration()
    +SetWaveSpread(spread) / GetWaveSpread()
    +SetProgress(progress) / GetProgress()
    +TriggerToggle()
    +ResetHidden()
    +Update(deltaTime)
    +IsTargetVisible() bool
    +GetRegisteredCount() size_t
    +GetActiveDrawMode() const char*
    -TrackModel(model)
    -ApplyTransforms()
    -entries_ : vector~PlantEntry~
    -managedModels_ : vector~shared_ptr~Model~~
    -progress_ / targetProgress_ : float
    -totalDuration_ = 2.6
    -waveSpread_ = 0.25
    -isDirty_ : bool
  }
  class PlantEntry {
    +model : shared_ptr~Model~
    +instanceIndex / pivot / waveFactor
    +role : PlantRole
    +useShaderGrow : bool
    +waveOrigin : Vector3
    +invMaxDist : float
  }
  class PlantRole {
    <<enumeration>>
    Trunk
    Bush
    LeafCore
    Canopy
    Hanging
  }
  PalaceStage *-- FoliageGrowController
  FoliageGrowController *-- PlantEntry
  PlantEntry --> PlantRole
  PlantEntry --> Model
```

## 登録方法は2種類
| 関数 | 方式 | 使われ方 |
|---|---|---|
| `RegisterClusteredModel` | 頂点シェーダー方式。`ModelLoader::LoadClusteredModel` で作った `mergedInstances` を持つモデルが対象。`foliagePivots` と `waveOrigin` の最大 XZ 距離から `invMaxDist` を求める | [[PalaceStage]] の植物5モデル |
| `RegisterPlant` | CPU 行列方式。instance ごとに `localMatrix` を計算する | 現状未使用（従来方式のフォールバック） |

## 進行度と描画状態
`Update(dt)`（`dt` は 0〜0.1 秒にクランプ）が `progress_` を `targetProgress_` へ `dt / totalDuration_` ずつ近づけ、変化があったときだけ `ApplyTransforms()` を呼ぶ。

```mermaid
flowchart TD
  T["TriggerToggle: 目標を 0 ⇔ 1 で反転"] --> U["Update: progress_ を目標へ近づける"]
  U --> P{"progress_"}
  P -->|"0.0005 以下"| H["Hidden<br/>allHidden = true / useSkinning = 0<br/>0 ドローコール"]
  P -->|"途中"| A["Animating<br/>useSkinning = 2 + パラメータ書き込み<br/>1モデル 1 ドローコール"]
  P -->|"0.9995 以上"| M["Merged（静止）<br/>useSkinning = 0<br/>1モデル 1 ドローコール"]
```

- 格納（1 → 0）は成長の逆再生。アニメ途中に `TriggerToggle` を呼んでもその位置から折り返す
- `SetProgress` は `progress_` と `targetProgress_` の両方を同じ値にする（Inspector のスライダー用）
- `SetTotalDuration` の下限は 0.05 秒、`SetWaveSpread` は 0〜0.5 にクランプ

## 役割ごとの生え方
`start` は出現を始める進行度、`span` は出現にかける幅。`waveFactor`（起点からの距離 0〜1）× `waveSpread_` だけ `start` が遅れる。

| `PlantRole` | start / span | 動き |
|---|---|---|
| `Trunk` | 0.00 / 0.45 | 地面から上へ伸びる |
| `Bush` | 0.14 / 0.42 | 地面から弾むように出現 |
| `LeafCore` | 0.28 / 0.40 | 樹冠の中心から膨らむ |
| `Canopy` | 0.36 / 0.38 | 樹冠の中心から広がる |
| `Hanging` | 0.48 / 0.32 | 上端から下へ垂れる |

イージング式と SkinningBuffer への詰め方は [[Object3d_VS]] を参照。

## 呼び出し元
- `F` キー → `PalaceStage::ToggleFoliage()` → `TriggerToggle()` → [[GameScene]]
- [[Player]] の Skill1（種まき）→ `PalaceStage::GrowFoliageIfHidden()` → 目標が非表示のときだけ `TriggerToggle()`
- `totalDuration_` / `waveSpread_` は [[GameSceneSerializer]] が保存する。`progress_` は保存対象外

> [!warning] 注意点
> - `start` / `span` とイージング式が **`Object3D.VS.hlsl` と `FoliageGrowController.cpp` の両方**に書かれている。現在見た目に効くのはシェーダー側だけなので、C++ 側だけ変えても反映されない。
> - `RegisterClusteredModel` は共有されている `Model` の `useMergedDraw` / `allHidden` / `skinningData` を直接書き換える。[[ModelLoader]] のキャッシュ経由で同じ植物モデルを別の場所でも使うと、表示状態が連動する。
