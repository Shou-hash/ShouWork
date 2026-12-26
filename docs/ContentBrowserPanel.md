---
tags: [class, imgui, editor]
file: Engine/2d/ContentBrowserPanel.h / Engine/2d/ContentBrowserPanel.cpp
---

# ContentBrowserPanel

← [[00_Index]] | 関連: [[GameSceneEditorUI]] [[ExtraModelManager]] [[ImGuiManager]] [[TextureManager]]

`Resources` フォルダ内をサムネイル一覧で表示し、`.obj` や画像ファイルを `Hierarchy` / `Inspector` へドラッグ&ドロップする送信元パネル。

## クラス構成
| メンバー / 型 | 内容 |
|---|---|
| `EntryCache` | `path` / `filename` / `genericPath` / `isDirectory` / `icon` (`D3D12_GPU_DESCRIPTOR_HANDLE`) |
| `rootDirectory_` / `currentDirectory_` | 既定ルート `"Resources"` |
| `entries_` / `cacheDirty_` | ディレクトリ走査結果キャッシュ（初期 `cacheDirty_ = true`） |
| `directoryIcon_` / `fileIcon_` | `Resources/Icons/DirectoryIcon.png` / `FileIcon.png`（無ければ `Resources/uvChecker.png` へフォールバック） |
| `thumbnailSize_` / `padding_` | 既定 `96.0f` / `16.0f` |
| `searchFilter_` | `ImGuiTextFilter`（`#ifdef USE_IMGUI` のみ） |

## 公開メソッド
| 関数 | 内容 |
|---|---|
| `Initialize(rootDirectory = "Resources")` | ルート設定・フォルダ/ファイルアイコン読込（フォールバックあり）・`cacheDirty_ = true` |
| `Draw(bool* pOpen = nullptr)` | `"Content Browser"` ウィンドウを描画（Release では `(void)pOpen;` のみ） |
| `Refresh()` | `cacheDirty_ = true` を立てて次フレームで再走査 |

## UI 機能 (`Draw`)
- **上部バー**
  - `<-` ボタン（`currentDirectory_ != rootDirectory_` 時のみ親フォルダへ移動）
  - `Refresh` ボタン
  - **パンくずリスト**: 各階層をクリックして直接移動（`lexically_relative(normalizedRoot)` でルートより上位への移動を防止）
  - `Filter` 検索バー（幅 `180px`）
- **サムネイルグリッド（`BeginTable`）**
  - フォルダ優先・ファイル名昇順でソート
  - 列数は `max(1, int(panelWidth / (thumbnailSize_ + padding_)))` で自動調整
  - 画像拡張子（`.png` / `.jpg` / `.jpeg` / `.bmp`、小文字変換比較）は `TextureManager::LoadTextureAndCreateSRV` で実サムネイル表示
  - **ドラッグ&ドロップ送信元**（ファイルのみ）: ペイロード `"CONTENT_BROWSER_ITEM"`、`item.genericPath.c_str()`（ヌル終端含む `size() + 1` バイト）。プレビューに `48×48` アイコン＋ファイル名を表示
  - **右クリックメニュー**: `"Copy Path"` で `genericPath` をクリップボードへコピー
  - **ダブルクリック**: フォルダ内へ移動して再走査
- **下部ステータスバー**: アイテム数表示、`Size` スライダー（`32〜256`）、`Pad` スライダー（`4〜32`）

## 注意点
> [!note]
> - `ContentBrowserPanel.cpp` は `#include "ContentBrowserPanel.h"` と記述している。実ファイルは `Engine/2d/` にあり、同じフォルダなので解決できる。
> - `ContentBrowserPanel.h` は `#ifdef USE_IMGUI` 内で `"externals/DebugTxt/imgui.h"` を直接 include している（[[ImGuiManager]] の規約とは若干異なる）。
> - 下部ステータスバーの `%zu items` は検索フィルタ適用前の `entries_.size()` を表示する。
> - ディレクトリ再走査のたびに画像ファイルへ `LoadTextureAndCreateSRV` を呼ぶが、`TextureManager` のキャッシュに依存して重複ロードを防ぐ設計。