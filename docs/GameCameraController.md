---
tags: [class, scene, camera]
file: GameCameraController.h / GameCameraController.cpp
---

# GameCameraController

← [[00_Index]] | 関連: [[GameScene]] [[Player]] [[Camera]] [[DebugCamera]] [[GameSceneSerializer]] [[カメラと座標変換]] [[PalaceStage]] [[StageCollision]] [[Boss]] [[CinematicDirector]] [[ScreenEffect]]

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
    +SetStage(stage)
    +SetMovingObstacle(raycast)
    +AddShake(strength)
    +SetWideView(amount)
    +SetStageScale(scale)
    +PlayCinematic(view, shotId, blend) / EndCinematic(blend)
    +IsCinematic() bool
    +AddFovKick(amount)
    +SetAimTargets(targets, range)
    +GetAim() AimState
    +GetFocusPosition() Vector3
    -UpdatePlayerFollowCamera(dt, input, blockInput, allowMouse, player)
    -HandleViewInput(dt, input, allowMouse)
    -BeginView(nextView, player)
    -MakeDesiredPose(player) OrbitPose
    -UpdateCinematicView(dt) CameraState
    -ChooseCinematicAngle()
    -ApplyCamera(dt, desired)
    -UpdateAimAssist(dt, eye)
    -ComputeFreeDistance(target, yaw, pitch, distance) float
    -ChooseDashSide(player) float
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
| 突進の横視点 | 顔 | 2.6 / 0.45〜0.61 | なし（進行方向の真横。左右は空いている側を自動で選ぶ） | 0.45 秒 |
| Skill1 | 腰 → 頭上 | 3.6 → 2.7 → 8.5 / 0.60〜0.85 | なし（正面から回り込みながら引き、広がる森を見せる） | 0.5 秒 |
| Skill2 の移動 | 顔 | 2.9〜3.8 / 0.58〜1.0 | なし（背後の低い位置。飛ぶ間だけ画角を広げる） | 0.3 秒 |

狙いを定めた突進では、部位へ近づくにつれて引き、プレイヤーとぶつかる先を一緒に映す。命中後は 1.2 秒かけて三人称へ戻す。三人称の距離の上限は、宮殿の倍率に合わせて広がる。

- **急に切り替わらない仕組み**: 切り替えの瞬間に**表示中の視点**を保存し、そこから SmoothStep で補間する。補間の途中で次の視点に変わっても飛ばない。位置はプレイヤーからの相対値で補間するため、突進中も画面から外れない。
- 一人称に入るときは、先に頭へ寄ってから木の外側へ振り向く。
- 突進後の三人称は、突進方向を背後から見る向きで始まる。
- **建物・木を突き抜けない**: 注視点からカメラへ中央・上下左右の5本のレイを飛ばし（`ComputeFreeDistance`）、[[PalaceStage]] の `RaycastCameraObstacle` が建物か幹・枝に当たれば、その手前（余白 0.25）まで寄せる。
  - 当たる距離までは即座に縮め、障害物が無くなればゆっくり元の距離へ戻す。
  - 0.2秒先の位置と向きでも調べ、柱や木の陰に入る前からなめらかに寄り始める。
  - 注視点が天井より上に出る場合は、天井の手前まで下げる。
  - 葉では止まらない。小刻みに距離が変わるのを避けるため、代わりに視界を塞ぐ葉を消す → [[SceneEnvironment]]
- **突進の横視点の左右**: `ChooseDashSide` が突進の道筋の3か所（0・4・8m先）で左右の空きを比べて決める。
- カメラと顔の距離が 0.9 未満の間は `IsPlayerHidden()` が `true` になり、[[GameScene]] がプレイヤーを描かない（頭の内側が映るのを防ぐ）。
- `Tab` で `PlayerFollow` に入った瞬間だけは補間しない。

## 演出カメラ
[[CinematicDirector]] が毎フレーム `PlayCinematic` で構図（`CinematicView`: 注視点・角度・収める半径・画角）を渡す。建物を避ける調整はカメラ側で行う。
```mermaid
flowchart TD
  A["shotId が変わった"] --> B["ChooseCinematicAngle<br/>向き12 × 見下ろし3 × 距離4 の候補から、<br/>頭・足・左右の手が遮られない位置を選ぶ"]
  B --> C["UpdateCinematicView<br/>壁の手前まで寄り、足りない分は画角を広げて全身を収める（最大 1.5）"]
  C --> D{"前の視点からの道は空いている？"}
  D -->|Yes| E["blend 秒で移る"]
  D -->|"上へ 1.5 / 3.5 / 6.0 持ち上げれば空く"| E
  D -->|No| F["その場で切り替える（カット）"]
```
- 移動の途中も毎フレーム調べ、道が塞がったらカットに変える。
- 演出中も追従カメラの計算は続けるので、`EndCinematic` でそのまま戻れる。

## 照準の吸い付き
木の一人称の間、[[GameScene]] が渡す部位（ボスの頭・胸）へ向きを寄せる（`UpdateAimAssist`）。
- 部位の見かけの大きさに応じた角度（約9〜24度）まで近づくと引き寄せ始め、近いほど強い。頭を少し優先する。
- 離れる向きに操作している間は弱めるので、別の部位へ向け直せる。
- 建物に隠れた部位と、突進が届かない部位には吸い付かない。
- 定まった度合いが `AimState::lock`（0〜1）。0.5 を超えると次の突進がその部位へ飛ぶ。マークは [[ScreenEffect]] が描く。

## ボス戦用の機能
- **広い視野** `SetWideView`: ボスに近いほど三人称の画角を 0.45 から 0.90（`wideFovY_`）へゆっくり広げ、全身が見えるようにする。
- **揺れ** `AddShake`: 衝撃で画面を揺らす。位置は動かさず向きだけを揺らすので、壁にめり込まない。
- **ボスの体も障害物** `SetMovingObstacle`: 建物と同じように、体の手前でカメラが止まる。

> [!warning] Release ではマウス操作が効かない
> 右ドラッグ（係数 `0.006`）とホイール（係数 `1.5`）は `ImGuiIO` から読むため `USE_IMGUI` 限定。Release では矢印キーと `Q` / `E` だけが使える。
