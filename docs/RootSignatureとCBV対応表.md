---
tags: [shader, rootsignature, cbv]
---

# RootSignature と CBV 対応表

← [[00_Index]] | 関連: [[Framework]] [[LightManager]] [[ModelDraw]] [[Object3d_VS]] [[Object3d_PS]] [[PostProcessManager]] [[DebugDraw]] [[Particle]] [[描画フロー]] [[SceneEnvironment]]

`Framework::CreateRootSignature` で作る共通ルートシグネチャ (**計11スロット**)。`MyGame::Draw` が毎フレーム `SetGraphicsRootSignature` する。`Particle` / `PostProcessManager` / `DebugDraw` はそれぞれ専用の RootSignature を持つ。

## 共通ルートシグネチャ（11スロット / `ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT`）
| Index | 種別 | 可視性 | レジスタ | HLSL | C++側 |
|---|---|---|---|---|---|
| 0 | CBV | PIXEL | `b0` | `gMaterial`（[[ScreenEffect]] では `gScreen`） | `inst.materialResource` 等 |
| 1 | CBV | PIXEL | `b1` | `gDirectionalLight` | `LightManger::Bind()`（外部登録があれば優先） |
| 2 | CBV | VERTEX | `b0` | `gTransformationMatrix`（[[EffectRenderer]] では `gEffect`） | `inst.wvpResource` 等 |
| 3 | DescriptorTable (SRV×1) | PIXEL | `t0` | `gTexture` | テクスチャ SRV ハンドル (`BaseShaderRegister=0`, `NumDescriptors=1`, `OFFSET_APPEND`) |
| 4 | CBV | PIXEL | `b2` | `gCamera` | `LightManger::Bind()`（`cameraResource_`） |
| 5 | CBV | PIXEL | `b3` | `gPointLight` | `LightManger::Bind()`（外部登録があれば優先） |
| 6 | CBV | PIXEL | `b4` | `gSpotLight` | `LightManger::Bind()`（外部登録があれば優先） |
| 7 | CBV (`ROOT_PARAMETER_TYPE_CBV`) | VERTEX | `b1` | `gSkinning` | `model->skinningResource`（無い場合は `ModelDraw::sDefaultSkinningResource_`） |
| 8 | CBV | ALL | `b5` | `gEnv` | `SceneEnvironment::Bind()` |
| 9 | DescriptorTable (SRV×1) | PIXEL | `t1` | `gShadowMap` | `SceneEnvironment::Bind()`（影マップ） |
| 10 | DescriptorTable (SRV×1) | PIXEL | `t2` | `gSceneDepth` | `SceneEnvironment::Bind()`（Scene の深度。`Atmosphere.PS.hlsl` だけが使う） |
| - | StaticSampler | PIXEL | `s0` | `gSampler` | `MIN_MAG_MIP_LINEAR` / `WRAP` / `COMPARISON_FUNC_NEVER` / `MaxLOD = D3D12_FLOAT32_MAX` |
| - | StaticSampler | PIXEL | `s1` | `gShadowSampler` | 影の比較用。`COMPARISON_MIN_MAG_LINEAR_MIP_POINT` / `BORDER`（白）/ `LESS_EQUAL` |

> [!tip] b0 / b1 が2つあるのは問題ない
> 頂点シェーダー (`b0`=WVP / `b1`=Skinning) とピクセルシェーダー (`b0`=Material / `b1`=DirectionalLight) は**可視性が別**なので衝突しない。

## 独自ルートシグネチャ
| モジュール | ルートパラメータ | サンプラー |
|---|---|---|
| [[PostProcessManager]] | `[0]` CBV `b0` (PS) / `[1]` SRV `t0` (PS) / `[2]` SRV `t1` (PS) | `s0` Linear / Clamp |
| [[DebugDraw]] | `[0]` CBV `b0` (VS)。描画後に復帰RSを指定可能 | なし |
| [[Particle]] Graphics | `[0]` CBV `b0` (PS) / `[1]` SRV `t0` (VS・粒バッファ) / `[2]` SRV `t0` (PS・テクスチャ) | `s0` Linear / Wrap |
| [[Particle]] Compute | `[0]` CBV `b0` / `[1]` UAV `u0`（粒）/ `[2]` UAV `u1`（ヒット数） | なし |

> [!note] TitleScene は共通 RS に直接バインドする
> [[TitleScene]] は [[ModelDraw]] / `LightManger` を使わず、`[0]`〜`[7]` を自分で設定する。`[4]` `[5]` `[6]` はゼロ埋め 256B のダミー、`[7]` は `useSkinning = 0` のダミー。`[8]`〜`[10]` は `MyGame::Draw` が全シーン共通で設定する。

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