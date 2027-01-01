---
tags: [class, singleton, effect, ui, shader]
file: Engine/2d/ScreenEffect.h / Engine/2d/ScreenEffect.cpp / Engine/shaders/ScreenEffect.PS.hlsl
---

# ScreenEffect

← [[00_Index]] | 関連: [[GameScene]] [[GameCameraController]] [[CinematicDirector]] [[PlayerSkillEffects]] [[RootSignatureとCBV対応表]] [[描画フロー]] [[PostProcessシェーダー]] [[Framework]]

画面に重ねる演出を1枚の全画面描画で描く Singleton（エンジン層）。画像は使わず、形はすべて `ScreenEffect.PS.hlsl` の計算で作る。頂点シェーダーは `Fullscreen.VS.hlsl` を使う。

```mermaid
classDiagram
  class ScreenEffect {
    +GetInstance()$ ScreenEffect*
    +Initialize(dxCommon, rootSignature, dxc...)
    +Finalize()
    +GetParams() ScreenEffectParams
    +Draw()
  }
  ScreenEffect *-- ScreenEffectParams
  GameScene ..> ScreenEffect : 値の設定・Draw
```

| 値 (`ScreenEffectParams`) | 見た目 |
|---|---|
| `reticle` / `lock` / `isHead` | 中央の照準。狙いが定まると金色になって閉じ、括弧が付く。頭のときは上下左右に印が増える |
| `markers`（2個） | ボスの頭と胸の印。届かないとき・建物に隠れているときは薄い |
| `letterbox` | 上下の黒帯 |
| `speedLines` / `speedDirection` | 速度線。奥へ進むときは放射状、横へ進むときは平行 |
| `lifeGlow` | 画面の縁の葉脈と緑の光 |
| `impact` | 命中の瞬間の放射状の光 |

- シーンの最後（[[EffectRenderer]] の後）に描く。この後のポストプロセスで、明るい線に光のにじみが付く。
- 定数は共通ルートシグネチャの**スロット0**（ピクセルシェーダーの `b0`）へ渡す。
- 何も表示しないフレームは描画を省く。

> [!warning] `ScreenEffectParams` の並びは C++ と HLSL で二重管理。変更するときは両方を直す。
