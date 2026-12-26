---
tags: [class, camera]
file: Engine/3d/DebugCamera.h / Engine/3d/DebugCamera.cpp
---

# DebugCamera

← [[00_Index]] | 関連: [[GameCameraController]] [[GameScene]] [[LightManager]] [[Input]] [[Matrix4x4]] [[カメラと座標変換]]

自由移動できるデバッグ用カメラ。[[GameCameraController]] が所有し、**TAB** でカメラモードを `Debug` に切り替えたときだけ動く([[GameScene]])。`GetTranslation()` で返すワールド座標は、[[LightManager]] (`LightManger::SetCameraPosition`) を通じて `b2` (`gCamera`) に送られ、**平行光源・点光源・スポットライトの鏡面反射（Phong / Blinn-Phong）計算**に利用される。

```mermaid
classDiagram
  class DebugCamera {
    +Initialize()
    +Update(const Input*)
    +GetViewMatrix() Matrix4x4
    +GetProjectionMatrix() Matrix4x4
    +GetTranslation() / GetRotation() Vector3
    +GetMoveSpeed() / GetFarClip() float
    +SetTranslation(translation) / SetRotation(rotation)
    +SetMoveSpeed(speed) / SetRotateSpeed(speed)
    +SetFarClip(farClip)
    +SetProjection(fovY, aspect, near, far)
    -UpdateViewMatrix()
    -rotation_ : Vector3
    -translation_ : Vector3
    -fovY_ / aspectRatio_ / nearClip_ / farClip_ : float
    -moveSpeed_ / rotateSpeed_ : float
    -viewMatrix_
    -projectionMatrix_
  }
  DebugCamera ..> Input : PushKeyのみ使用
```

## 初期値
| 項目 | 値 |
|---|---|
| 位置 | (0, 0, **-20**) ※ヘッダーの初期値 -50 は Initialize で上書き |
| FOV | 0.45 rad (約25.8°) |
| アスペクト | 1280/720 |
| Near / Far | 0.1 / 5000 |
| `moveSpeed_` | 0.8（1フレームあたり。[[GameCameraController]] が宮殿スケールに合わせて上書き） |
| `rotateSpeed_` | 0.02 rad（1フレームあたり） |

## 操作
| キー | 動作 |
|---|---|
| ↑ / ↓ | X軸回転 (−/+ `rotateSpeed_`) |
| ← / → | Y軸回転 (−/+ `rotateSpeed_`) |
| W / S | 前進 / 後退 (`moveSpeed_`) |
| D / A | 右 / 左 |
| Space / Left Shift | 上 / 下 |

## 更新の流れ
```mermaid
flowchart TD
  A["キー入力 → rotation_ 加算 / move ベクトル作成"] --> B["matRot = Rx × Ry × Rz"]
  B --> C["rotatedMove = TransformNormal(move, matRot)<br/>(カメラ向きに合わせて移動)"]
  C --> D["translation_ += rotatedMove"]
  D --> E["world = matRot × matTrans"]
  E --> F["viewMatrix_ = Inverse(world)"]
```

## `GetTranslation()` の主な利用先
- `GameCameraController::GetActiveCameraPosition()`（`Debug` モード時）→ `GameScene::Draw()` が `LightManger::SetCameraPosition()` と各 `Draw` へ渡す
- `ModelDraw::Draw(model, transform, camera, ...)`（`DebugCamera` を直接受け取るオーバーロード。現状未使用）

> [!warning] Inverse の弱点
> `Y回転が±90°` 付近では回転行列の対角が0になり、[[Matrix4x4]] の `Inverse` がピボット0をスキップして**ビューが壊れる可能性**。回転行列と平行移動を分けて転置+逆平行移動で逆行列を作る方法が安全。
> また `rotation_` は制限なし(上下の回しすぎ防止なし)。
> 移動・回転量は `deltaTime` を掛けていないため、フレームレートに比例して速さが変わる。`Update(nullptr)` は何もせず return する。