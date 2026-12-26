---
tags: [class, scene, camera]
file: GameCameraController.h / GameCameraController.cpp
---

# GameCameraController

← [[00_Index]] | 関連: [[GameScene]] [[Player]] [[Camera]] [[DebugCamera]] [[GameSceneSerializer]] [[カメラと座標変換]]

[[GameScene]] のカメラ制御を担当するクラス（アプリ層）。[[Camera]] と [[DebugCamera]] を内包し、**`Tab` キーで 3 つのカメラモードを循環切替**する。

## カメラモード (`GameCameraMode`)
| 値 | モード | 挙動 | プレイヤー操作 |
|---|---|---|---|
| `0` | `Locked`（初期） | `camera_` 固定（移動不可） | OFF |
| `1` | `Debug` | `debugCamera_` による自由移動（切替時に `camera_` の位置・回転を同期） | OFF |
| `2` | `PlayerFollow` | `camera_` がプレイヤーをオービット追従（視点回転＆距離変更のみ） | **ON** |

## クラス図
```mermaid
classDiagram
  class GameCameraController {
    +Initialize(palaceTransform)
    +ResetToPalace(palaceTransform)
    +CycleMode(playerFacingYaw)
    +Update(dt, input, blockInput, playerPosition)
    +DrawImGui(palaceTransform, playerFacingYaw)
    +GetMode() GameCameraMode
    +GetModeShortLabel() const char*
    +IsPlayerControlMode() bool
    +GetPlayerCamYaw() float
    +GetViewMatrix() Matrix4x4
    +GetProjectionMatrix() Matrix4x4
    +GetActiveCameraPosition() Vector3
    +SetFarClip(farClip)
    -UpdatePlayerFollowCamera(dt, input, blockInput, playerPosition)
    -camera_ : Camera
    -debugCamera_ : DebugCamera
    -mode_ : GameCameraMode
    -playerCamYaw_ / playerCamPitch_ / playerCamDistance_ : float
    -playerCamTargetOffset_ : Vector3
    -viewMatrix_ / projectionMatrix_ : Matrix4x4
  }
  GameCameraController *-- Camera
  GameCameraController *-- DebugCamera
```

## 主な仕様
- **`ResetToPalace`**: `palaceTransform` の最大スケール `refScale`（下限 `0.01f`）を基準に、注視点 `translate + (0, 200 * refScale, 0)`・距離 `1100 * refScale`・高さ `+40 * refScale` に両カメラを配置。`farClip = 5000.0f`、`debugCamera` の `moveSpeed = max(0.2f, 16.0f * refScale)`。
- **`UpdatePlayerFollowCamera`**:
  - 回転: 矢印キー（`rotSpeed = 1.9`）または右ドラッグ（`!io.WantCaptureMouse` 時）
  - ズーム: `Q` / `E` キー（`zoomSpeed = 12.0`）またはマウスホイール
  - クランプ: `pitch ∈ [-0.35, 1.25]`、`distance ∈ [3.0, 30.0]`、注視点オフセット `{0, 1.6, 0}`
  - 算出した位置を `camera_.SetTranslate()` → `camera_.LookAt(target)` で反映。
- **`CycleMode`**: `PlayerFollow` へ入るとき、追従カメラの `yaw` をプレイヤーの向きに合わせる。`pitch`（初期 `0.28`）と `distance`（初期 `10`）は前回の値を維持する。
- **`DrawImGui`**: モード切替ボタン、Far Clip（100〜20000。`SetFarClip` で両カメラへ反映）、宮殿フォーカス。

> [!warning] Release ではマウス操作が効かない
> 右ドラッグ（係数 `0.006`）とホイール（係数 `1.5`）は `ImGuiIO` から読むため `USE_IMGUI` 限定。Release では矢印キーと `Q` / `E` だけが使える。
