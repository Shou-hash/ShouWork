# ShouWork ドキュメント自動更新ルール

## プロジェクト概要と構成
- プロジェクト: 自作 DirectX12 エンジン（Visual Studio 2022 / C++ / HLSL）
- ソースコード配置:
  - エンジン層: `Engine/`（`Engine/Base/`, `Engine/2d/`, `Engine/3d/`, `Engine/Audio/`, `Engine/Input/`, `Engine/input/`, `Engine/Math/`, `Engine/math/`, `Engine/PostProcess/` など。実在パスを必ずディスク上で確認すること）
  - シェーダー: `Engine/Shaders/`
  - アプリ層: リポジトリ直下の `.h` / `.cpp`（`MyGame`, `GameScene`, `SceneFactory`, `TitleScene`, `PalaceStage`, `Player`, `FoliageGrowController`, `GameCameraController`, `SceneLighting`, `ExtraModelManager`, `GameSceneEditorUI`, `GameSceneSerializer`, `SceneModelUtils` など）
- ドキュメント配置: `docs/`（Obsidian Vault）
- 目次ノート: `docs/00_Index.md`

## 編集の許可範囲（厳守）
- ドキュメント更新の指示では **`docs/*.md` だけを作成・更新** する。
- 以下のファイル・フォルダは **読み取り専用（変更禁止）**:
  - `*.h`, `*.cpp`, `*.hlsl`, `*.hlsli`, `*.vcxproj`, `*.vcxproj.filters`, `*.slnx`
  - `externals/`, `nlohmann/`, `Resources/`, `.github/`, `.git/`, `docs/.obsidian/`
- このリポジトリは Public のため、認証情報・個人情報・外部公開できないメモを出力しない。

## 調査・更新の手順
1. 指定された対象ファイル、または `git diff` で変更された `.h` / `.cpp` / `.hlsl` / `.hlsli` を確認する。
2. `docs/*.md` のフロントマター `file:` を照合し、対応する `.md` を特定する。該当ノートがない新規クラス・モジュールなら、必要に応じて新規 `.md` を作成する。
3. 必ず実際のソースコードを読んでから書き換える。**コードで確認できない内容は推測で書かず、`※未確認` と明記する。**
4. 既存ノートの設計意図や手動メモは勝手に削除しない。古い記述・不整合だけ最新コードに合わせて更新し、不要な全面書き直しを避けて差分を最小限にする。
5. 以下の場合は `docs/00_Index.md` の対応する表・説明も更新する（既存のセクション構成・日本語表記を維持）。
   - ノートの追加・削除・リネーム
   - クラスの役割や責務の大きな変更
6. 変更があった `.md` は **UTF-8** で保存する。

## Markdown / Obsidian 書式ルール
- 通常のクラス・モジュールノートのフロントマター:
  ```yaml
  ---
  tags: [class, ...]
  file: リポジトリルートからの相対パスを " / " 区切りで列挙
  ---
  ```
  - `file:` は可能な限り実在する相対パスへ揃える（大小文字も実フォルダに合わせる）。
- `00_Index.md` は `tags` と `aliases` を維持する。
- H1 見出し直後のナビゲーション行を維持する:
  `← [[00_Index]] | 関連: [[...]] [[...]]`
- クラス関係や処理の流れは既存の Mermaid（`classDiagram` / `flowchart TD`）を維持・更新する。
- 警告・補足・ヒントには Obsidian コールアウトを使う:
  - 不具合・不整合・危険な順序: `> [!warning]`
  - 補足・配置メモ: `> [!note]`
  - 小ネタ・注意点: `> [!tip]`
- 日本語で簡潔・正確に記述する。コード内の識別子・型名・ファイルパスはそのまま記載する。

## 実コードの表記揺れ・注意点（勝手に直さないこと）
- 以下の名前はコード上の実在名なので、ドキュメント上でも **勝手にスペル修正せず実名で書く**（必要なら `> [!warning]` で注記する）:
  - `LightManger`（`LightManager` ではない）
  - `kBlendModeMultily`（`Multiply` ではない）
  - `CreateDepthStenciTextureResource`（`Stencil` ではない）
- 実装上の不整合・リスク（例: 関数宣言の引数型不一致、RTV フォーマット差、`WaitForGPU()` より前の解放、未呼び出しの終了関数、リサイズ未伝搬など）を見つけた場合は、サイレントに無視せず `> [!warning]` に簡潔に記録する。

## 作業完了時の報告形式
最後に以下だけを簡潔に出力する。
- 更新した `.md` ファイル名と主な変更点
- 新規作成した `.md` ファイル名（あれば）
- コード上で確認できなかった箇所・新たに気づいた不整合（あれば）