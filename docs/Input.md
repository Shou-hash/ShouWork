---
tags: [class, input, keyboard, mouse]
file: Input.h / Input.cpp
---

# Input (キーボード / DirectInput8 + マウス)

← [[00_Index]] | 関連: [[GameScene]] [[DebugCamera]] [[DirectInput]] [[マウスと竜巻の操作]]

DirectInput8 を使ったキーボード入力と、Win32 API によるマウス入力。`GameScene` / `TitleScene` がそれぞれ `unique_ptr<Input>` で所有する(シーン切り替えのたびに作り直される)。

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
| `Initialize` | `hwnd_` を保存 → `DirectInput8Create` → `GUID_SysKeyboard`のデバイス作成 → `c_dfDIKeyboard` → 協調レベル `FOREGROUND｜NONEXCLUSIVE｜NOWINKEY` |
| `Update` | `keyPre_ ← key_` → `Acquire()` → `GetDeviceState` |
| `PushKey` | `key_[n] != 0` |
| `TriggerKey` | 今回ON かつ 前回OFF |
| `GetMousePos(x, y)` | `GetCursorPos` → `ScreenToClient(hwnd_)` → `GetClientRect` で割って **1280×720 基準**に換算(ウィンドウをリサイズしてもスワップチェーン基準の座標になる) |
| `PushMouseLeft` | `GetAsyncKeyState(VK_LBUTTON) & 0x8000` |

- `DIK_*` 定数(`DIK_TAB`, `DIK_W`, `DIK_SPACE`...)は `<dinput.h>` 由来。
- `DISCL_NOWINKEY`: Windowsキーを無効化。
- マウスは DirectInput ではなく Win32 API。座標の原点は左上(Particle のピクセル座標と同じ)。

> [!note] 気づき
> - シーン切り替え直後は `keyPre_` が空なので、切り替えに使ったキーが押されたままだと新シーンの最初の `TriggerKey` が true になり得る(Title=SPACE / Game=ESC と別キーにしている理由) → [[SceneManager]]
> - `GetDeviceState` の戻り値を見ていないので、フォーカス喪失時に失敗するとキー状態が古いまま残る(押しっぱなし扱い)可能性
> - `Update()` で毎フレーム `Acquire()` を呼ぶ簡易実装
> - マウス(`GetCursorPos` / `GetAsyncKeyState`)は **ウィンドウが非アクティブでも反応する**(フォーカス判定なし)
> - [[DirectInput]] クラスは名前に反して **XInput** のラッパー(紛らわしい)
