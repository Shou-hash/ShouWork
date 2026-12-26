---
tags: [class, scene, transition, loading]
file: Engine/base/BaseTransition.h
---

# BaseTransition (ロード演出基盤)

← [[00_Index]] | 関連: [[SceneManager]] [[Framework]] [[描画フロー]] [[フレームループ]]

シーン切り替え時のロード演出を差し替え可能にするエンジン層の基底クラスと、標準のフェード＆ローディング演出実装。

## 構造体・列挙型
| 名前 | 内容 |
|---|---|
| `TransitionPhase` | `None` / `FadeOut` / `Loading` / `FadeIn` |
| `TransitionConfig` | `fadeOutDuration`(0.35s) / `minLoadDuration`(0.45s・チラつき防止) / `fadeInDuration`(0.35s) |
| `TransitionState` | `phase` / `phaseProgress`(0..1) / `loadProgress`(0..1) / `elapsedTime` / `nextSceneName` |

## BaseTransition のフック
| 関数 | 役割 |
|---|---|
| `Initialize(ctx)` / `Finalize()` | 演出用GPUリソース（テクスチャ・スプライト・専用PSO等）の生成と解放 |
| `OnStart(state)` | 遷移開始時の状態リセット |
| `Update(state, dt)` | 毎フレームの演出アニメーション更新 |
| `DrawSceneOverlay(cmdList, state)` | オフスクリーンRT（3Dシーン側）への描画フック（2Dスプライト・ワイプシェーダー・3D演出向け） |
| `DrawViewportOverlay(viewport, state)` | `Scene` ビューポートパネル上へのImGuiオーバーレイ描画（独立OSウィンドウ切り出し時も自動追従） |

## DefaultFadeTransition（標準実装）
`MyGame::Initialize()` で初期登録されている標準演出（`#ifdef USE_IMGUI` ブロック内のみ描画）。
- `state.phase == TransitionPhase::None` または `viewport.imageSize[0] <= 1.0f || viewport.imageSize[1] <= 1.0f` で早期 return。
- `Scene` ビューポート全面を暗転幕（`IM_COL32(10, 12, 18, alpha * 255)`）で覆う。
- `Loading` 中は右下に以下を描画（余白 `28.0f`）:
  - 進捗バー（幅 `(std::min)(220.0f, imageSize[0] * 0.35f)`・高さ `8.0f`、`state.loadProgress` を `0..1` クランプして反映）
  - 回転リングスピナー（半径 `10.0f`・20分割・弧長 `4.2f` rad・角速度 `elapsedTime * 6.0f`・線幅 `2.5f`）
  - `"Loading"` + `.` 0〜3個アニメーション（`int(elapsedTime * 3.0f) % 4`）

## カスタム演出への差し替え方
1. `BaseTransition` を継承したクラスをアプリ層に作成
2. `MyGame::Initialize()` の `sceneManager->SetTransition(std::make_unique<MyLoadingTransition>());` を1行差し替える
3. 必要に応じて呼び出し側で時間を指定: `ChangeScene("GAMEPLAY", { 0.6f, 1.2f, 0.5f });`

> [!warning] Release では演出が表示されない
> `DefaultFadeTransition` の描画は `USE_IMGUI` 限定。`USE_IMGUI` が未定義の Release ビルドでは、フェードもロード表示も出ない（遷移の時間待ちだけは行われる）。Release でも演出を出すには `DrawSceneOverlay` 側の実装が必要。

> [!note] Windowsマクロ対策
> ヘッダ先頭（2行目）に `#define NOMINMAX` を定義し、さらにコード内でも `(std::min)` 表記を併用している（プロジェクト設定に `NOMINMAX` を追加すれば include 順依存も防げる）。