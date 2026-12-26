---
tags: [class, scene, singleton, factory]
file: Engine/base/SceneManager.h / Engine/base/SceneManager.cpp / Engine/base/BaseScene.h / Engine/base/AbstractSceneFactory.h / SceneFactory.h / SceneFactory.cpp
---

# シーン管理 (SceneManager / Factory / BaseScene)

← [[00_Index]] | 関連: [[Framework]] [[BaseTransition]] [[TitleScene]] [[GameScene]] [[ImGuiManager]] [[フレームループ]]

シーンは**名前の文字列**で切り替える。現在のシーン: `"TITLE"` / `"GAMEPLAY"`。
`SceneManager` はシーンの所有・切り替えに加えて、**遷移ステートマシン（ロード演出の進行）**と**全シーン共通のエディタ基盤呼び出し**を担当する。

```mermaid
classDiagram
  class SceneManager {
    <<singleton>>
    +GetInstance()$
    +Update()
    +Draw()
    +Finalize()
    +ChangeScene(name, config)
    +ChangeSceneImmediate(name)
    +SetTransition(transition)
    +SetSceneContext(ctx)
    +SetSceneFactory(factory)
    +IsTransitioning() bool
    +GetTransitionState() TransitionState
    -ExecuteImmediateSwitch()
    -GetSafeDeltaTime() float
    -ctx_ : SceneContext
    -sceneFactory_ : AbstractSceneFactory* (借りる)
    -scene_ : unique_ptr~BaseScene~
    -nextScene_ : unique_ptr~BaseScene~
    -transition_ : unique_ptr~BaseTransition~
    -config_ : TransitionConfig
    -state_ : TransitionState
    -pendingSceneName_ : string
    -immediateSwitchRequested_ : bool
    -loadingFrameRendered_ : bool
    -nextSceneLoaded_ : bool
    -phaseTimer_ : float
  }
  class AbstractSceneFactory {
    <<interface>>
    +CreateScene(name) unique_ptr~BaseScene~
  }
  class SceneFactory
  class BaseScene {
    <<abstract>>
    +Initialize() = 0
    +Finalize() = 0
    +Update() = 0
    +Draw() = 0
    +UsesSteppedLoad() bool
    +UpdateLoadStep(outProgress) bool
    +OnDrawFileMenu()
    +OnDrawWindowMenu()
    +OnDrawEditorPanels()
    +WaitForGPU()
    +BeginEditorFrame(overlayDrawer)
    +DrawLoadingEditorFrame(ctx, overlayDrawer)$
    #IsGameKeyboardBlocked() bool
    #ctx_ : SceneContext
    #sceneViewport_ : SceneViewportState
  }
  class BaseTransition {
    <<abstract>>
    +Initialize(ctx)
    +Finalize()
    +OnStart(state)
    +Update(state, dt)
    +DrawSceneOverlay(cmdList, state)
    +DrawViewportOverlay(viewport, state)
  }
  class TitleScene
  class GameScene
  SceneManager o-- AbstractSceneFactory
  SceneManager *-- BaseScene
  SceneManager *-- BaseTransition
  SceneFactory --|> AbstractSceneFactory
  SceneFactory ..> BaseScene : Create
  TitleScene --|> BaseScene
  GameScene --|> BaseScene
```

**エンジン層**: `SceneManager` / `BaseScene` / `BaseTransition` / `AbstractSceneFactory`
**アプリ層**: `SceneFactory` / `TitleScene` / `GameScene`（＋今後のカスタムTransition）
具体的なシーンを知っているのは `SceneFactory` だけなので、各シーンが互いのヘッダを include しない。

## 切り替えの流れ（ロード演出付き）
```mermaid
sequenceDiagram
  participant S as 旧シーン (TitleScene等)
  participant M as SceneManager
  participant TR as BaseTransition
  participant F as SceneFactory
  S->>M: ChangeScene("GAMEPLAY", config)
  M->>TR: OnStart(state)
  Note over M: [FadeOut] 旧シーンを動かしたまま暗転
  Note over M: [Loading 1フレーム目] まずロード画面を描画(フリーズ防止・phaseTimer_未進行)
  Note over M: [Loading 2フレーム目〜]
  M->>S: WaitForGPU() → Finalize() → 解放
  M->>F: CreateScene("GAMEPLAY")
  F-->>M: 新シーン (nextScene_)
  alt UsesSteppedLoad() == true
    M->>M: 毎フレーム UpdateLoadStep(progress) で分割ロード
  else 通常シーン
    M->>M: nextScene_->Initialize() (loadProgress = 1.0)
  end
  Note over M: nextSceneLoaded_ && phaseTimer_ >= minLoadDuration で切替
  M->>M: scene_ = std::move(nextScene_) → scene_->Update()
  Note over M: [FadeIn] 新シーンを描画しながら明転 → None へ復帰
```
- 起動直後（`!scene_`）や演出未登録時（`!transition_`）は `ChangeScene` から自動で `ChangeSceneImmediate()` へフォールバックする。
- 遷移中（`IsTransitioning() == true`）または即時切替予約中（`immediateSwitchRequested_`）に再度 `ChangeScene` が呼ばれても無視する（二重遷移ガード）。
- `Loading` 中（旧シーン解放済み・新シーン未完了）も `BaseScene::DrawLoadingEditorFrame(ctx_, overlayDrawer)` で DockSpace と `Scene` 枠を維持し、`Draw()` では未完了シーンを描画せず `transition_->DrawSceneOverlay()` のみ実行する。
- `SetTransition()` で演出を差し替える際、旧演出があれば `WaitForGPU()` → `Finalize()` を行い、新演出は `ctx_.dxCommon` が非 null なら即座に `Initialize(ctx_)` する。
- `Finalize()` では `WaitForGPU()` → `transition_` → `scene_` → `nextScene_` の順で終了・解放し、`sceneFactory_ = nullptr` にする。

