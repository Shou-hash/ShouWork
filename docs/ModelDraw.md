---
tags: [class, model, draw]
file: Engine/3d/ModelDraw.h / Engine/3d/ModelDraw.cpp
---

# ModelDraw

← [[00_Index]] | 関連: [[ModelLoader]] [[BlendManager]] [[LightManager]] [[RootSignatureとCBV対応表]] [[描画フロー]] [[SceneEnvironment]]

OBJ / glTF モデルを描くstaticクラス。コマンドリストとライトのリソースを静的に保持し、描画時に [[LightManager]] (`LightManger::Bind`) を通じて全ライト・カメラの定数バッファ(`b1`〜`b4`)をまとめてバインドする。PSO・テクスチャ・SkinningBuffer は前回と違うときだけ設定する（ステートキャッシュ）。

```mermaid
classDiagram
  class ModelDraw {
    +Initialize(cmdList, lightResource)$
    +Finalize()$
    +SetCommandList(cmdList)$
    +SetDirectionalLightResource(res)$
    +SetCameraPosition(cameraPos)$
    +PreDraw()$
    +SetShadowPass(enabled)$
    +PostDraw()$
    +Draw(model, transform, camera, overrideTex)$
    +Draw(model, transform, view, projection, cameraPos, overrideTex)$
    +Draw(model, overrideTex)$
    -sCommandList_$
    -sDirectionalLightResource_$
    -sCameraResource_ / sCameraData_$
    -sDefaultSkinningResource_ / sDefaultSkinningData_$
    -sLastPso_ / sLastTexPtr_ / sLastSkinningCbv_$
  }
```

## 3つの Draw
| オーバーロード | WVP・カメラ座標 | 使われ方 |
|---|---|---|
| `Draw(model, transform, view, projection, cameraPos, overrideTex)` | 引数の Transform と行列から `WVP` / `World` / `WorldInverseTranspose` を計算し、`LightManger::SetCameraPosition(cameraPos)` も呼ぶ | [[PalaceStage]] / [[Player]] |
| `Draw(model, transform, camera, overrideTex)` | `DebugCamera` から行列と位置を取り出し、上の行列版へ委譲 | 現状未使用 |
| `Draw(model, overrideTex)` | **既に書き込まれた** `inst.wvpData` を使用（カメラ座標は直前に設定された `LightManger` 側を使用） | [[ExtraModelManager]] |

## 描画手順
```mermaid
flowchart TD
  S{"model が null または allHidden ?"} -->|Yes| Z["return（0ドローコール）"]
  S -->|No| L["描画リストを選ぶ<br/>useMergedDraw かつ mergedInstances あり → mergedInstances<br/>それ以外 → instances"]
  L --> M["モデル単位で1回だけ<br/>LightManger::Bind: CBV[1] / [4] / [5] / [6]<br/>SkinningBuffer: CBV[7]（変更時のみ）"]
  M --> A{"inst.visible && vertexCount>0 ?"}
  A -->|No| N["次の instance"]
  A -->|Yes| W["行列版のみ: キャッシュと比較し<br/>変化した行列だけ wvpData へ書く"]
  W --> B["PSO = GetPipelineState(blendMode, doubleSided, alphaCutout)<br/>変更時のみ SetPipelineState"]
  B --> C["テクスチャ決定（変更時のみ Table[3]）<br/>override.ptr!=0 ならそれ、無ければ defaultSrvGpuHandle"]
  C --> D["CBV[0]=Material / CBV[2]=WVP"]
  D --> F["IASetVertexBuffers → DrawInstanced"]
```

- `Initialize` / `SetDirectionalLightResource` は渡された平行光源リソースを `LightManger::SetExternalDirectionalLightResource()` にも登録する
- `PreDraw` は `assert(sCommandList_)` → `TRIANGLELIST` を設定 → ステートキャッシュ3種をリセット。`PostDraw` は空
- **モデル側のPSO切替はここで行われる**(`inst.blendMode` / `doubleSided` / `alphaCutout`)。つまり ImGui の Blend Mode はこの経路で効く
- `SetShadowPass(true)` の間は、行列版 `Draw` が [[SceneEnvironment]] の影用 PSO を使い、水面などの半透明（`blendMode` が `None` 以外で `alphaCutout` でもない物）を飛ばす
- `model->skinningResource` が無いモデルには、`EnsureDefaultSkinningBuffer` が作る `useSkinning = 0`・単位行列のダミーを slot 7 に渡す
- ルートシグネチャ(`MyGame::Draw`)・ディスクリプタヒープ(`SrvManager::PreDraw`)は設定済みの前提

## 行列キャッシュ（行列版 Draw）
| `inst.useLocalMatrix` | World | 再計算の条件 |
|---|---|---|
| `false` | `transform` のワールド行列（モデル内で1回だけ計算して共有） | 基準ワールド行列または `view × projection` が前回と違う |
| `true` | `inst.localMatrix × transform` のワールド行列 | 上記に加えて `inst.localMatrixDirty` |

法線用の逆転置行列は、無名名前空間の `MakeInverseTranspose3x3`（3×3 余因子・`double`、`|det| < 1e-24` なら単位行列）で求める。同じ計算が [[SceneModelUtils]] と [[Player]] にも重複している。

> [!warning] 注意点
> - **同じ `Model` を1フレームに別の Transform で複数回描けない**。WVP の定数バッファが instance ごとに1つだけなので、GPU が読む時点では最後に書いた値になる。
> - ステートキャッシュは `ModelDraw` の外での変更を検知できない。[[Sprite]] など別の描画を挟んだ後は `PreDraw()` を呼び直す。
> - `Finalize()` は定義済みだが**どこからも呼ばれていない**。`LightManger` 側の外部ライト登録も解除しない。
> - `sCameraResource_` / `sCameraData_` は確保されず、実質未使用。カメラ座標は `LightManger` が持つ。
