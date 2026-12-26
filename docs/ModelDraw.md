---
tags: [class, model, draw]
file: ModelDraw.h / ModelDraw.cpp
---

# ModelDraw

← [[00_Index]] | 関連: [[ModelLoader]] [[BlendManager]] [[LightManager]] [[RootSignatureとCBV対応表]] [[描画フロー]]

OBJモデルを描くstaticクラス。コマンドリストとライトのリソースを静的に保持し、描画時に [[LightManager]] (`LightManger::Bind`) を通じて全ライト・カメラの定数バッファ(`b1`〜`b4`)をまとめてバインドする。

```mermaid
classDiagram
  class ModelDraw {
    +Initialize(cmdList, lightResource)$
    +Finalize()$
    +SetCommandList(cmdList)$
    +SetDirectionalLightResource(res)$
    +SetCameraPosition(cameraPos)$
    +PreDraw()$
    +PostDraw()$
    +Draw(model, transform, camera, overrideTex)$
    +Draw(model, overrideTex)$
    -sCommandList_$
    -sDirectionalLightResource_$
    -sCameraResource_$
    -sCameraData_$
  }
```

## 2つの Draw
| オーバーロード | WVP・カメラ座標 | 使われ方 |
|---|---|---|
| `Draw(model, overrideTex)` | **既に書き込まれた** `inst.wvpData` を使用（カメラ座標は直前に設定された `LightManger` 側を使用） | `GameScene` が `model->Draw()` で使用 |
| `Draw(model, transform, camera, overrideTex)` | `LightManger::SetCameraPosition(camera.GetTranslation())` を呼び、引数の Transform とカメラから `WVP` / `World` / `WorldInverseTranspose` を計算して全 instance に書き込む | 現状未使用 |

## instance ごとの描画手順
```mermaid
flowchart TD
  A{"visible && vertexCount>0 ?"} -->|No| Z["スキップ"]
  A -->|Yes| B["BlendManager::SetPipelineState(inst.blendMode)"]
  B --> C["テクスチャ決定<br/>override.ptr!=0 ならそれ、無ければ defaultSrvGpuHandle"]
  C --> D["CBV[0]=Material / CBV[2]=WVP / Table[3]=SRV"]
  D --> E["LightManger::Bind(sCommandList_)<br/>CBV[1]=DirectionalLight(b1) / CBV[4]=Camera(b2)<br/>CBV[5]=PointLight(b3) / CBV[6]=SpotLight(b4)"]
  E --> F["IASetVertexBuffers → DrawInstanced"]
```

- `Initialize` / `SetDirectionalLightResource` は渡された平行光源リソースを `LightManger::SetExternalDirectionalLightResource()` にも登録する
- `PreDraw` は `assert(sCommandList_)` のみ、`PostDraw` は空
- **OBJ側のPSO切替はここで行われる**(`inst.blendMode`)。つまり ImGui の OBJ Blend Mode はこの経路で効く
- ルートシグネチャ(`MyGame::Draw`)・ディスクリプタヒープ(`SrvManager::PreDraw`)・トポロジ(`DirectXCommon::PreDrawScene`)は設定済みの前提
- ※`ModelDraw.h` に宣言されている `Finalize()` / `SetCameraPosition()` / `sCameraResource_` / `sCameraData_` は `ModelDraw.cpp` に未定義・未使用（[[気づき・改善候補]]）