## SceneContext / SceneViewportState
### `SceneContext`
シーンの `Initialize()` は引数なし。必要なエンジン機能は `BaseScene` の `ctx_` から使う。
`Framework::Initialize()` で渡される最新メンバー:
`winApp` / `dxCommon` / `srvManager` / `dxcUtils` / `dxcCompiler` / `dxcIncludeHandler` / `rootSignature` / **`input` / `gamePad` / `sound`**（`Framework` 所有物への生ポインタ）。

### `SceneViewportState`
`BaseScene` が全シーン共通で描画する `Scene` ビューポートパネルの状態（`isHovered` / `isFocused` / `imageMin[2]` 既定 `{0, 0}` / `imageSize[2]` 既定 `{1280, 720}`）。
- ビューポート上の座標変換（独立OSウィンドウ切り出し時も対応）
- `BaseTransition::DrawViewportOverlay()` の描画領域計算
に利用される。

## BaseScene 共通エディタ基盤
全シーンが `BaseScene` を継承するだけで以下を自動で備える：
- `BeginEditorFrame()`: `ImGuiManager::BeginEditorDockSpace`（File / Window / Layout / Tools メニュー）と `Scene` ビューポートパネル（レターボックス維持・タブ化・分割・独立OSウィンドウ外出し対応）を描画
- 拡張フック: 必要なシーンだけ `OnDrawFileMenu()` / `OnDrawWindowMenu()` / `OnDrawEditorPanels()` をオーバーライドする
- `IsGameKeyboardBlocked()`: DockSpace環境向けに、文字入力中・ドラッグ中・ポップアップ中のみキーボードをブロックする共通判定（`WantTextInput || IsAnyItemActive() || IsPopupOpen(任意)`。`USE_IMGUI` 未定義なら常に `false`）
- メニュー構成: File / Window（`Scene` 表示切替＋シーン固有項目）/ Layout（Unity Default / Wide Editor / Focus Scene / Save Layout）/ Tools（ImGui Demo Window）
- `showSceneViewport_` / `showDemoWindow_` / `resetDockLayout_` / `layoutPreset_` は `inline static` なので、シーンを切り替えても維持される
- `WaitForGPU()`: シーン切り替えや終了前の GPU 完了待機

## 各シーン
| シーン | 内容 | 遷移 |
|---|---|---|
| [[TitleScene]] | [[ModelLoader]] の `plane` で画面中央に `monsterBall.png` を表示(2D正射影・ライティングなし)。ドッキング対応の `Toolbar` / `Inspector` パネルでロゴの位置・サイズ・色(Tint)を編集可能 | **SPACE** または UIボタン → `"GAMEPLAY"` |
| [[GameScene]] | **`ForestCanal_Palace_v2`＋植物成長アニメ（[[FoliageGrowController]]）＋[[Player]]（8種GLBアニメ）**＋Unity風ドッキングエディタ (`Toolbar` / `Hierarchy` / `Inspector` / `Content Browser` / `Console`) | **ESC** → `"TITLE"` |

## 新しいシーンを足す手順
1. `BaseScene` を継承したクラスを作る（`using BaseScene::BaseScene;` でコンストラクタ継承）
2. 必要なら `OnDrawWindowMenu()` / `OnDrawEditorPanels()` で固有パネルを定義（書かなくても DockSpace と `Scene` パネルは自動で出る）
3. 重いシーンで進捗バーを滑らかに動かしたい場合のみ `UsesSteppedLoad()` と `UpdateLoadStep()` をオーバーライド
4. `SceneFactory::CreateScene` に `if (sceneName == "名前")` を1行足す
5. どこかのシーンから `SceneManager::GetInstance()->ChangeScene("名前")`

## 注意点
> [!note] 仕様・ガード
> - `ChangeScene` は遷移中・即時切替予約中なら二重呼び出しを無視する（`sceneFactory_` 必須の `assert` あり）。
> - 旧シーン解放前に `WaitForGPU()` を必ず挟むため、GPU使用中のリソース破棄を防げる。
> - `GetSafeDeltaTime()` は `Time::GetDeltaTime()` ではなく **`ImGui::GetIO().DeltaTime`** を `[0, 1/30]` 秒にクランプ（ImGui 未初期化時と、`USE_IMGUI` 未定義の Release では常に `1/60`）。
> - `SceneFactory::CreateScene` は `"TITLE"` / `"GAMEPLAY"` 以外の名前に `nullptr` を返す。`SceneManager` は `assert(nextScene_)` で止まる。
> - `SceneManager.cpp` は `#include "SceneManager.h"`（相対パス風）となっており、`BaseScene.h` 経由で ImGui ヘッダが見える前提。
> - 既存メモにあった「各シーンの `Initialize` で `input_->Update()` を 1 回呼ぶ」対策は、最新 `GameScene::Initialize()` では呼ばれていない（`Framework::Update()` が共通 `input_` を毎フレーム更新）。[[TitleScene]] は自前の `Input` を持ち、`Initialize` 内で1回 `Update()` する。
> - `Sound::Initialize` は 2 回目以降何もしない（`xAudio2_` 作成済みなら return）。現在の呼び出し元は `Framework::Initialize` のみ。
> - `SceneManager` は Singleton だが、解放は `Framework::Finalize` から `Finalize()` を明示的に呼ぶ。