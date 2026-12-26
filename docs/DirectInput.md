---
tags: [class, input, gamepad, xinput]
file: Engine/input/DirectInput.h / Engine/input/DirectInput.cpp
---
# DirectInput (実体は XInput ゲームパッド)

← [[00_Index]] | 関連: [[Framework]] [[SceneManager]] [[Input]]

> [!warning] 名前と中身が違う
> クラス名は `DirectInput` だが、使っているのは **XInput**(`<Xinput.h>` / `xinput.lib`)。キーボードの [[Input]](DirectInput8)とは別物。

```mermaid
classDiagram
  class DirectInput {
    +Initialize(userIndex=0)
    +Update()
    +IsPush(button) bool
    +IsTrigger(button) bool
    +IsRelease(button) bool
    +GetLeftStick() Vector2
    +GetRightStick() Vector2
    +GetLeftTrigger() float
    +GetRightTrigger() float
    +IsConnected() bool
    -state_ : XINPUT_STATE
    -statePre_ : XINPUT_STATE
    -isConnected_
    -userIndex_
  }
```

## 仕様
| 項目 | 内容 |
|---|---|
| Update | `statePre_ ← state_` → `XInputGetState`。失敗なら未接続扱いで `state_` をクリア |
| ボタン | `wButtons & button` で Push / Trigger / Release |
| スティック | デッドゾーン未満は0、`/32767` で −1〜1 に正規化 |
| トリガー | しきい値未満は0、`/255` で 0〜1 |

## 使われ方
[[Framework]] が所有して毎フレーム `Update()` し、シーンには `SceneContext` の `gamePad` として渡す。

> [!warning] 現在は入力を読んでいる場所が無い
> 以前は `GameScene::Update` が `GetLeftStick()` で平面モデルを `×0.1` 移動させていたが、責務分離後のシーンや [[Player]] は `ctx_.gamePad` を参照していない。

> [!note] デッドゾーンの処理
> 値を0にするだけで、デッドゾーン外を 0〜1 に再スケールしていないため、しきい値を超えた瞬間に値が飛ぶ(約0.24)。