---
tags: [class, scene, editor, imgui]
file: GameSceneEditorUI.h / GameSceneEditorUI.cpp
---

# GameSceneEditorUI

← [[00_Index]] | 関連: [[GameScene]] [[ContentBrowserPanel]] [[DebugConsole]] [[PalaceStage]] [[GameCameraController]] [[SceneLighting]] [[ExtraModelManager]] [[LightManager]] [[PostProcessManager]] [[Boss]] [[CinematicDirector]]

[[GameScene]] 固有の Unity 風エディタパネル群（Toolbar / Hierarchy / Inspector / Content Browser / Console）の描画と選択状態管理を集約したクラス（アプリ層）。`USE_IMGUI` 未定義の Release ビルドではすべての描画処理が自動で無効化される。

## クラス図
```mermaid
classDiagram
  class GameSceneEditorUI {
    +Initialize(resourcesDir)
    +DrawFileMenu(ctx)
    +DrawWindowMenu()
    +DrawPanels(ctx)
    -DrawToolbarPanel(ctx)
    -DrawHierarchyPanel(ctx)
    -DrawInspectorPanel(ctx)
    -contentBrowser_ : ContentBrowserPanel
    -selectedTarget_ : GameInspectorTarget
    -selectedExtraModelIndex_ : int
    -selectedMeshIndex_ : int
    -showToolbar_ / showHierarchy_ / showInspector_ / showContentBrowser_ : bool
  }
  GameSceneEditorUI *-- ContentBrowserPanel
  GameSceneEditorUI ..> PalaceStage
  GameSceneEditorUI ..> GameCameraController
  GameSceneEditorUI ..> SceneLighting
  GameSceneEditorUI ..> ExtraModelManager
  GameSceneEditorUI ..> DebugConsole
```

## `EditorContext`（依存注入）
`GameScene` への直接依存を避けるため、`GameScene::BuildEditorContext()` が各管理クラスの参照とコールバック（`onSave` / `onLoad` / `onResetLayout`）を `EditorContext` に詰めて渡す設計。

## 担当メニュー・パネル
| UI | 内容 |
|---|---|
| `File` メニュー | `Save Scene (Ctrl+S)` / `Load Scene (Ctrl+L)` |
| `Window` メニュー | `Toolbar` / `Hierarchy` / `Inspector` / `Content Browser` / `Console` の表示切替 |
| `Toolbar` | `Save` / `Load` / カメラモード切替 (`GetModeShortLabel`) / 植物トグル / `Focus Palace` / `Reset Layout` / `Pause・Resume` / `Speed (0〜3x)` / `FPS` |
| `Hierarchy` | `Main Scene`（Palace Static / Foliage Growth / Player_v2 / Boss）、`Camera / Lights / System`（6項目）、`Added Models`（右クリック Delete）、下部エリアへの `"CONTENT_BROWSER_ITEM"` D&D 受入 |
| `Inspector` | `GameInspectorTarget` 11種（初期値 `Foliage`）に応じて各クラスの `DrawImGui` へ委譲 |
| `Content Browser` / `Console` | `contentBrowser_.Draw(&showContentBrowser_)` / `DebugConsole::GetInstance()->Draw()` |