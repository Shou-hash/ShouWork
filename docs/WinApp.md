---
tags: [class, engine, window]
file: Engine/base/WinApp.h / Engine/base/WinApp.cpp
---

# WinApp

← [[00_Index]] | 関連: [[Framework]] [[ImGuiManager]] [[アーキテクチャ全体像]] [[フレームループ]]

Windows API を使ったウィンドウ管理を担当する自作エンジンクラス。DirectX 12 の Device や SwapChain 自体を作るクラスではなく、ウィンドウの生成、メッセージ処理、リサイズ検知、終了処理を担当する。`Framework` が `unique_ptr<WinApp>` で所有する。→ [[Framework]]

## 主なメンバー

| メンバー | 役割 |
|---|---|
| `kWindowWidth` / `kWindowHeight` | ウィンドウの基準サイズ。現在は 1280×720 |
| `hwnd_` | 作成したウィンドウの `HWND` |
| `hInstance_` | アプリケーションのインスタンスハンドル |
| `wc_` | ウィンドウクラス登録に使う `WNDCLASS`（クラス名 `CG2WindowClass`） |
| `clientWidth_` / `clientHeight_` | 現在のクライアント領域サイズ（`GetClientWidth()` / `GetClientHeight()`） |
| `isResized_` | サイズが変わったことを `ConsumeResize` へ伝えるフラグ |

## 関数の役割

### `Initialize(const wchar_t* title)`

1. `USE_IMGUI` のとき `ImGui_ImplWin32_EnableDpiAwareness()` を呼ぶ（ウィンドウ生成前に必要）。
2. `GetModuleHandle(nullptr)` で `hInstance_` を取得する。
3. `WindowProc` をウィンドウプロシージャとして `wc_` に設定し、ウィンドウクラスを登録する。
4. `kWindowWidth` / `kWindowHeight` を基に `AdjustWindowRect` で枠を含めたサイズを計算する。
5. `CreateWindow`（`WS_OVERLAPPEDWINDOW`、最後の引数に `this`）でウィンドウを作成し、`ShowWindow` で表示する。

### `ProcessMessage()`

`while` + `PeekMessage` で**キュー内の全メッセージ**を取り出し、`TranslateMessage` と `DispatchMessage` に渡す（Multi-Viewport のドラッグ中の引っかかり防止）。`WM_QUIT` を見つけたら `true` を返し、`Framework::Update` が終了リクエスト(`endRequest_`)を立てる。

### `ConsumeResize(outWidth, outHeight)`

サイズ変更があったときだけ新サイズを返して `true`。フラグは読み取り時に下ろす。`Framework::Update` が `DirectXCommon::ResizeSwapChain` に渡す。

### `WindowProc(...)`

Windows から送られるメッセージを処理する静的メンバ関数。`USE_IMGUI` が定義されているビルドでは、まず `ImGui_ImplWin32_WndProcHandler` に渡し、ImGui が処理した場合はそこで終了する(`extern` 宣言も同じ `#ifdef USE_IMGUI` 内で、`ImGuiManager.h` を include している → [[ImGuiManager]])。

| メッセージ | 処理 |
|---|---|
| `WM_NCCREATE` | `CreateWindow` に渡した `this` を `GWLP_USERDATA` に保存し、以降のメッセージから `WinApp*` を引けるようにする |
| `WM_SIZE` | 最小化以外でサイズが変わったら `clientWidth_` / `clientHeight_` を更新し `isResized_ = true` |
| `WM_DESTROY` | `PostQuitMessage(0)` |
| その他 | `DefWindowProc` に委ねる |

### `Finalize()` / デストラクタ

`Finalize()` はウィンドウが存在する場合に `DestroyWindow` を呼び、ウィンドウクラスを登録解除する。デストラクタからも `Finalize()` が呼ばれるため、`Framework::Finalize` で明示的に呼び出した後にデストラクタが動いても、ハンドルを `nullptr` にしていることで同じ処理を重ねて行わない構造になっている。

### `ExportDump(EXCEPTION_POINTERS*)`

クラッシュ時の例外情報を受け取り、`./Dumps` フォルダに `.dmp` ファイルを出力する関数。`Framework::Initialize` で `SetUnhandledExceptionFilter(ExportDump)` に登録される。ファイル名は `年-月日-時分.dmp`（`%04d-%02d%02d-%02d%02d.dmp`）。`Dbghelp.lib` の `MiniDumpWriteDump` を利用する。

## Framework・シーンとの連携

- `Framework::Initialize` が `std::unique_ptr<WinApp>` で生成し、`Initialize()` を呼ぶ(タイトルは既定引数)。
- `DirectXCommon::Initialize` がスワップチェーン作成に `GetHwnd()` と `kWindowWidth` / `kWindowHeight` を使う。
- `GetHInstance()` と `GetHwnd()` は `Framework` が共有の [[Input]] を初期化するときに使う。[[TitleScene]] も `SceneContext` の `winApp` から取得して自前の `Input` を初期化する。
- メインループは `Framework::Run`。`Framework::Update` が `ProcessMessage()` を呼び、true なら終了リクエストを立てる。
- ループ終了後、`Framework::Finalize` が `Finalize()` を呼ぶ。

## 注意点

> [!warning]
> - × ボタンで閉じた場合、ウィンドウは `WM_CLOSE` の既定処理で既に破棄されているが、`hwnd_` は残っているため `Finalize()` がもう一度 `DestroyWindow` を呼ぶ（失敗するだけで、戻り値は見ていない）。
> - `Initialize()` 内の `RegisterClass` / `CreateWindow` などの戻り値は、現状では失敗確認を行っていない。
> - `ExportDump` は `CreateFileW` の失敗を確認していない。ファイル名が分単位なので、同じ分に再度クラッシュすると上書きされる。
