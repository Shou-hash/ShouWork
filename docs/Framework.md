---
tags: [class, engine, framework]
file: Engine/base/Framework.h / Engine/base/Framework.cpp / MyGame.h / MyGame.cpp / main.cpp
---

# Framework / MyGame

← [[00_Index]] | 関連: [[SceneManager]] [[BaseTransition]] [[ImGuiManager]] [[SrvManager]] [[LightManager]] [[PostProcessManager]] [[DebugDraw]] [[DebugConsole]] [[Time]] [[初期化フロー]] [[フレームループ]] [[描画フロー]]

ゲーム全体の骨組み。**エンジン層の `Framework`** と、それを継承する**アプリ層の `MyGame`** に分かれている。`main.cpp` は `std::make_unique<MyGame>()` → `game->Run()` だけの最小構成（`WinMain` 内で `std::unique_ptr<Framework>` として保持する）。

```mermaid
classDiagram
  class Framework {
    <<abstract>>
    +Initialize() virtual
    +Finalize() virtual
    +Update() virtual
    +Draw() virtual = 0
    +IsEndRequest() virtual
    +Run()
    #winApp_ : unique_ptr~WinApp~
    #dxCommon_ : unique_ptr~DirectXCommon~
    #srvManager_ : unique_ptr~SrvManager~
    #imguiManager_ : unique_ptr~ImGuiManager~
    #input_ : unique_ptr~Input~
    #gamePad_ : unique_ptr~DirectInput~
    #sound_ : Sound*
    #dxcUtils_ / dxcCompiler_ / dxcIncludeHandler_
    #rootSignature_
    #sceneContext_ : SceneContext
    #sceneFactory_ : unique_ptr~AbstractSceneFactory~
    -CreateRootSignature()
    -endRequest_ : bool
  }
  class MyGame {
    +Initialize() override
    +Draw() override
  }
  MyGame --|> Framework
```

`Draw` が純粋仮想関数なので、`Framework` 単体ではインスタンスを作れない(継承必須)。

## Run
```
Initialize();
while (true) { Update(); if (IsEndRequest()) break; Draw(); }
Finalize();
```

## Framework::Initialize の順序
1. `CoInitializeEx(0, COINIT_MULTITHREADED)` / `SetUnhandledExceptionFilter(ExportDump)`
2. [[WinApp]] → `DirectXCommon`
3. [[SrvManager]] → `dxCommon_->InitializeSceneRenderTarget(srvManager_.get())`
4. [[TextureManager]] → [[LightManager]] (`LightManger::GetInstance()->Initialize(dxCommon_->GetDevice())`)
5. [[ImGuiManager]] (`USE_IMGUI` 未定義のビルドでは中身が空)
6. DXC (`dxcUtils_` / `dxcCompiler_` / `dxcIncludeHandler_`)
7. `CreateRootSignature()` (**計11スロット** → 下記テーブル / [[RootSignatureとCBV対応表]])
8. `Engine/Shaders/Object3D.VS.hlsl` (`vs_6_0`) / `Engine/Shaders/Object3D.PS.hlsl` (`ps_6_0`) を `CompileShader` → [[BlendManager]]`::Initialize(..., kSceneColorFormat, DXGI_FORMAT_D24_UNORM_S8_UINT)` → [[SceneEnvironment]]`::Initialize` → [[EffectRenderer]]`::Initialize` → [[ScreenEffect]]`::Initialize`
9. `Time::Initialize()`
10. [[PostProcessManager]]`::Initialize(dxCommon_, srvManager_, dxcUtils_, dxcCompiler_, dxcIncludeHandler_)` → `dxCommon_->SetSceneDisplaySrvHandle(PostProcessManager::GetInstance()->GetOutputSrvHandle())`
11. [[DebugDraw]]`::Initialize(dxCommon_, dxcUtils_, dxcCompiler_, dxcIncludeHandler_)`
12. `input_` (`Input`) → `gamePad_` (`DirectInput`) → `sound_` (`Sound::GetInstance()->Initialize()`)
13. `sceneContext_` を組み立てる（初期化子リストで基盤 7 項目を入れた後に `input` / `gamePad` / `sound` を代入 → [[SceneManager]]）
14. `DebugConsole::LogInfo("Framework initialized (Input / GamePad / Sound ready).")`

