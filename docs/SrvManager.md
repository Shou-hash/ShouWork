---
tags: [class, directx12, srv]
file: SrvManager.h / SrvManager.cpp
---

# SrvManager

← [[00_Index]] | 関連: [[Framework]] [[ImGuiManager]] [[Particle]] [[PostProcessManager]] [[TextureManager]] [[RootSignatureとCBV対応表]]

SRV(CBV_SRV_UAV)ヒープの一括管理。**テクスチャ・パーティクルのStructuredBuffer・ImGui・SceneオフスクリーンRT・PostProcessが同じヒープを共有する**。

| 項目 | 内容 |
|---|---|
| ヒープ | `kMaxSRVCount = 512`・shader visible |
| `Allocate()` | 空きindexがあれば再利用、なければ `useIndex++`(上限 `assert`) |
| `Free(index)` | indexを返却(`freeIndices` キュー) |
| `GetCPU/GPUDescriptorHandle(index)` | index番目のハンドル |
| `CreateSRVforTexture2D` / `CreateSRVforStructuredBuffer` | SRV作成 |
| `PreDraw()` | `SetDescriptorHeaps` |
| `SetGraphicsRootDescriptorTable(rootIdx, srvIdx)` | テーブルをバインド |
| `GetDescriptorHeap()` | ヒープの生ポインタ(ImGuiが使う) |

使用者: [[TextureManager]] / `DirectXCommon`（SceneオフスクリーンRT）/ [[Particle]]（UAV 2枠・SRV 1枠）/ [[PostProcessManager]] / [[ImGuiManager]]（フォントSRV）/ [[GameScene]]（白テクスチャ）。

`Free(index)` の呼び出し確認済み箇所: `Particle` デストラクタ（3枠）、`GameScene::Finalize`（白テクスチャ）、`PostProcessManager::Finalize`。

> [!warning] 未整理
> `DirectXCommon` 側にも旧 `srvDescriptorHeap_` / `srvIndexCounter_` が残っているが、現在のSRV確保は `SrvManager` 経由に統一されている。