---
tags: [class, directx12, utility, assimp]
file: Engine/base/DirectXCommon.h / Engine/base/DirectXCommon.cpp
---

# DirectXCommon 関数群

← [[00_Index]] | 関連: [[Framework]] [[OBJ読み込みフロー]] [[テクスチャアップロード]] [[DebugConsole]] [[BlendManager]] [[Common構造体]] [[描画フロー]]

同じヘッダに `DirectXCommon` クラス本体（下記）と**自由関数の集まり**がある。この表は自由関数。

> [!warning] 未使用の重複・シグネチャ不一致
> - `LoadTexture` / `CreateTextureResource` / `UploadTextureData` は、現在のテクスチャ読込では **[[TextureManager]] 側の同名関数が使われ、ここのものは呼ばれない**。
> - `LoadMaterialTemplateFile` も `LoadModelFile` の Assimp 移行により未使用。`GetCPU/GPUDescriptorHandle` はクラス内部の RTV/DSV 計算で使用。
> - **`UploadTextureData` の引数型不一致**: [[Common構造体|Common.h]] は `ID3D12Resource*` だが、`DirectXCommon.h/.cpp` は `Microsoft::WRL::ComPtr<ID3D12Resource>` になっている。

## 自由関数一覧
| 関数 | 役割 | メモ |
|---|---|---|
| `CreateDescriptorHeap(device,type,num,shaderVisible)` | ヒープ生成 | `ComPtr<ID3D12DescriptorHeap>` を返す |
| `Log(os,msg)` / `Log(msg)` | ログ出力 | `OutputDebugStringA` ＋ `DebugConsole::GetInstance()->AddLogAutoLevel(msg, false)` |
| `CompileShader(path,profile,...)` | DXC で HLSL コンパイル | 下記 |
| `CreateBufferResource(device,size)` | **UPLOAD ヒープ**の 1D バッファ (`GENERIC_READ`) | CBV / VB 用 |
| `LoadTexture(path)` | WIC 読込 + ミップ生成 | `WIC_FLAGS_FORCE_SRGB` / `TEX_FILTER_SRGB` (⚠未使用) |
| `CreateTextureResource(device,metadata)` | **DEFAULT ヒープ**のテクスチャ (`COPY_DEST`) | ⚠未使用 |
| `CreateDepthStenciTextureResource` | Depth 用 (**`D32_FLOAT`**) | 綴り `Stenci` / ⚠未使用（クラス本体は `D24_UNORM_S8_UINT`） |
| `GetCPU/GPUDescriptorHandle(heap,size,index)` | index 番目のハンドル計算 | クラス内 RTV/DSV 計算で使用 |
| `LoadModelFile(dir,file)` | **Assimp** で OBJ/glTF/GLB → `ModelData` | 下記詳細・[[OBJ読み込みフロー]] |
| `LoadObjFile(dir,file)` | `LoadModelFile` へのラッパー | ⚠未使用（[[ModelLoader]] は `LoadModelFile` を直接呼ぶ） |
| `LoadMaterialTemplateFile(dir,file)` | MTL → `MaterialData` | 最初の `map_Kd` のみ（⚠現在未使用） |
| `UploadTextureData(ComPtr,mip,device,cmdList)` | GPU コピー方式の転送 | 中間 `UPLOAD` リソースを `ComPtr` で返す（⚠未使用） |

### `LoadModelFile` (Assimp) の主な仕様
- **インポートフラグ**: `aiProcess_FlipWindingOrder | aiProcess_FlipUVs | aiProcess_Triangulate | aiProcess_GenNormals | aiProcess_LimitBoneWeights`
- **右手系→左手系（X 反転）変換**:
  - `ConvertAiMatrixToLH`: 転置後に `(r == 0) != (c == 0)` の要素を符号反転（$S M^T S$）。
  - `ReadNode` / アニメキーフレーム: `translate = (-x, y, z)`、`rotate = NormalizeQuat(x, -y, -z, w)`、`scale = (x, y, z)`。
- **マテリアル・テクスチャ**: `AI_MATKEY_BASE_COLOR` / `aiTextureType_BASE_COLOR` を優先し、無ければ `DIFFUSE` へフォールバック。埋め込みテクスチャ（`filePath + "#" + texPath`）は圧縮バイナリ or RGBA8 展開を保持。外部テクスチャは `baseDir/rawPath` → `baseDir/filename` → `baseDir/textures/filename` を探索。
- **メッシュ・スキン**: ボーンありはローカル空間のまま上位 4 ウェイトを降順抽出・正規化（`jointIndex >= kMaxBones(256)` は警告スキップ）。ボーンなしは `globalTransform` を適用し、`det < 0`（鏡映）時に面頂点順を `2 - i` へ反転・法線を 3×3 逆転置変換。
- **アニメーション**: `mTicksPerSecond == 0.0` は `25.0` を仮定して秒換算。読込失敗・メッシュ無しはログ後に `assert(false)`。

