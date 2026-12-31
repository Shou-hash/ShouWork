---
tags: [class, scene, player, animation]
file: Player.h / Player.cpp
---

# Player

← [[00_Index]] | 関連: [[GameScene]] [[GameCameraController]] [[PalaceStage]] [[FoliageGrowController]] [[ModelLoader]] [[ModelDraw]] [[Input]] [[StageCollision]] [[SceneEnvironment]]

浮遊する精霊プレイヤーの移動・スキル・アニメーション補間を担当するクラス（アプリ層）。[[GameScene]] が値として所有する。8種類の GLB からクリップを取り出し、クロスフェードした姿勢を自分で SkinningBuffer に書き込む。

## クラス図
```mermaid
classDiagram
  class Player {
    +Initialize(playerDir)
    +Update(dt, input, cameraYaw, cameraForward, treeTargets)
    +Draw(view, projection, cameraPosition)
    +DrawImGui()
    +TriggerSkill1PlantSeeds()
    +TriggerSkill2VineGrapple(treeTargets)
    +TriggerTreeClingTest()
    +TriggerVictory() / TriggerDefeat() / ResetToIdle()
    +SetOnPlantSeedsCallback(cb)
    +SetStageCollision(stage)
    +SetOnWaterContactCallback(cb)
    +GetTransform() / SetTransform(t)
    +GetPosition() / GetFacingYaw()
    +GetState() / GetStateName()
    +GetViewHint() PlayerViewHint
    +GetFacePosition() Vector3
    +GetTreeOutwardYaw() float
    +IsUsingTreeSkill() bool
    +SetVineBoneName(name) 他 調整用 Setter
    +GetBaseModel() shared_ptr~Model~
    -HandleInputAndMovement(...)
    -UpdateSkill1(dt) / UpdateSkill2(dt) / UpdateTreeCling(...)
    -StartCameraDash() / UpdateCameraDash(dt)
    -UpdatePhysicsAndTransform(dt)
    -MoveWithCollision(delta, dt)
    -UpdateFloor(...) / UpdateWaterContact(...)
    -TransitionTo(next, blendDuration, forceRestart)
    -EvaluateClipPose(state, time, outPose)
    -UpdateSkeletonBlend(dt)
    -ApplyProceduralBoneOverrides(pose)
    -UploadPoseToSkinningBuffer(pose)
    -FindBestTreeTarget(treeTargets, outTarget) bool
    -baseModel_ : shared_ptr~Model~
    -clips_ : array~AnimClipEntry, 8~
    -state_ : PlayerAnimState
    -grapplePhase_ : GrapplePhase
    -onPlantSeedsCallback_ : function
  }
  GameScene *-- Player
  Player --> Model
  Player ..> Input
```

## アニメーション状態 (`PlayerAnimState`)
`Resources/Characters_v2/Player/` から読む。ベースモデル（メッシュと骨）は `Player_Idle.glb`、無ければ `Player.glb`。各ファイルの `animations[0]` を使う。

| 状態 | ファイル | ループ |
|---|---|---|
| `Idle` | `Player_Idle.glb`（ベースモデル） | ○ |
| `MoveFloat` | `Player_Move_Float.glb` | ○ |
| `Jump` | `Player_Jump.glb` | ― |
| `Skill1_PlantSeeds` | `Player_Skill1_PlantSeeds.glb` | ― |
| `Skill2_VineGrapple` | `Player_Skill2_VineGrapple.glb` | ― |
| `TreeClingIdle` | `Player_TreeCling_Idle.glb` | ○ |
| `Victory` | `Player_Victory.glb` | ― |
| `Defeat` | `Player_Defeat.glb` | ― |

クリップが読めなかった状態は `Idle` のクリップで代用する。

## 操作
カメラが `PlayerFollow` モードで、UI がキーボードを使っていないときだけ有効（それ以外は [[GameScene]] が `input = nullptr` を渡し、アニメーションだけ進む）。

| キー | 動作 |
|---|---|
| `W` `A` `S` `D` | カメラの向きを基準に移動（木に掴まっているときは、押し直すと離れる） |
| `Space` | ジャンプ（木に掴まっているときは木を蹴って跳ぶ） |
| `1` | Skill1 種まき（木に掴まっている間と Skill2 中は使えない） |
| `2` | Skill2 つる移動。**木に掴まっている間はカメラの向いている方向へ突進** |
| `3` | その場で木掴まり（確認用） |
| `4` / `5` | Victory / Defeat |
| `R` | `Idle` に戻し、地面の高さへ戻す |

