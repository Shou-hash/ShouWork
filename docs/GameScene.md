---
tags: [class, scene, editor, foliage]
file: GameScene.h / GameScene.cpp
---

# GameScene

← [[00_Index]] | 関連: [[PalaceStage]] [[Player]] [[FoliageGrowController]] [[GameCameraController]] [[SceneLighting]] [[ExtraModelManager]] [[GameSceneEditorUI]] [[GameSceneSerializer]] [[SceneModelUtils]] [[SceneManager]] [[LightManager]] [[描画フロー]] [[フレームループ]]

**`ForestCanal_Palace_v2`＋植物成長アニメーション＋`Player`（8種GLBアニメ）** を扱うエディタ付きメインシーン（`BaseScene` 継承・アプリ層）。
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
    -extraModels_ : ExtraModelManager
    -editorUI_ : GameSceneEditorUI
    -soundData_ : Sound::SoundData
  }
  GameScene *-- SceneLighting
  GameScene *-- GameCameraController
  GameScene *-- PalaceStage
  GameScene *-- Player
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
| [[PalaceStage]] | 宮殿 Static・植物5モデル・水面時間 (`waterTime_`)・[[FoliageGrowController]]・木ターゲット収集 |
| [[Player]] | プレイヤー8種GLBアニメ・移動/スキル制御・Skill1コールバック・プレイヤーImGui |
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
| `Ctrl+S` / `Ctrl+L` | `SaveGameData()` / `LoadGameData()`（`save_data.json`） |
| `ESC` | `SceneManager::GetInstance()->ChangeScene("TITLE")` |

## 各関数の流れ
- **`Initialize`**:
  1. `Resources/fanfare.wav` を読込・再生
  2. `editorUI_.Initialize("Resources")`、`cameraController_.Initialize(palace_.GetTransform())`
  3. `lighting_.Initialize(device, ctx_.srvManager)` → `ModelLoader::Initialize`（白テクスチャ渡し）→ `ModelDraw::Initialize`（平行光源リソース渡し）
  4. `palace_.Initialize("Resources/ForestCanal_Palace_v2/")`
  5. `player_.Initialize("Resources/Characters_v2/Player/")`、初期位置 `{0, 0, -15}` 設定、**Skill1（種を植える）コールバックに `palace_.GrowFoliageIfHidden()` を登録**
- **`Update`**:
  1. `IsGameKeyboardBlocked()` 取得 → `HandleSceneShortcuts()`
  2. `dt = Time::GetDeltaTime()`
  3. `PlayerFollow` モードかつ非ブロック時のみ `ctx_.input` を渡して `player_.Update(dt, ..., cameraController_.GetPlayerCamYaw(), palace_.CollectTreeTargets())`
  4. `cameraController_.Update()` → `lighting_.Update()` → `palace_.Update(dt)` → `SceneModelUtils::UpdateModelUV(player_.GetBaseModel())` → `extraModels_.Update()`
- **`Draw`**:
  1. `LightManger::GetInstance()->SetCameraPosition(activeCameraPos)`
  2. `ModelDraw::PreDraw()` → `palace_.Draw()` → `player_.Draw()` → `extraModels_.Draw()` → `ModelDraw::PostDraw()`
- **`Finalize`**: `ctx_.sound->SoundUnload(&soundData_)` → `extraModels_.Clear()` → `lighting_.Finalize()`（白テクスチャ SRV 解放）
- **エディタフック**: `OnDrawFileMenu` / `OnDrawWindowMenu` / `OnDrawEditorPanels` は `BuildEditorContext()` で参照束を作り [[GameSceneEditorUI]] へ委譲。

> [!warning] 注意点
> - ショートカットはカメラモードに関係なく有効。`Ctrl+S` の `S` は後退キーと同じなので、Debug / PlayerFollow モードでは保存と同時に少し後退する。
> - `SoundUnload` は再生中のボイスを止めない。`fanfare.wav` の再生中に `ESC` で抜けると、解放済みの音声データを参照する恐れがある → [[Sound]]
> - `Finalize` 自身は `WaitForGPU()` を呼ばず、[[SceneManager]] が先に待つことを前提にしている。
