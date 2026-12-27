---
tags: [class, engine, lighting]
file: Engine/3d/LightManger.h / Engine/3d/LightManger.cpp
---

# LightManager (実装クラス名: `LightManger`)

← [[00_Index]] | 関連: [[SceneLighting]] [[Common構造体]] [[Object3d_PS]] [[RootSignatureとCBV対応表]] [[ModelDraw]] [[GameScene]] [[DebugCamera]] [[Framework]]

平行光源(`DirectionalLight`)・カメラ座標(`CameraForGPU`)・ポイントライト(`PointLight`)・スポットライト(`SpotLight`)の定数バッファを一元管理し、描画時の GPU バインドと ImGui 調整 UI を提供するシングルトンクラス。

> [!note] ファイル名・クラス名の表記
> ノート名は `LightManager` だが、実ファイル・クラス名は `LightManger` (`Manager` の `a` 抜け)。→ [[気づき・改善候補]]

## クラス図
```mermaid
classDiagram
  class LightManger {
    <<singleton>>
    +GetInstance()$ LightManger*
    +Initialize(device)
    +Finalize()
    +Bind(commandList)
    +DrawImGui(targetModel)
    +DrawPointLightImGui()
    +DrawSpotLightImGui()
    +SetLightColor / Direction / Intensity()
    +GetLightColor / Direction / Intensity / DirectionalLightResource()
    +SetExternalDirectionalLightResource(res)
    +SetPointLightColor / Position / Intensity / Radius / Decay()
    +GetPointLightColor / Position / Intensity / Radius / Decay / PointLightResource()
    +SetExternalPointLightResource(res)
    +SetSpotLightColor / Position / Intensity / Direction / Distance / Decay / CosAngle / CosFalloffStart()
    +GetSpotLightColor / Position / Intensity / Direction / Distance / Decay / CosAngle / CosFalloffStart / SpotLightResource()
    +SetExternalSpotLightResource(res)
    +SetCameraPosition(worldPosition)
    +GetCameraPosition()
    +SetDefaultLightingMode / GetDefaultLightingMode()
    +SetDefaultShininess / GetDefaultShininess()
    +ApplyMaterialSettings(model, lightingMode, shininess)
    -directionalLightResource_ / directionalLightData_ / externalLightResource_
    -cameraResource_ / cameraData_
    -pointLightResource_ / pointLightData_ / externalPointLightResource_
    -spotLightResource_ / spotLightData_ / externalSpotLightResource_
    -defaultLightingMode_ : int32_t = kLightingBlinnPhong
    -defaultShininess_ : float = 40.0f
  }
```

## ライティング方式 (`enum LightingMode`)
| 値 | enum名 | 方式 | 対象ライト |
|---|---|---|---|
| 0 | `kLightingNone` | ライティングなし | ― |
| 1 | `kLightingLambert` | Lambert 拡散反射 | `DirectionalLight` |
| 2 | `kLightingHalfLambert` | Half Lambert 拡散反射 | `DirectionalLight` |
| 3 | `kLightingPhong` | Half Lambert + Phong 鏡面反射 | `DirectionalLight` |
| 4 | `kLightingBlinnPhong` | Half Lambert + Blinn-Phong 鏡面反射 | `DirectionalLight` + `PointLight` + `SpotLight` 合算 |

「対象ライト」欄は `Object3D.PS.hlsl` で確認済み（モード 4 は `intensity > 0` のライトだけを合算する）。

> [!warning] モード 5（Water）は enum に無い
> `Object3D.PS.hlsl` と ImGui の Combo には `Water (5)` があるが、`LightingMode` には 0〜4 しか定義されていない。[[PalaceStage]] は数値 `5` を直接代入している。モード 5 でも 3 種類のライトすべてが使われる → [[Object3d_PS]]

## 定数バッファ・RootSignature対応・初期値
| リソース | RootIndex | レジスタ | C++構造体 / サイズ | 初期値 (`Initialize`) |
|---|---|---|---|---|
| 平行光源 | 1 | `b1` (Pixel) | `DirectionalLight` (32B) | color `(1,1,1,1)` / dir `(0,-1,0)` / intensity `1.0` |
| カメラ座標 | 4 | `b2` (Pixel) | `CameraForGPU` (16B) | worldPosition `(0, 0, -20)` / padding `0.0` |
| ポイントライト | 5 | `b3` (Pixel) | `PointLight` (48B) | color `(1,1,1,1)` / pos `(0,2,0)` / intensity `1.0` / radius `10.0` / decay `1.0` |
| スポットライト | 6 | `b4` (Pixel) | `SpotLight` (64B) | color `(1,1,1,1)` / pos `(2,1.25,0)` / intensity `4.0` / dir 正規化 `(-1,-1,0)` / distance `7.0` / decay `2.0` / `cosAngle = cos(60°)` / `cosFalloffStart = cos(45°)` |

構造体メンバー・オフセットの詳細は [[Common構造体]]、RootSignature 全体は [[RootSignatureとCBV対応表]]。

