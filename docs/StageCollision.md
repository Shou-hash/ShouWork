---
tags: [class, stage, collision]
file: StageCollision.h / StageCollision.cpp
---

# StageCollision

← [[00_Index]] | 関連: [[PalaceStage]] [[Player]] [[GameCameraController]] [[GameScene]]

宮殿モデルの三角形から作る当たり判定（アプリ層）。[[PalaceStage]] が所有し、[[Player]]（移動）と [[GameCameraController]]（壁の手前で止める）が参照する。汎用の判定関数を集めた [[Collision]] とは別物。

```mermaid
classDiagram
  class StageCollision {
    +Build(model, world)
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
  GameCameraController ..> StageCollision
  StageCollision ..> StageFloor
```

## 関数
| 関数 | 内容 |
|---|---|
| `Build` | 頂点バッファを読み、XZ 平面の1m格子に三角形を振り分ける。`M_Water` は三角形ではなく「歩ける水面の矩形」として登録する |
| `FindFloor` | 真下にある一番高い床（水面を含む）を返す |
| `MoveBody` | 移動量を小分けにして進める。壁に沿って滑り、`stepHeight` より低い段差は登る。**床の無い場所へは出ない** |
| `Raycast` | 2点の間で最初に当たる位置の割合を返す |

> [!note] 対象
> 判定があるのは宮殿本体 `palaceStatic_` だけ。植物（木・茂み）と [[ExtraModelManager]] の追加モデルはすり抜ける。

> [!note] 作り直し
> [[PalaceStage]] の Transform が変わると、動かし終わった時点で `Build` をやり直す。
