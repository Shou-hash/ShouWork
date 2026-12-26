---
tags: [class, imgui, editor]
file: Engine/2d/ImGuiManager.h / Engine/2d/ImGuiManager.cpp
---

# ImGuiManager

← [[00_Index]] | 関連: [[Framework]] [[SceneManager]] [[SrvManager]] [[GameScene]] [[DebugConsole]] [[WinApp]]

ImGui（**`v1.93.1-docking`**）の初期化・フレーム受付・DockSpace 管理・Multi-Viewport（独立 OS ウィンドウ切り出し）・描画・終了をまとめたクラス。`Framework` が所有する。コピー・ムーブ禁止。

## 設定・スタイル (`Initialize`)
| 項目 | 設定値 |
|---|---|
| DPI 対応 | `ImGui_ImplWin32_EnableDpiAwareness()` |
| `ConfigFlags` | `NavEnableKeyboard` / `NavEnableGamepad` / `DockingEnable` / `ViewportsEnable` |
| Docking 詳細 | `ConfigDockingWithShift = false`（Shift なしでドラッグ分割・タブ化） |
| Viewport 詳細 | `ConfigViewportsNoTaskBarIcon = true` / `ConfigViewportsNoAutoMerge = false` |
| 保存ファイル | `io.IniFilename = "imgui_editor_layout.ini"` |
| スタイル | `StyleColorsDark()` / `TabRounding = 4.0f` / `FrameRounding = 3.0f` / `DockingSeparatorSize = 3.0f`（Viewport 有効時は `WindowRounding = 0.0f`, `WindowBg.w = 1.0f`） |
| DX12 `InitInfo` | `NumFramesInFlight = dxCommon->GetSwapChainResourcesNum()` / `RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM` / `DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT` |

## 主要メソッド
| 関数 | 呼ばれる場所 | 内容 |
|---|---|---|
| `Initialize(winApp, dxCommon, srvManager)` | `Framework::Initialize` | Context 生成（Docking / Viewports 有効化）→ `ImGui_ImplWin32_Init` → `ImGui_ImplDX12_Init(&initInfo)` |
| `Begin()` | `Framework::Update` | `ImGui_ImplDX12_NewFrame` / `ImGui_ImplWin32_NewFrame` / `ImGui::NewFrame` |
| `BeginUnityDockSpace(forceResetLayout = false)` | 互換用ラッパー | `UnityDefault` で `BeginEditorDockSpace` を呼ぶ (static) |
| `BeginEditorDockSpace(menuBarCallback, forceResetLayout, preset)` | `BaseScene::BeginEditorFrame` | メニューバー統合型 DockSpace を構築。`DockBuilderGetNode` で保存配置を先に確認し、初回または強制リセット時のみ分割構築 (static) |
| `SaveLayoutToDisk()` | `BaseScene` の Layout メニュー | `io.IniFilename` へ現在のレイアウトを手動保存 (static) |
| `End()` | `Framework::Update`（シーン更新後） | `ImGui::Render`（描画データ作成のみ） |
| `Draw(bool renderPlatformWindows = true)` | `MyGame::Draw`（`PostDraw` 直前） | `SetDescriptorHeaps` → `ImGui_ImplDX12_RenderDrawData`。Multi-Viewport を別パスで描く場合は `false` を渡す |
| `DrawPlatformWindows()` | `MyGame::Draw`（`PostDraw` 直後） | `UpdatePlatformWindows()` → `RenderPlatformWindowsDefault()`（メインの CommandList 実行後が安全） |
| `Finalize()` | `Framework::Finalize` | `ImGui_ImplDX12_Shutdown` → `ImGui_ImplWin32_Shutdown` → `DestroyContext` → `allocatedSrvMap_.clear()` |

## DockSpace・レイアウトプリセット (`EditorLayoutPreset`)
全プリセットに **`"Console"`** パネルが含まれる。

| プリセット | 分割とドッキング先 |
|---|---|
| `UnityDefault` | 上 `7%`=`Toolbar` / 左 `22%`=`Hierarchy` / 右 `25%`=`Inspector` / 下 `28%`=`Content Browser`・`Console` / 中央=`Scene`・`Dear ImGui Demo` |
| `WideEditor` | 上 `7%`=`Toolbar` / 右 `30%`=`Inspector`・`Hierarchy` / 下 `25%`=`Content Browser`・`Console`・`Dear ImGui Demo` / 左=`Scene` |
| `FocusScene` | 右 `26%`=`Toolbar`・`Hierarchy`・`Inspector`・`Content Browser`・`Console`・`Dear ImGui Demo` / 中央=`Scene` |

## SRV
`InitInfo.SrvDescriptorHeap` は [[SrvManager]] のヒープ。`AllocContext`（`SrvManager*` と `allocatedSrvMap_` のポインタ）を `UserData` に渡し：
- **`SrvDescriptorAllocFn`**: `Allocate()` でインデックス確保 → CPU/GPU ハンドル返却 → `allocatedSrvMap_[gpu_handle.ptr] = index` に記録。
- **`SrvDescriptorFreeFn`**: `allocatedSrvMap_` から `gpu_handle.ptr` を検索し、**`ctx->srv->Free(it->second)` でスロットを返却**してマップから削除（旧メモの「何もしない」から更新済み）。

## USE_IMGUI (Release での無効化)
- `ImGuiManager.h` が `USE_IMGUI` のときだけ `externals/DebugTxt/imgui*.h` を include。**ImGui を使うファイルは必ず `ImGuiManager.h` を include** し、使用箇所を `#ifdef USE_IMGUI` で囲む。
- `USE_IMGUI` 未定義のビルドでは各関数が空になる（`renderPlatformWindows` 等は `(void)` で警告回避）。
- `DirectXGame.vcxproj` で `USE_IMGUI` を定義しているのは Debug / Development のみ。[[WinApp]] の `ImGui_ImplWin32_WndProcHandler` も `USE_IMGUI` で囲まれている。`ImguiCode.h/.cpp` は廃止。
- DPI 対応（`ImGui_ImplWin32_EnableDpiAwareness()`）はウィンドウ生成前の `WinApp::Initialize` でも呼ばれる。

> [!warning] Release も `DebugTxt.lib` をリンクしている
> 以前は Release から除外していたとメモしていたが、現在の `DirectXGame.vcxproj` は Debug / Release / Development の3構成すべてで `AdditionalDependencies` に `DebugTxt.lib` を含む。