### CreateRootSignature（計11スロット + StaticSampler 2個）
| スロット | 用途 | 種別 | レジスタ / 可視性 |
|---|---|---|---|
| `[0]` | Material | CBV | `b0` / Pixel |
| `[1]` | DirectionalLight | CBV | `b1` / Pixel |
| `[2]` | TransformationMatrix | CBV | `b0` / Vertex |
| `[3]` | Texture SRV | DescriptorTable (1枠) | `t0` / Pixel |
| `[4]` | Camera | CBV | `b2` / Pixel |
| `[5]` | PointLight | CBV | `b3` / Pixel |
| `[6]` | SpotLight | CBV | `b4` / Pixel |
| `[7]` | SkinningBuffer | CBV | `b1` / Vertex |
| `[8]` | Environment | CBV | `b5` / 全シェーダー |
| `[9]` | 影マップ | DescriptorTable (1枠) | `t1` / Pixel |
| `[10]` | Scene の深度 | DescriptorTable (1枠) | `t2` / Pixel |

StaticSampler は `s0` / Pixel（`MIN_MAG_MIP_LINEAR` / `WRAP` / `COMPARISON_FUNC_NEVER` / `MaxLOD = D3D12_FLOAT32_MAX`）と、影の比較用の `s1` / Pixel（範囲外は影なし）。

## Framework::Update
1. `winApp_->ProcessMessage()` が true なら `endRequest_ = true; return;`（余計な ImGui フレームを回さない）
2. リサイズ追従 (`winApp_->ConsumeResize(newW, newH)` → `dxCommon_->ResizeSwapChain(newW, newH)`)
3. `Time::Update()` → `DebugDraw::GetInstance()->Clear()`
4. `imguiManager_->Begin()` → `if (input_) input_->Update()` → `if (gamePad_) gamePad_->Update()` → `SceneManager::GetInstance()->Update()` → `imguiManager_->End()`

## Framework::Finalize
`BlendManager::Finalize` → **`if (dxCommon_) dxCommon_->WaitForGPU()`** → `SceneManager::Finalize` → `ModelLoader::Finalize` → `LightManger::Finalize` → `ScreenEffect::Finalize` → `EffectRenderer::Finalize` → `SceneEnvironment::Finalize` → `PostProcessManager::Finalize` → `DebugDraw::Finalize` → `sceneFactory_.reset()` → `imguiManager_->Finalize` → `TextureManager::Finalize` → `if (dxCommon_) dxCommon_->Finalize` → `winApp_->Finalize` → `gamePad_.reset()` → `input_.reset()` → `sound_ = nullptr` → `CoUninitialize`

> [!warning] 終了順・未呼び出し・リサイズ伝搬
> - **`BlendManager::Finalize()` が `dxCommon_->WaitForGPU()` より前に呼ばれている**。GPU が PSO を参照中の破棄を避けるなら `WaitForGPU()` を先頭へ移動する方が安全。
> - `Sound::Finalize()` は [[Sound]] に実装済みだが、ここではコメントのみで未呼び出し（`sound_ = nullptr` のみ）。
> - `ModelDraw::Finalize()` もどこからも呼ばれないため、[[ModelDraw]] の静的なダミー SkinningBuffer はプロセス終了まで残る。
> - `rootSignature_` / `dxcUtils_` / `dxcCompiler_` / `dxcIncludeHandler_`（いずれも `ComPtr`）は `Finalize()` で `Reset()` されず、`Framework` のデストラクタで解放される。つまり `dxCommon_->Finalize()` と `CoUninitialize()` より後の解放になる。
> - `ResizeSwapChain()` はスワップチェーンとメイン用深度バッファのみ再生成しており、オフスクリーン Scene RT / 深度や `PostProcessManager` へのリサイズ伝搬は `Framework::Update()` にも `ResizeSwapChain()` にも含まれない。

