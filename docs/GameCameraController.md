---
tags: [class, scene, camera]
file: GameCameraController.h / GameCameraController.cpp
---

# GameCameraController

← [[00_Index]] | 関連: [[GameScene]] [[Player]] [[Camera]] [[DebugCamera]] [[GameSceneSerializer]] [[カメラと座標変換]] [[StageCollision]]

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
    +Update(dt, input, blockInput, allowMouse, player)
    +GetCameraForward() Vector3
    +IsPlayerHidden() bool
    +DrawImGui(palaceTransform, playerFacingYaw)
    +GetMode() GameCameraMode
    +GetModeShortLabel() const char*
    +IsPlayerControlMode() bool
    +GetPlayerCamYaw() float
    +GetViewMatrix() Matrix4x4
    +GetProjectionMatrix() Matrix4x4
    +GetActiveCameraPosition() Vector3
    +SetFarClip(farClip)
    +SetStageCollision(stage)
    -UpdatePlayerFollowCamera(dt, input, blockInput, allowMouse, player)
    -HandleViewInput(dt, input, allowMouse)
    -BeginView(nextView, player)
    -MakeDesiredPose() OrbitPose
    -currentView_ : PlayerViewHint
    -currentPose_ / blendFromPose_ : OrbitPose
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
  - 回転: 矢印キー（`rotSpeed = 1.9`）または右ドラッグ（`Scene` パネル上、または ImGui がマウスを使っていないとき）
  - ズーム: `Q` / `E` キー（`zoomSpeed = 12.0`）またはマウスホイール
  - クランプ: `pitch ∈ [-0.35, 1.25]`、`distance ∈ [3.0, 30.0]`、注視点オフセット `{0, 1.6, 0}`
  - 算出した位置と角度を `camera_.SetTranslate()` / `SetRotate()` / `SetFovY()` で反映。
- **`CycleMode`**: `PlayerFollow` へ入るとき、追従カメラの `yaw` をプレイヤーの向きに合わせる。`pitch`（初期 `0.28`）と `distance`（初期 `10`）は前回の値を維持する。
- **`DrawImGui`**: モード切替ボタン、Far Clip（100〜20000。`SetFarClip` で両カメラへ反映）、宮殿フォーカス。

## PlayerFollow 中の視点切り替え
[[Player]] の `GetViewHint()` に応じて視点を変える。どの視点も「注視点・yaw・pitch・距離・画角」（`OrbitPose`）で表し、一人称は距離 0 として扱う。

| 視点 | 注視点 | 距離 / 画角 | 操作 | 切り替え時間 |
|---|---|---|---|---|
| 三人称 | `playerCamTargetOffset_` | 3〜30 / 0.45 | 回転・ズーム | 0.8 秒 |
| 木の一人称 | 顔 | 0 / 0.85 | 回転のみ（pitch ±1.35） | 1.0 秒 |
| 突進の横視点 | 顔 | 2.6 / 0.45 | なし（進行方向の真横に固定） | 0.45 秒 |

- **急に切り替わらない仕組み**: 切り替えの瞬間に**表示中の視点**を保存し、そこから SmoothStep で補間する。補間の途中で次の視点に変わっても飛ばない。位置はプレイヤーからの相対値で補間するため、突進中も画面から外れない。
- 一人称に入るときは、先に頭へ寄ってから木の外側へ振り向く。
- 突進後の三人称は、突進方向を背後から見る向きで始まる。
- **壁の手前で止まる**: 注視点からカメラへ [[StageCollision]] のレイを飛ばし、建物に当たればその手前（余白 0.25）まで寄せる。縮むときは即座に、離れるときはゆっくり戻す。植物では止まらない。
- 実際の距離（`actualDistance_`）が 0.9 未満の間は `IsPlayerHidden()` が `true` になり、[[GameScene]] がプレイヤーを描かない（頭の内側が映るのを防ぐ）。
- `Tab` で `PlayerFollow` に入った瞬間だけは補間しない。

> [!warning] Release ではマウス操作が効かない
> 右ドラッグ（係数 `0.006`）とホイール（係数 `1.5`）は `ImGuiIO` から読むため `USE_IMGUI` 限定。Release では矢印キーと `Q` / `E` だけが使える。
