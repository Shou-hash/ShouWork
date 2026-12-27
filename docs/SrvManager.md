---
tags: [class, directx12, srv]
file: Engine/base/SrvManager.h / Engine/base/SrvManager.cpp
---

# SrvManager

← [[00_Index]] | 関連: [[Framework]] [[ImGuiManager]] [[Particle]] [[PostProcessManager]] [[TextureManager]] [[RootSignatureとCBV対応表]]

SRV(CBV_SRV_UAV)ヒープの一括管理。**テクスチャ・パーティクルのStructuredBuffer・ImGui・SceneオフスクリーンRT・PostProcessが同じヒープを共有する**。

| 項目 | 内容 |
|---|---|
| ヒープ | `kMaxSRVCount = 2048`・shader visible |
| `Allocate()` | 空きindexがあれば再利用、なければ `useIndex++`(`assert(CanAllocate())` で上限を検査) |
| `CanAllocate()` | 空きindexがある、または `useIndex < kMaxSRVCount` なら `true` |
| `Free(index)` | indexを返却(`freeIndices` キュー) |
| `GetCPU/GPUDescriptorHandle(index)` | index番目のハンドル |
| `CreateSRVforTexture2D` / `CreateSRVforStructuredBuffer` | SRV作成 |
| `CreateUAVforStructuredBuffer` | UAV作成([[Particle]]用) |
| `PreDraw()` | `SetDescriptorHeaps` |
| `SetGraphicsRootDescriptorTable(rootIdx, srvIdx)` | テーブルをバインド |
| `GetDescriptorHeap()` | ヒープの生ポインタ(ImGuiが使う) |

使用者: [[TextureManager]] / `DirectXCommon`（SceneオフスクリーンRT・Scene 深度）/ [[SceneEnvironment]]（影マップ）/ [[Particle]]（UAV 2枠・SRV 1枠）/ [[PostProcessManager]] / [[ImGuiManager]]（フォントSRV）/ [[SceneLighting]]（白テクスチャ。`Resources/white1x1.png` が無い場合のみ直接確保）。

`Free(index)` の呼び出し確認済み箇所: `Particle` デストラクタ（3枠）、`SceneLighting::Finalize`（メモリ生成した白テクスチャ）、`PostProcessManager::Finalize`。

> [!warning] 未整理
> `DirectXCommon` 側にも旧 `srvDescriptorHeap_` / `srvIndexCounter_` が残っているが、現在のSRV確保は `SrvManager` 経由に統一されている。`DirectXCommon::PreDraw` が旧ヒープをセットし、直後の `SrvManager::PreDraw` が上書きする。
> `Free(index)` は二重解放を検査しない。同じ index を2回返すと、別々のリソースに同じスロットが割り当てられる。