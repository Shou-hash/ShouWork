---
tags: [class, engine, window]
file: WinApp.h / WinApp.cpp
---

# WinApp

← [[00_Index]] | 関連: [[Framework]] [[ImGuiManager]] [[アーキテクチャ全体像]] [[フレームループ]]

Windows API を使ったウィンドウ管理を担当する自作エンジンクラス。DirectX 12 の Device や SwapChain 自体を作るクラスではなく、ウィンドウの生成、メッセージ処理、終了処理を担当する。`Framework` が `unique_ptr<WinApp>` で所有する。→ [[Framework]]

## 主なメンバー

| メンバー | 役割 |
|---|---|
| `kWindowWidth` / `kWindowHeight` | ウィンドウの基準サイズ。現在は 1280×720 |
| `hwnd_` | 作成したウィンドウの `HWND` |
| `hInstance_` | アプリケーションのインスタンスハンドル |
| `wc_` | ウィンドウクラス登録に使う `WNDCLASS` |

## 関数の役割

### `Initialize(const wchar_t* title)`

1. `GetModuleHandle(nullptr)` で `hInstance_` を取得する。
2. `WindowProc` をウィンドウプロシージャとして `wc_` に設定し、ウィンドウクラスを登録する。
3. `kWindowWidth` / `kWindowHeight` を基に `AdjustWindowRect` で枠を含めたサイズを計算する。
4. `CreateWindow` でウィンドウを作成し、`ShowWindow` で表示する。

### `ProcessMessage()`

`PeekMessage` でメッセージキューを確認し、取得できたメッセージを `TranslateMessage` と `DispatchMessage` に渡す。戻り値は `msg.message == WM_QUIT` の判定で、`Framework::Update` が終了リクエスト(`endRequest_`)を立てるために使う。

### `WindowProc(...)`

Windows から送られるメッセージを処理する静的メンバ関数。`USE_IMGUI` が定義されているビルドでは、まず `ImGui_ImplWin32_WndProcHandler` に渡し、ImGui が処理した場合はそこで終了する(`extern` 宣言も同じ `#ifdef USE_IMGUI` 内で、`ImGuiManager.h` を include している → [[ImGuiManager]])。現在、明示的に処理するメッセージは `WM_DESTROY` で、`PostQuitMessage(0)` によって終了メッセージを登録する。それ以外は `DefWindowProc` に委ねる。

### `Finalize()` / デストラクタ

`Finalize()` はウィンドウが存在する場合に `CloseWindow` を呼び、ウィンドウクラスを登録解除する。デストラクタからも `Finalize()` が呼ばれるため、`Framework::Finalize` で明示的に呼び出した後にデストラクタが動いても、ハンドルを `nullptr` にしていることで同じ処理を重ねて行わない構造になっている。

### `ExportDump(EXCEPTION_POINTERS*)`

クラッシュ時の例外情報を受け取り、`./Dumps` フォルダに `.dmp` ファイルを出力する関数。`Framework::Initialize` で `SetUnhandledExceptionFilter(ExportDump)` に登録される。ファイル名には年月日と時刻が入る。`Dbghelp.lib` の `MiniDumpWriteDump` を利用する。

## Framework・シーンとの連携

- `Framework::Initialize` が `std::unique_ptr<WinApp>` で生成し、`Initialize()` を呼ぶ(タイトルは既定引数)。
- `DirectXCommon::Initialize` がスワップチェーン作成に `GetHwnd()` と `kWindowWidth` / `kWindowHeight` を使う。
- シーンは `SceneContext` 経由で `winApp` を受け取り、`Input` の初期化に `GetHInstance()` と `GetHwnd()` を使う。
- メインループは `Framework::Run`。`Framework::Update` が `ProcessMessage()` を呼び、true なら終了リクエストを立てる。
- ループ終了後、`Framework::Finalize` が `Finalize()` を呼ぶ。

## 注意点

- `ProcessMessage()` は 1 回の呼び出しで最大 1 件のメッセージを取り出す実装。キュー内の全メッセージを一度に処理するループではない。
- `Finalize()` は `CloseWindow` を使っており、`DestroyWindow` を明示的に呼んでいない。ウィンドウ破棄時の `WM_DESTROY` 発生や終了処理を変更する場合は、Windows のウィンドウライフサイクルを確認する。
- `Initialize()` 内の `RegisterClass` / `CreateWindow` などの戻り値は、現状では失敗確認を行っていない。
