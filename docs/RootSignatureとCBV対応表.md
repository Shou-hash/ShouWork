---
tags: [shader, rootsignature, cbv]
---

# RootSignature と CBV 対応表

← [[00_Index]] | 関連: [[Framework]] [[LightManager]] [[ModelDraw]] [[Object3d_VS]] [[Object3d_PS]] [[PostProcessManager]] [[DebugDraw]] [[Particle]] [[描画フロー]]

`Framework::CreateRootSignature` で作る共通ルートシグネチャ (**計8スロット**)。`MyGame::Draw` が毎フレーム `SetGraphicsRootSignature` する（既存メモ由来）。`Particle` / `PostProcessManager` / `DebugDraw` はそれぞれ専用の RootSignature を持つ。

## 共通ルートシグネチャ（8スロット / `ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT`）
| Index | 種別 | 可視性 | レジスタ | HLSL | C++側 |
|---|---|---|---|---|---|
| 0 | CBV | PIXEL | `b0` | `gMaterial` | `inst.materialResource` 等 |
| 1 | CBV | PIXEL | `b1` | `gDirectionalLight` | `LightManger::Bind()`（外部登録があれば優先） |
| 2 | CBV | VERTEX | `b0` | `gTransformationMatrix` | `inst.wvpResource` 等 |
| 3 | DescriptorTable (SRV×1) | PIXEL | `t0` | `gTexture` | テクスチャ SRV ハンドル (`BaseShaderRegister=0`, `NumDescriptors=1`, `OFFSET_APPEND`) |
| 4 | CBV | PIXEL | `b2` | `gCamera` | `LightManger::Bind()`（`cameraResource_`） |
| 5 | CBV | PIXEL | `b3` | `gPointLight` | `LightManger::Bind()`（外部登録があれば優先） |
| 6 | CBV | PIXEL | `b4` | `gSpotLight` | `LightManger::Bind()`（外部登録があれば優先） |
| 7 | CBV (`ROOT_PARAMETER_TYPE_CBV`) | VERTEX | `b1` | `gSkinning` | `model->skinningResource`（無い場合は `ModelDraw::sDefaultSkinningResource_`） |
| - | StaticSampler | PIXEL | `s0` | `gSampler` | `MIN_MAG_MIP_LINEAR` / `WRAP` / `COMPARISON_FUNC_NEVER` / `MaxLOD = D3D12_FLOAT32_MAX` |

> [!tip] b0 / b1 が2つあるのは問題ない
> 頂点シェーダー (`b0`=WVP / `b1`=Skinning) とピクセルシェーダー (`b0`=Material / `b1`=DirectionalLight) は**可視性が別**なので衝突しない。

## 独自ルートシグネチャ ※既存メモ由来（C++ 未添付のため詳細要再確認）
| モジュール | 確認済みレジスタ | 備考 |
|---|---|---|
| [[PostProcessManager]] | `b0` / `t0` / `t1` | Bloom抽出・ブラー・合成用。詳細はコード再確認時に追記 |
| [[DebugDraw]] | `b0` (`row_major float4x4 gViewProjection`) | 描画後に復帰RSを指定可能 |
| [[Particle]] | Graphics / Compute 専用RS | 粒バッファ SRV/UAV (`u0`)・ヒットカウンタ UAV (`u1`) 等 |

## 描画時のセット (`ModelDraw::Draw` の実コードパターン)
```cpp
// モデル単位（ループ外）
LightManger::GetInstance()->SetCameraPosition(cameraPos);
LightManger::GetInstance()->Bind(sCommandList_); // [1], [4], [5], [6]
if (skinningCBV != 0 && skinningCBV != sLastSkinningCbv_) {
    sCommandList_->SetGraphicsRootConstantBufferView(7, skinningCBV);
    sLastSkinningCbv_ = skinningCBV;
}

// メッシュインスタンス単位
if (pso != sLastPso_) {
    sCommandList_->SetPipelineState(pso);
    sLastPso_ = pso;
}
if (drawTexHandle.ptr != sLastTexPtr_) {
    sCommandList_->SetGraphicsRootDescriptorTable(3, drawTexHandle);
    sLastTexPtr_ = drawTexHandle.ptr;
}
sCommandList_->SetGraphicsRootConstantBufferView(0, inst.materialResource->GetGPUVirtualAddress());
sCommandList_->SetGraphicsRootConstantBufferView(2, inst.wvpResource->GetGPUVirtualAddress());
sCommandList_->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
sCommandList_->DrawInstanced(inst.vertexCount, 1, 0, 0);
```