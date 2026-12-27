---
tags: [class, scene, title]
file: TitleScene.h / TitleScene.cpp
---

# TitleScene

← [[00_Index]] | 関連: [[SceneManager]] [[GameScene]] [[Framework]] [[Input]] [[ModelLoader]] [[RootSignatureとCBV対応表]]

起動直後に表示されるタイトル画面（`BaseScene` 継承・アプリ層）。`Resources/monsterBall.png` を `plane` モデルの板ポリに貼って2D表示し、SPACE で [[GameScene]] へ進む。シーン名は `"TITLE"`（`SceneFactory` が生成）。

## クラス図
```mermaid
classDiagram
  BaseScene <|-- TitleScene
  class TitleScene {
    +Initialize() override
    +Finalize() override
    +Update() override
    +Draw() override
    +OnDrawWindowMenu() override
    +OnDrawEditorPanels() override
    -input_ : unique_ptr~Input~
    -planeModel_ : shared_ptr~Model~
    -materialResource_ / materialData_
    -lightResource_ / lightData_
    -wvpResource_ / wvpData_
    -textureHandle_
    -dummyCbvResource_
    -defaultSkinningResource_
    -logoPosition_[2] / logoSize_[2]
    -showToolbar_ / showInspector_
  }
  TitleScene *-- Input
  TitleScene --> Model
```

## 各関数の流れ
- **`Initialize`**: 自前の `Input` を作り `Update()` を1回呼ぶ（シーン切り替え直後の誤トリガー防止）→ タイトル画像を読み込む → `ModelLoader::Initialize`（タイトル画像をデフォルトテクスチャとして渡す）→ `Model::CreateFromOBJ("plane")` → Material / ダミー CBV / 平行光源 / WVP の定数バッファを作成
- **`Update`**: `input_->Update()` → ロゴの位置・サイズから WVP を作り直す → SPACE で `ChangeScene("GAMEPLAY")`
- **`Draw`**: `kBlendModeNormal` の PSO を設定し、ルートパラメータ `[0]`〜`[7]` をすべて自分でバインドして1回描く。[[ModelDraw]] / `LightManger` は使わない
- **`Finalize`**: `WaitForGPU()` → ダミー CBV 2つと `input_` を解放（残りは `ComPtr` のデストラクタで解放）

## 表示と操作
| 項目 | 内容 |
|---|---|
| ロゴ | 位置 `(640, 360)`・サイズ `320 × 180` ピクセル。`1280 × 720` の正射影 |
| SPACE | `GAMEPLAY` へ遷移（`IsGameKeyboardBlocked()` のときは無効） |
| Toolbar | `Start Game (SPACE)` / `ImGui Demo` / `Reset Layout` |
| Inspector | `Start Editor` / ロゴの Position・Size・Tint Color |

2D 座標の考え方は [[カメラと座標変換]] を参照。

> [!note] ルートパラメータのダミー
> 共通ルートシグネチャは11スロットあり、`[8]`〜`[10]` は `MyGame::Draw` が設定する。使わない `[4]` Camera・`[5]` PointLight・`[6]` SpotLight にも 256 バイトのゼロ埋め CBV を渡す。`[7]` は `useSkinning = 0`・単位行列の SkinningBuffer。

> [!warning] 気づき
> - [[Framework]] が共有の `Input`（`ctx_.input`）を毎フレーム更新しているのに、自前の `Input` も作っている（デバイスが二重になる）。
> - `plane` は [[ModelLoader]] のキャッシュに `monsterBall.png` をデフォルトテクスチャとした状態で残る。`plane.mtl` が指す `uvChecker.png` は `Resources/plane/` に無くデフォルトが使われるため、あとで [[GameScene]] に `plane.obj` を追加しても白ではなくこの画像が貼られる。