## ライフサイクルとバインド経路
```mermaid
flowchart TD
  I["Framework::Initialize<br/>LightManger::Initialize(device)<br/>(b1〜b4 定数バッファ生成)"] --> R["ModelDraw::Initialize<br/>SceneLightingのdirectionalLightResourceを<br/>SetExternalDirectionalLightResource() で登録"]
  R --> B1["GameScene::Draw / ModelDraw::Draw<br/>SetCameraPosition(activeCameraPos)"]
  B1 --> B2["LightManger::Bind(commandList)<br/>Slot 1(b1) / 4(b2) / 5(b3) / 6(b4) を一括セット"]
  B2 --> F["Framework::Finalize<br/>LightManger::Finalize()<br/>(Unmap / Reset / 外部ポインタnullptr化)"]
```

- 各ライト（`b1` / `b3` / `b4`）は `external*Resource_` が登録されている場合、内部バッファより**外部リソースを優先してバインド**する。

## スポットライトのバリデーション・安全性
フォールオフ計算 `saturate((cosAngle - gSpotLight.cosAngle) / (gSpotLight.cosFalloffStart - gSpotLight.cosAngle))` では、2 つの余弦が一致すると 0 除算になるため、C++ 側で以下のようにガードしている。

| 関数 / 箇所 | ガード内容 |
|---|---|
| `SetLightDirection` / `SetSpotLightDirection` | 長さ `> 1e-5f` で正規化。ゼロベクトル付近は `(0, -1, 0)` にフォールバック |
| `SetSpotLightIntensity` | `std::max(intensity, 0.0f)` |
| `SetSpotLightDistance` / `SetSpotLightDecay` | `std::max(..., 0.01f)` |
| `SetSpotLightCosAngle` | `[-1, 1 - 1e-4]` にクランプし、`cosFalloffStart > cosAngle`（最低 `1e-4` 差）を強制 |
| `SetSpotLightCosFalloffStart` | `[-1 + 1e-4, 1]` にクランプし、`cosFalloffStart > cosAngle`（最低 `1e-4` 差）を強制 |
| `DrawSpotLightImGui` | **度数法**スライダー（Angle: `1〜179°` / FalloffStart: `0〜178°`）で編集し、`falloffStartDeg <= angleDeg - 1.0°`（最低 `1°` 差）を維持してから `std::cos` 変換 |
| `Object3D.PS.hlsl` | 距離 `1e-5f`・`pow` 基底 `> 0.0f`・分母 `max(..., 1e-5f)`・`shininess >= 1.0f` の各ガード |

## ImGui UI
| 関数 | 用途・呼び出し元 |
|---|---|
| `DrawImGui(targetModel)` | **現状どこからも呼ばれていない**。平行光源・ポイントライト・スポットライト・カメラ座標表示・`LightingMode` / `Shininess` の一括調整 UI（`ApplyMaterialSettings` で反映） |
| `DrawPointLightImGui()` | [[GameSceneEditorUI]] の Inspector で `Point Light` 選択時に表示 |
| `DrawSpotLightImGui()` | [[GameSceneEditorUI]] の Inspector で `Spot Light` 選択時に表示（度数法スライダー＋`cosAngle` / `cosFalloffStart` 確認表示） |

### スポットライト単体の確認手順
1. `GameScene` の Hierarchy で `Directional Light` と `Point Light` を選び、それぞれの `Intensity` を `0` にする
2. 対象オブジェクト（`ForestCanal Palace (Static)` や `Added Models`）の `Lighting Mode` を `Blinn-Phong (4)` に切り替え、必要なら `Shininess` を `40` 程度に設定する
3. Hierarchy で `Spot Light` を選び、`Position` / `Direction` / `Distance` / `Decay` / `Angle (deg)` / `FalloffStart (deg)` を調整する

## 注意点
> [!warning]
> - `ModelDraw::Initialize()` が [[SceneLighting]] の平行光源リソースを外部リソースとして登録するため、`Bind()` は `SceneLighting` 側バッファを使用する。`LightManger::SetLightColor()` や `DrawImGui()` 内の平行光源 UI は内部バッファ (`directionalLightData_`) を編集する点に注意。
> - [[GameScene]] では [[SceneLighting]] が点光源・スポットライトの強さを 0 にする。使うときは Inspector で上げる。シーンを抜けても値は戻らない。
> - `ModelDraw::Finalize()` は `LightManger` 側の外部平行光源ポインタをクリアしない（そもそも未呼び出し）。`SceneLighting::Finalize()` で平行光源リソースを解放しても、`LightManger` には**解放済みリソースへの生ポインタが残る**。[[TitleScene]] は `LightManger::Bind()` を使わず、次の `GameScene::Initialize` で再登録されるため、現状は表面化しない。
> - `ApplyMaterialSettings` は **`model->instances` のみ更新**し、`model->mergedInstances` は更新しない（`DrawImGui` の現在値取得も `instances[0]` を参照）。
> - `Get*()` 系 getter は `directionalLightData_` 等の null チェックがないため、`Initialize()` 前や `Finalize()` 後の呼び出しに注意。
> - `PointLight` / `SpotLight` の各パラメータは現状 [[GameSceneSerializer]] の保存対象（`save_data.json`）に含まれていない。
> - 各ライトは現在 1 灯ずつの単体構成。複数ライト対応時は配列・`StructuredBuffer` 化が必要。
> - `LightManger` は typo だが、広範囲から参照されているためリネーム時は一括変更が必要 → [[気づき・改善候補]]