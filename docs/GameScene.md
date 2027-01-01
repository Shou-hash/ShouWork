---
tags: [class, scene, editor, foliage]
file: GameScene.h / GameScene.cpp
---

# GameScene

← [[00_Index]] | 関連: [[PalaceStage]] [[Player]] [[Boss]] [[FoliageGrowController]] [[GameCameraController]] [[SceneLighting]] [[ExtraModelManager]] [[GameSceneEditorUI]] [[GameSceneSerializer]] [[SceneModelUtils]] [[SceneManager]] [[LightManager]] [[SceneEnvironment]] [[StageCollision]] [[描画フロー]] [[フレームループ]] [[CinematicDirector]] [[PlayerSkillEffects]] [[ScreenEffect]]

**`ForestCanal_Palace_v2`＋植物成長アニメーション＋`Player`（8種GLBアニメ）＋`Boss`（2形態）** を扱うエディタ付きメインシーン（`BaseScene` 継承・アプリ層）。
肥大化していた責務を **6つの専門クラス＋1ユーティリティ** に分離し、`GameScene` 本体は「ライフサイクル管理・入力ルーティング・各クラス間の連携（オーケストレーション）」のみに集約されている。

## クラス図（責務分離後）
```mermaid
classDiagram
  BaseScene <|-- GameScene
  class GameScene {
    +Initialize() override
    +Finalize() override
    +Update() override
    +Draw() override
    +OnDrawFileMenu() override
    +OnDrawWindowMenu() override
    +OnDrawEditorPanels() override
    +SaveGameData(filePath)
    +LoadGameData(filePath)
    -BuildEditorContext() EditorContext
    -HandleSceneShortcuts(blockGameKeyboard)
    -lighting_ : SceneLighting
    -cameraController_ : GameCameraController
    -palace_ : PalaceStage
    -player_ : Player
    -FollowPalacePlacement()
    -UpdateLeafClearing(dt)
    -UpdateScreenEffect()
    -boss_ : Boss
    -director_ : CinematicDirector
    -skillEffects_ : PlayerSkillEffects
    -extraModels_ : ExtraModelManager
    -editorUI_ : GameSceneEditorUI
    -soundData_ : Sound::SoundData
  }
  GameScene *-- SceneLighting
  GameScene *-- GameCameraController
  GameScene *-- PalaceStage
  GameScene *-- Player
  GameScene *-- Boss
  GameScene *-- CinematicDirector
  GameScene *-- PlayerSkillEffects
  GameScene *-- ExtraModelManager
  GameScene *-- GameSceneEditorUI
  GameScene ..> GameSceneSerializer : Save / Load
  GameScene ..> SceneModelUtils : UpdateModelUV
```

## 責務分離マップ
| クラス / ファイル | 担当責務 |
|---|---|
| [[SceneLighting]] | 平行光源 (`DirectionalLight`) と 1×1 白テクスチャ（SRV 確保・解放含む） |
| [[GameCameraController]] | `Camera` / `DebugCamera`・3モード切替・オービット追従・宮殿フォーカス・カメラImGui |
| [[PalaceStage]] | 宮殿 Static・植物5モデル・水面時間 (`waterTime_`)・[[FoliageGrowController]]・木ターゲット収集・当たり判定 ([[StageCollision]]) |
| [[Player]] | プレイヤー8種GLBアニメ・移動/スキル制御・Skill1コールバック・プレイヤーImGui |
| [[Boss]] | ボスの行動・攻撃判定・演出の指示・ボスImGui |
| [[CinematicDirector]] | ボスの大技の演出カメラ・プレイヤーの無敵・命中のスロー |
| [[PlayerSkillEffects]] | プレイヤーの技の粒・光・水面への影響 |
| [[ExtraModelManager]] | D&D 追加モデル管理・アニメ/UV/WVP更新・描画・Inspector |
| [[GameSceneEditorUI]] | Toolbar / Hierarchy / Inspector / Content Browser / Console 描画と選択管理 |
| [[GameSceneSerializer]] | `save_data.json` のセーブ＆ロード |
| [[SceneModelUtils]] | 逆転置行列 (`MakeInverseTranspose`)・UVキャッシュ更新 (`UpdateModelUV`) |

## キー操作 (`HandleSceneShortcuts`)
キーボードブロック判定は `BaseScene::IsGameKeyboardBlocked()` へ統一済み。

| キー | 動作 |
|---|---|
| `F` | `palace_.ToggleFoliage()`（植物の成長・格納トグル） |
| `Tab` | `cameraController_.CycleMode(player_.GetFacingYaw())`（`Locked → Debug → PlayerFollow` 循環） |
| `B` | ボス戦を最初からやり直す（プレイヤーも全回復し、開始位置へ戻る） |
| `Ctrl+S` / `Ctrl+L` | `SaveGameData()` / `LoadGameData()`（`save_data.json`） |
| `ESC` | `SceneManager::GetInstance()->ChangeScene("TITLE")` |