## 毎フレームの流れ
```mermaid
flowchart TD
  A["dt を 0〜0.05 秒にクランプ"] --> B["トリガーキー（R / 1〜5）"]
  B --> C{"state_"}
  C -->|"Idle / MoveFloat / Jump"| D["HandleInputAndMovement<br/>→ UpdatePhysicsAndTransform"]
  C -->|Skill1| E["UpdateSkill1<br/>→ UpdatePhysicsAndTransform"]
  C -->|Skill2| F["UpdateSkill2"]
  C -->|TreeClingIdle| G["UpdateTreeCling"]
  C -->|"Victory / Defeat"| H["水平速度を減衰<br/>→ UpdatePhysicsAndTransform"]
  D --> Z["UpdateSkeletonBlend"]
  E --> Z
  F --> Z
  G --> Z
  H --> Z
```

## スキル
- **Skill1（種まき）**: クリップの 45% の時点で `onPlantSeedsCallback_` を1回呼び、終わると `Idle` に戻る。[[GameScene]] がここに `palace_.GrowFoliageIfHidden()` を登録し、植物を成長させる → [[FoliageGrowController]]
- **Skill2（つる移動）**: `FindBestTreeTarget` が、距離 2〜65・前方（内積 0.35 以上）の木から `内積 × 100 − 距離` が最大のものを選ぶ。建物で遮られた木、足場の無い所の木、`playAreaTop_` より高い木は選ばない。**植物が育っていないとき、届く木が無いときは発動しない**
  1. `ExtendVine`: 0.25 秒かけて枝ボーンを伸ばす（最大 8 倍）
  2. `PullToTree`: 速度 38 で目標へ引き寄せる
  3. 到達すると `TreeClingIdle` へ
- **木からの突進（`GrapplePhase::CameraDash`）**: 木に掴まっている間に Skill2 を使うと、枝を伸ばさずカメラの正面へ突進する。0.15 秒で速度 16（`dashSpeed_`）まで加速し、0.85 秒（`dashDuration_`）直進した後は減速しながら落下する。着地するまでこの状態が続き、着地で `MoveFloat` に移る。壁に正面からぶつかると直進をやめて落下する。
- 木の座標は `PalaceStage::CollectTreeTargets()` が渡す。
- 伸ばすボーンは名前に `vine` / `branch` / `tendril` / `twig` / `shoot` / `sprout` / `leaf` / `head` を含むものをこの優先順で自動検出する。`SetVineBoneName` で変更できる。

## 建物との当たり判定と水面
[[StageCollision]] を使い、体を半径 0.28・高さ 1.05 の円柱として動かす（`MoveWithCollision`）。0.45 までの段差は登れる。
- 床の無い場所へは出られない。足元の高さは `playAreaTop_`（12）が上限で、屋根に登って外へ出ることもできない。
- 床の高さは `UpdateFloor` が毎フレーム求める。水面では浮遊を小さくし、足が水に触れて見えるようにする。
- 水に触れると `onWaterContactCallback_(位置, 速度, 強さ)` を呼ぶ。強さは踏み込み・着水 0.7〜1.6、歩行 0.3〜0.6、静止 0.15。[[GameScene]] が波紋と水しぶきに変える → [[SceneEnvironment]]

## カメラへ伝える視点 (`PlayerViewHint`)
| 値 | 条件 | 視点 |
|---|---|---|
| `ThirdPerson` | 下記以外 | 通常の三人称 |
| `TreeFirstPerson` | `TreeClingIdle` | 木の上の一人称 |
| `DashSide` | `CameraDash` 中（着地まで） | 真横から顔に寄る |

視点の動かし方は [[GameCameraController]] が担当する。顔の位置 `GetFacePosition()` は `head` ボーンから求める。

## クロスフェード
`TransitionTo` は、ブレンド途中も含めて**今表示している姿勢**を `prevBlendPose_` に保存してから状態を切り替える。`UpdateSkeletonBlend` がそこから新しいクリップへ SmoothStep で補間するため、途中で切り替えても姿勢が飛ばない。最後に `UploadPoseToSkinningBuffer` が `inverseBindPose × skeletonSpace` と逆転置行列を書き、`useSkinning = 1` にする。

## 主な既定値
| 項目 | 値 |
|---|---|
| 移動速度 / 加速 / 旋回 | 9 / 14 / 12 |
| ジャンプ初速 / 重力 | 10.5 / 26 |
| 浮遊の高さ / 揺れ幅 / 揺れの速さ | 0.35 / 0.14 / 2.6 |

> [!warning] 注意点
> - **当たり判定は宮殿本体だけ**で、木や茂みはすり抜ける（追従カメラは幹・枝でも止まる）→ [[StageCollision]]
> - Skill2 の間（`IsUsingTreeSkill()`）は、[[GameScene]] が周りの葉を消して視界を空ける → [[SceneEnvironment]]
> - **クリップ用 GLB もメモリに残る**: コメントには「メッシュ二重常駐を避ける」とあるが、[[ModelLoader]] のキャッシュが強参照なので、7ファイル分のメッシュも `ModelLoader::Finalize()` まで解放されない。
> - 読み込めたクリップ数に関係なく、ログには `8 animation states` と出る。
> - Inspector の Rotation は、更新のたびに `facingYaw_` などから計算した値で上書きされる。
