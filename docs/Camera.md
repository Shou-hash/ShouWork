---
tags: [class, engine, 3d, camera]
file: Engine/3d/Camera.h / Engine/3d/Camera.cpp
---

# Camera

← [[00_Index]] | 関連: [[DebugCamera]] [[GameCameraController]] [[Matrix4x4]] [[カメラと座標変換]]

エンジン層の汎用透視投影カメラ（`Engine/3d`）。自由移動操作を持つ [[DebugCamera]] と異なり、位置・回転・`LookAt` によるプログラム制御に特化している。

## クラス図
```mermaid
classDiagram
  class Camera {
    +Initialize()
    +Update()
    +LookAt(target)
    +SetTranslate(translate)
    +SetRotate(rotate)
    +SetFovY(fovY)
    +SetAspectRatio(aspectRatio)
    +SetNearClip(nearClip)
    +SetFarClip(farClip)
    +GetTranslate() Vector3
    +GetRotate() Vector3
    +GetWorldMatrix() Matrix4x4
    +GetViewMatrix() Matrix4x4
    +GetProjectionMatrix() Matrix4x4
    +GetViewProjectionMatrix() Matrix4x4
    +GetForward() Vector3
    +GetRight() Vector3
    +GetUp() Vector3
    -MakeRotationMatrix() Matrix4x4
    -transform_ : Transform
    -fovY_ / aspectRatio_ / nearClip_ / farClip_ : float
    -worldMatrix_ / viewMatrix_ / projectionMatrix_ / viewProjectionMatrix_ : Matrix4x4
  }
```

## 既定値と計算式
- 初期位置 `{0, 0, -20}`、初期回転 `{0, 0, 0}`、`fovY = 0.45`、`aspectRatio = 1280/720`、`nearClip = 0.1`、`farClip = 100.0`
- 回転合成順: `Rx × Ry × Rz`
- `worldMatrix_ = matRot × matTrans` → `viewMatrix_ = Inverse(worldMatrix_)` → `viewProjectionMatrix_ = viewMatrix_ × projectionMatrix_`
- **`LookAt(target)`**: ターゲット方向から `rotate.y = atan2(dir.x, dir.z)`、`rotate.x = atan2(-dir.y, horizLen)`、`rotate.z = 0` を算出し、`Update()` を即座に呼ぶ。
- **`GetForward` / `GetRight` / `GetUp`**: それぞれ `(0,0,1)` / `(1,0,0)` / `(0,1,0)` を `TransformNormal(..., MakeRotationMatrix())` でワールド空間へ変換。