## MyGame(アプリ層)
| 関数 | 内容 |
|---|---|
| `Initialize` | `Framework::Initialize()` → `sceneFactory_ = std::make_unique<SceneFactory>(sceneContext_)` → `SceneManager` へ `SetSceneContext` / `SetSceneFactory` / `SetTransition(std::make_unique<DefaultFadeTransition>())` を登録 → `ChangeSceneImmediate("TITLE")` で演出なし初回起動 |
| `Draw` | `USE_IMGUI` 有効時は下記のオフスクリーン＋ポストプロセス＋ImGui＋独立ウィンドウ描画、`USE_IMGUI` 未定義（Release）時はバックバッファへの最終合成を実行 |

### MyGame::Draw（`#ifdef USE_IMGUI`）
1. **オフスクリーン描画パス(3Dシーン・背景・パーティクル)**
   - `dxCommon_->PreDrawScene()` → `srvManager_->PreDraw()` → `SetGraphicsRootSignature(rootSignature_.Get())` → `SceneEnvironment::Bind` → `SceneManager::GetInstance()->Draw()` → `dxCommon_->PostDrawScene()`
1.5. **ポストプロセスパス(Bloom / ACES / Vignette / 色調補正)**
   - `PostProcessManager::GetInstance()->ExecuteToOffscreen(dxCommon_->GetCommandList(), dxCommon_->GetSceneRawSrvHandle())`
2. **バックバッファ描画パス(メインウィンドウのImGui)**
   - `dxCommon_->PreDraw()` → `srvManager_->PreDraw()` → `imguiManager_->Draw(false)` → `dxCommon_->PostDraw()`（コマンド実行・Present・GPU同期/60FPS固定）
3. **独立OSウィンドウ描画パス(Multi-Viewport)**
   - `imguiManager_->DrawPlatformWindows()`（メイン側のScene描画＆バリア遷移が完了済みなので安全）

### MyGame::Draw（`#else` Release ビルド・ImGui なし）
1. オフスクリーン描画（`PreDrawScene` → `srvManager_->PreDraw()` → `SetGraphicsRootSignature` → `SceneEnvironment::Bind` → `SceneManager::Draw()` → `PostDrawScene`）
2. Bloom 準備: `PostProcessManager::GetInstance()->PrepareBloom(cmdList, dxCommon_->GetSceneRawSrvHandle())`
3. バックバッファへ最終合成: `PreDraw` → `srvManager_->PreDraw()` → `PostProcessManager::GetInstance()->ExecuteToCurrentRenderTarget(cmdList, dxCommon_->GetSceneRawSrvHandle(), dxCommon_->GetBackBufferWidth(), dxCommon_->GetBackBufferHeight())` → `PostDraw`

## 層と依存の向き
| 層 | クラス |
|---|---|
| エンジン層(汎用) | `Framework` / [[SceneManager]] / `BaseScene` / [[BaseTransition]] / `AbstractSceneFactory` / `ImGuiManager` / `SrvManager` / `ContentBrowserPanel` / [[LightManager]] / `PostProcessManager` / `DebugDraw` / `DebugConsole` / `Time` など |
| アプリ層(ゲーム固有) | `MyGame` / `SceneFactory` / `TitleScene` / [[GameScene]] / カスタムTransition(今後追加) |

アプリ層 → エンジン層の依存だけ。`Framework` は `MyGame` も各シーンも include しない(依存性逆転)。

> [!note] 現在の配置
> `Framework` は `Engine/base/`（`#include` の表記は `Engine/Base/`）、`MyGame` / `SceneFactory` / [[TitleScene]] / [[GameScene]] は `.slnx` と同じ階層。`main.cpp` も同じ階層にある。