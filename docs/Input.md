---
tags: [class, input, keyboard, mouse]
file: Engine/input/Input.h / Engine/input/Input.cpp
---

# Input (キーボード / DirectInput8 + マウス)

← [[00_Index]] | 関連: [[Framework]] [[GameScene]] [[TitleScene]] [[GameCameraController]] [[Player]] [[DebugCamera]] [[DirectInput]] [[マウスと竜巻の操作]]

DirectInput8 を使ったキーボード入力と、Win32 API によるマウス入力。[[Framework]] が共有の `unique_ptr<Input>` を所有して毎フレーム更新し、[[GameScene]] は `ctx_.input` 経由で使う。[[TitleScene]] だけは自前の `Input` も作る。

```mermaid
classDiagram
  class Input {
    +Initialize(hInstance, hwnd)
    +Update()
    +PushKey(key) bool
    +TriggerKey(key) bool
    +GetMousePos(x, y)
    +PushMouseLeft() bool
    +GetKeyBuffer() BYTE*
    -directInput_ : ComPtr~IDirectInput8~
    -keyboard_ : ComPtr~IDirectInputDevice8~
    -hwnd_ : HWND
    -key_[256]
    -keyPre_[256]
  }
```

## 処理
| 関数 | 内容 |
|---|---|
| `Initialize` | `hwnd_` を保存 → `DirectInput8Create` → `GUID_SysKeyboard`のデバイス作成 → `c_dfDIKeyboard` → 協調レベル `DISCL_BACKGROUND｜DISCL_NONEXCLUSIVE` |
| `Update` | `keyPre_ ← key_` → 前面ウィンドウが自プロセスでなければ `key_` を全クリアして return → `Acquire()` → `GetDeviceState`（失敗時も全クリア） |
| `PushKey` | `key_[n] != 0` |
| `TriggerKey` | 今回ON かつ 前回OFF |
| `GetMousePos(x, y)` | `GetCursorPos` → `ScreenToClient(hwnd_)` → `GetClientRect` で割って **1280×720 基準**に換算(ウィンドウをリサイズしてもスワップチェーン基準の座標になる) |
| `PushMouseLeft` | `GetAsyncKeyState(VK_LBUTTON) & 0x8000` |

- `DIK_*` 定数(`DIK_TAB`, `DIK_W`, `DIK_SPACE`...)は `<dinput.h>` 由来。
- `DISCL_BACKGROUND` にしているのは、Multi-Viewport で切り出した別ウィンドウの操作中もキーを受け取るため。他アプリ操作中の誤反応は `Update` のプロセスID判定で防ぐ。
- マウスは DirectInput ではなく Win32 API。座標の原点は左上(Particle のピクセル座標と同じ)。

> [!note] 気づき
> - `Input` を作り直した直後は `keyPre_` が空なので、押されたままのキーが最初の `TriggerKey` で true になり得る。[[TitleScene]] は `Initialize` 内で1回 `Update()` して防いでいる。[[GameScene]] は共有の `Input` を使うのでこの問題は起きない → [[SceneManager]]
> - 他アプリから戻った直後も `keyPre_` がクリア済みのため、押しながら戻ると `TriggerKey` が true になる
> - `Update()` で毎フレーム `Acquire()` を呼ぶ簡易実装
> - マウス(`GetCursorPos` / `GetAsyncKeyState`)は **ウィンドウが非アクティブでも反応する**(フォーカス判定なし)。ただし現状は両関数とも呼び出し元が無い（[[Particle]] のマウス操作用だった）
> - [[DirectInput]] クラスは名前に反して **XInput** のラッパー(紛らわしい)