## 各関数の流れ
- **`Initialize`**:
  1. `Resources/fanfare.wav` を読込・再生
  2. `editorUI_.Initialize("Resources")`、`cameraController_.Initialize(palace_.GetTransform())`
  3. `lighting_.Initialize(device, ctx_.srvManager)` → `ModelLoader::Initialize`（白テクスチャ渡し）→ `ModelDraw::Initialize`（平行光源リソース渡し）
  4. `palace_.Initialize("Resources/ForestCanal_Palace_v2/")`
  5. `player_.Initialize("Resources/Characters_v2/Player/")`、初期位置 `{0, 0, -15}` 設定、**Skill1（種を植える）コールバックに `palace_.GrowFoliageIfHidden()` と `boss_.RestoreForest()`（砂漠から森を取り戻す）を登録**
  6. 当たり判定 `palace_.GetCollision()` を `player_` へ、`palace_` を `cameraController_` へ渡す。`boss_.Initialize("Resources/Characters_v2/Boss/")` を呼び、ボスの体もカメラの障害物として登録する
  7. [[SceneEnvironment]] を有効にし、水に触れたコールバックへ `AddRipple`（常に）と `AddSplash`（強さ 0.3 以上）を登録。ポストプロセスの `gamma` を 2.0 にする
- **`Update`**:
  1. `IsGameKeyboardBlocked()` 取得 → `HandleSceneShortcuts()`
  2. `dt = Time::GetDeltaTime()`
  3. `PlayerFollow` モードかつ非ブロック時のみ `ctx_.input` を渡して `player_.Update(dt, ..., cameraController_.GetPlayerCamYaw(), cameraController_.GetCameraForward(), palace_.CollectTreeTargets())`
     - `dt` には命中時のスロー（`director_.GetTimeScale()`）を掛ける。ボスの演出中は入力を渡さない
     - その前に `FollowPalacePlacement()` が宮殿の倍率を渡し、配置が変わっていればプレイヤーを同じ場所へ移す
     - 初めて `PlayerFollow` になったとき、ボスの登場から戦いを始める
  4. プレイヤーの技の間は `isBossPaused` にして、エフェクトと衝撃波・砂嵐も止める → `boss_.Update(...)` → `skillEffects_.Update` → `EffectRenderer::Update` → `director_.Update` → 照準の対象を `cameraController_` へ渡す
  5. `cameraController_.Update()` → `player_.SetDashTarget`（定まった狙い）→ `UpdateScreenEffect()`（照準・黒帯・速度線の値）→ `lighting_.Update()` → `palace_.Update(dt)` → `UpdateLeafClearing(dt)`（視界を塞ぐ葉を消す範囲を [[SceneEnvironment]] へ設定）→ `SceneEnvironment::Update(dt, 平行光源)` → `SceneModelUtils::UpdateModelUV(player_.GetBaseModel())` → `extraModels_.Update()`
- **`Draw`**:
  1. `LightManger::GetInstance()->SetCameraPosition(activeCameraPos)`
  2. 影: `SetCamera` → 変化したときだけ `BeginStaticShadowPass` → `palace_.Draw()` → `EndStaticShadowPass`、毎フレーム `BeginShadowPass` → `player_.Draw()`・`boss_.Draw()` → `EndShadowPass`、続けて `DrawSky`（背景）
  3. `ModelDraw::PreDraw()` → `boss_.Draw()`（水中の体が透けるよう水面より先）→ `palace_.Draw()` → `player_.Draw()`（一人称視点の間は省略）→ `extraModels_.Draw()` → `ModelDraw::PostDraw()`
  4. `DrawAtmosphere`（霧と光の筋）→ `DrawSplashes`（水しぶき）→ `EffectRenderer::Draw`（技のエフェクト → [[EffectRenderer]]）→ `ScreenEffect::Draw`（照準・黒帯 → [[ScreenEffect]]）。2 と 4 は [[SceneEnvironment]] が有効なときだけ
- **`Finalize`**: `ctx_.sound->SoundUnload(&soundData_)` → `boss_.Finalize()` → `SceneEnvironment` を無効化・`gamma` を 1.0 に戻す → `extraModels_.Clear()` → `lighting_.Finalize()`（白テクスチャ SRV 解放）
- **エディタフック**: `OnDrawFileMenu` / `OnDrawWindowMenu` / `OnDrawEditorPanels` は `BuildEditorContext()` で参照束を作り [[GameSceneEditorUI]] へ委譲。

> [!warning] 注意点
> - ショートカットはカメラモードに関係なく有効。`Ctrl+S` の `S` は後退キーと同じなので、Debug / PlayerFollow モードでは保存と同時に少し後退する。
> - `SoundUnload` は再生中のボイスを止めない。`fanfare.wav` の再生中に `ESC` で抜けると、解放済みの音声データを参照する恐れがある → [[Sound]]
> - `Finalize` 自身は `WaitForGPU()` を呼ばず、[[SceneManager]] が先に待つことを前提にしている。
