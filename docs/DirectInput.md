---

tags: [class, input, gamepad, xinput]

file: DirectInput.h / DirectInput.cpp

---

# DirectInput (実体は XInput ゲームパッド)

  

← [[00_Index]] | 関連: [[GameScene]] [[Input]]

  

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

`GameScene::Update` で `GetLeftStick()` → 平面モデルの `transform.translate` を `×0.1` で移動。

  

> [!note] デッドゾーンの処理

> 値を0にするだけで、デッドゾーン外を 0〜1 に再スケールしていないため、しきい値を超えた瞬間に値が飛ぶ(約0.24)。