## CompileShader の引数
```
-E main -T <profile> -Zi -Qembed_debug -Od -Zpr
```
| オプション | 意味 |
|---|---|
| `-E main` | エントリポイント名 |
| `-T` | `vs_6_0` / `ps_6_0` / `cs_6_0` |
| `-Zi -Qembed_debug` | デバッグ情報を埋め込み |
| `-Od` | 最適化なし |
| `-Zpr` | **行列を row-major で扱う** → [[Object3d_VS]] の `mul(vector, matrix)` と対応 |

エラー文字列が空でなければ `Log` して `assert(false)`（**警告でも止まる**）。

## DirectXCommon クラス(要約)
| 関数 | 内容 |
|---|---|
| `Initialize(winApp)` | FPS固定 → Device (`_DEBUG` 時は **DebugLayer + GPU-Based Validation 有効**、`HIGH_PERFORMANCE` アダプタ、FL `12_2→12_1→12_0`) → Command → SwapChain (`R8G8B8A8_UNORM`, 2枚, `FLIP_DISCARD`, `DXGI_MWA_NO_ALT_ENTER`) → RTV (**3個**: SwapChain 2 + Scene 1) / SRV (**128個**) → Depth/DSV (**2個**: Main + Scene, `D24_UNORM_S8_UINT`) → Fence |
| `InitializeSceneRenderTarget(srvManager)` | `sceneRenderTarget_` を **`kSceneColorFormat`（`R16G16B16A16_FLOAT`）** で作成（初期 `PIXEL_SHADER_RESOURCE`, クリア `{0.1,0.25,0.5,1.0}`）。明るさ 1 を超える色を保持し、[[PostProcessManager]] で画面用に変換する。Scene 深度は `R24G8_TYPELESS` で作り、DSV（`D24_UNORM_S8_UINT`）と SRV（`R24_UNORM_X8_TYPELESS`）の両方を持つ |
| `PreDrawScene()` / `PostDrawScene()` | `PIXEL_SHADER_RESOURCE <-> RENDER_TARGET` バリア遷移。Viewport/Scissor は固定 `WinApp::kWindowWidth × kWindowHeight` |
| `BindSceneRenderTarget()` | 描画先・Viewport・Scissor を Scene RT に戻す（影の描画後など） |
| `BeginSceneDepthRead()` / `EndSceneDepthRead()` | Scene 深度をシェーダーから読める状態にする / 書き込みへ戻す。`GetSceneDepthSrvHandle()` で参照する → [[SceneEnvironment]] |
| `GetSceneSrvHandle()` / `GetSceneRawSrvHandle()` / `SetSceneDisplaySrvHandle(h)` | `sceneDisplaySrvHandleGPU_` 設定済みなら `GetSceneSrvHandle()` はそちら（ポストプロセス出力）を返す |
| `PreDraw()` / `PostDraw()` | `PRESENT <-> RENDER_TARGET` 遷移。Viewport/Scissor は `backBufferWidth_/Height_`。`PostDraw` で `Close` → `Execute` → `Present(1,0)` → **毎フレーム Fence 完了待機** → `UpdateFixFPS()`（`1/65s` より早いときだけ、`yield` ループで `1/60s` まで待つ。60Hz では垂直同期に任せる） → Allocator/List リセット |
| `ResizeSwapChain(w, h)` | 0 または同サイズなら無視。`WaitForGPU()` 後、SwapChain 2枚と Main 深度のみ再生成（**Scene RT / 深度はリサイズしない**） |
| `GetBackBufferWidth()` / `GetBackBufferHeight()` | バックバッファ現在サイズ |
| `WaitForGPU()` / `Finalize()` | Fence 完了待機 / `WaitForGPU()` 後に `fenceEvent_` クローズ |
| `GetDevice` / `GetCommandList` / `GetCommandQueue` / `GetSwapChainResourcesNum` | 基盤 getter 群（`SwapChainResourcesNum` = 2） |
| `GetSrvDescriptorHeap` / `GetDescriptorSize` / `GetSrvIndexCounter` | 旧 SRV ヒープ関連 |

> [!warning] 確認ポイント
> - 旧 SRV ヒープ（**128 個**）は残っているが SRV の確保には使われない。テクスチャ・ImGui・Scene RT・PostProcess 等は [[SrvManager]] の 2048 枠を共有する。
> - 単一 `commandAllocator_` を毎フレーム Fence 待機で再利用しているため CPU/GPU 並列実行は行われていない。

`Framework` が `unique_ptr<DirectXCommon>` で所有 → [[Framework]]