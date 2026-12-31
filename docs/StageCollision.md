---
tags: [class, stage, collision]
file: StageCollision.h / StageCollision.cpp
---

# StageCollision

← [[00_Index]] | 関連: [[PalaceStage]] [[Player]] [[GameCameraController]] [[GameScene]]

モデルの三角形から作る当たり判定（アプリ層）。[[PalaceStage]] が**宮殿用**と**木の幹・枝用**の2つを所有し、[[Player]]（移動）と [[GameCameraController]]（手前で止める）が使う。汎用の判定関数を集めた [[Collision]] とは別物。

```mermaid
classDiagram
  class StageCollision {
    +Build(instances, world)
    +IsReady() bool
    +FindFloor(x, z, fromY) StageFloor
    +MoveBody(feet, delta, radius, height, stepHeight) Vector3
    +Raycast(from, to, outT) bool
    -triangles_ : vector~Triangle~
    -cellStart_ / cellTriangles_ : vector~uint32_t~
    -waterMin_ / waterMax_ : Vector3
  }
  class StageFloor {
    hit : bool
    y : float
    isWater : bool
  }
  PalaceStage *-- StageCollision
  Player ..> StageCollision
  GameCameraController ..> PalaceStage : RaycastCameraObstacle
  StageCollision ..> StageFloor
```

## 関数
| 関数 | 内容 |
|---|---|
| `Build` | `RenderMeshInstance` の配列から頂点を読み、XZ 平面の1m格子に三角形を振り分ける。`M_Water` は三角形ではなく「歩ける水面の矩形」として登録する |
| `FindFloor` | 真下にある一番高い床（水面を含む）を返す |
| `MoveBody` | 移動量を小分けにして進める。壁に沿って滑り、`stepHeight` より低い段差は登る。**床の無い場所へは出ない** |
| `Raycast` | 2点の間で最初に当たる位置の割合を返す |

> [!note] 対象
> | | 宮殿本体 | 木の幹・枝（`treeBark_`） | 葉・茂み | 追加モデル |
> |---|---|---|---|---|
> | プレイヤー | ○ | すり抜ける | すり抜ける | すり抜ける |
> | 追従カメラ | ○ | ○（植物が育っている間） | すり抜ける（視界を塞ぐ葉は消える → [[SceneEnvironment]]） | すり抜ける |

> [!note] 作り直し
> [[PalaceStage]] の Transform が変わると、動かし終わった時点で `Build` をやり直す。
