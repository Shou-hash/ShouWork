---
tags: [class, engine, debug, imgui, log]
file: Engine/2d/DebugConsole.h / Engine/2d/DebugConsole.cpp
---

# DebugConsole

← [[00_Index]] | 関連: [[DirectXCommon関数群]] [[ImGuiManager]] [[GameScene]]

スレッドセーフなログ蓄積シングルトンと ImGui `"Console"` ウィンドウ描画クラス。`OutputDebugStringA` との連携・ログレベル自動判定・フィルタ・コピー機能を備える。

## 型定義
- `enum class LogLevel : uint8_t { Info, Warning, Error }`
- `struct LogEntry { std::string timestamp; LogLevel level; std::string text; }`

## 公開メソッド
| 関数 | 内容 |
|---|---|
| `GetInstance()` | シングルトン取得。静的破棄後（`sDestroyed_ == true`）は `nullptr` を返す |
| `LogInfo(msg)` / `LogWarning(msg)` / `LogError(msg)` | 静的ショートカット（`OutputDebugStringA` にも出力） |
| `AddLog(level, message, outputDebugString = true)` | 末尾改行を除去し、`HH:MM:SS` タイムスタンプ付きで `deque` に追加（`mutex_` 保護）。`maxEntries_`（既定 `2000`）超過分は `pop_front()` |
| `AddLogAutoLevel(message, outputDebugString = false)` | メッセージ内容からレベルを自動判定して追加（既定では `OutputDebugStringA` 非出力） |
| `Clear()` | `mutex_` 保護下でログ全消去 |
| `Draw()` | `#ifdef USE_IMGUI` 時に `"Console"` パネルを描画（`&showWindow_` 連携） |
| `IsOpen()` / `SetOpen(bool)` / `GetOpenPtr()` | `Window` メニューとの表示連動用 |
| `GetMaxEntries()` / `SetMaxEntries(size_t)` | 保持上限の取得・変更（既定 `2000`） |

## レベル自動判定 (`DetectLevel`)
小文字変換後、部分一致で判定する（優先順: `Error` → `Warning` → `Info`）。
- **Error**: `"error"` / `"failed"` / `"assert"` を含む
- **Warning**: `"warning"` / `"warn"` を含む
- **Info**: 上記以外

## UI 機能 (`Draw`)
- 描画開始時に `mutex_` ロック下でスナップショットを `std::vector` へコピーし、ImGui 描画中はロックを保持しない。
- **上部バー**: `Clear`、`Copy`（フィルタ通過済みログのみコピー）、`Auto-scroll`、`Info (n)` / `Warn (n)` / `Error (n)` 件数表示付きトグル、`Filter` テキスト入力（`128` バイトバッファ、大文字・小文字無視の部分一致）。
- **表示色**: `Info` = 薄グレー `(0.88, 0.88, 0.90)` / `Warning` = 黄 `(1.00, 0.85, 0.30)` / `Error` = 赤 `(1.00, 0.40, 0.40)`。
- 横スクロールバー付き `BeginChild("LogScroll")`。`autoScroll_ && scrollToBottom_` のとき最下部へスクロール。

## 注意点
> [!note]
> - 静的破棄ガード（`inline static bool sDestroyed_`）により、終了フェーズのログ呼び出しでの Use-After-Free を防ぐ構造になっている（非 `atomic` のためマルチスレッド終了時は注意）。
> - `MatchesFilter` のテキスト検索対象は `entry.text` のみ（タイムスタンプや `[INFO]` 等のタグ文字列は対象外）。
> - `SetMaxEntries` は `mutex_` 保護を行っていないため、別スレッドからのログ出力開始前（初期化時）に設定するのが安全。
> - `OutputDebugStringA` 出力時のフォーマットは `[INFO|WARN|ERROR] <text>\n`、コンソール表示・コピー時は `[HH:MM:SS] [INFO|WARN|ERROR] <text>`。