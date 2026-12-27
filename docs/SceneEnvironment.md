---
tags: [class, singleton, lighting, shadow, fog, water, shader]
file: Engine/3d/SceneEnvironment.h / Engine/3d/SceneEnvironment.cpp / Engine/shaders/Environment.hlsli / Engine/shaders/Shadow.VS.hlsl / Engine/shaders/Shadow.PS.hlsl / Engine/shaders/Sky.PS.hlsl / Engine/shaders/Atmosphere.PS.hlsl / Engine/shaders/Splash.hlsli / Engine/shaders/Splash.VS.hlsl / Engine/shaders/Splash.PS.hlsl
---

# SceneEnvironment

← [[00_Index]] | 関連: [[GameScene]] [[PalaceStage]] [[Player]] [[SceneLighting]] [[ModelDraw]] [[Object3d_PS]] [[RootSignatureとCBV対応表]] [[描画フロー]]

シーン全体の光と空気を担当する Singleton（エンジン層）。**影・空と森の背景・霧と光の筋・水面の波紋・水しぶき**をまとめて扱う。`SetEnabled(true)` のシーンだけで働き、[[TitleScene]] は従来の見た目のまま。

```mermaid
classDiagram
  class SceneEnvironment {
    +GetInstance()$ SceneEnvironment*
    +Initialize(dxCommon, srvManager, rootSignature, dxc...)
    +Finalize()
    +SetEnabled(enabled) / IsEnabled()
    +SetShadowBounds(center, radius)
    +SetWaterLevel(y)
    +Update(dt, sun)
    +Bind(commandList)
    +BeginShadowPass(view, projection, cameraPosition) / EndShadowPass()
    +DrawSky() / DrawAtmosphere() / DrawSplashes()
    +GetShadowPso(alphaCutout)
    +AddRipple(position, strength)
    +AddSplash(position, velocity, strength)
    +ClearWaterEffects()
    +DrawImGui()
    -data_ : EnvironmentData*
    -shadowMap_ : ComPtr~ID3D12Resource~
  }
  GameScene ..> SceneEnvironment
  PalaceStage ..> SceneEnvironment : 影の範囲・水面の高さ
  ModelDraw ..> SceneEnvironment : 影用PSO
```

## 描画の順番
```mermaid
flowchart TD
  A["BeginShadowPass<br/>影マップ(4096×4096)へ切り替え"] --> B["宮殿・植物・プレイヤーを深度だけ描く"]
  B --> C["EndShadowPass → Scene RT へ戻す"]
  C --> D["DrawSky<br/>空と森を画面全体に描く"]
  D --> E["通常のモデル描画"]
  E --> F["DrawAtmosphere<br/>Scene の深度を読み、霧と光の筋を重ねる"]
  F --> G["DrawSplashes<br/>水しぶきの粒"]
```
`DrawSky` が画面全体を塗るため、建物の隙間からクリア色（青）が見えない。

## 各機能の仕組み
| 機能 | シェーダー | 内容 |
|---|---|---|
| 影 | `Shadow.VS` / `Shadow.PS` | `Object3D.VS.hlsl` を `SHADOW_PASS` 付きで取り込み、植物の成長やスキニングも影に反映する。表面では 5×5 点を平均して輪郭をぼかす（`SampleShadowSoft`） |
| 木漏れ日 | `Shadow.PS` | `Material::translucency > 0` の葉に、太陽から見た平面上のノイズで穴を空ける。平面を揃えるので、葉が重なっても光が地面まで届く |
| 背景 | `Sky.PS` | `SampleBackdrop`: 空のグラデーション・太陽の光・3層の森。水面の反射にも同じ関数を使う |
| 霧と光の筋 | `Atmosphere.PS` | カメラから見える物までを64分割し、日の当たる区間だけ明るくする。手前18mまでは弱め、明るい側は抑えて白飛びを防ぐ |
| 波紋 | [[Object3d_PS]] | 最大32個。輪が約1.15m/sで広がり、3.2秒で消える |
| 水しぶき | `Splash.VS` / `Splash.PS` | 最大16個。1個につき320粒（うち36粒は霧状）。頂点バッファを使わず、粒の番号と経過時間から放物運動を計算する |

## 定数バッファ `EnvironmentData` (b5)
`Environment.hlsli` の同名構造体と同じ並び。変更するときは両方を直す。毎フレーム GPU の完了を待つ構成なので、バッファは1個だけ。

| 主な項目 | 既定値 |
|---|---|
| `ambientSky` / `ambientGround` | `(0.21, 0.265, 0.33)` / `(0.075, 0.09, 0.08)` |
| `hazeColor` / `fogDensity` / `fogHeightFalloff` | `(0.15, 0.21, 0.29)` / `0.010` / `0.012` |
| `shaftIntensity`（光の筋） | `0.85` |

太陽の向き・色・強さは [[SceneLighting]] の平行光源を使う。調整は Inspector の平行光源の欄（`DrawImGui`）で行う。

> [!warning] `Bind` は必ず呼ぶ
> `Object3D.PS.hlsl` が `b5` / `t1` を参照するため、機能を使わないシーンでも割り当てが必要。`MyGame::Draw` が `SetGraphicsRootSignature` の直後に呼んでいる。

> [!warning] 注意点
> - 粒の数は `SceneEnvironment.cpp` の `kSplashParticles` と `Splash.VS.hlsl` の `kParticles` の両方に書かれている。
> - 影と通常描画で宮殿・植物・プレイヤーを2回描く。計測例（Release・1280×720・RTX 4060 Laptop・植物あり）では、無効時 約21ms、有効時 約26ms。
> - [[ExtraModelManager]] の追加モデルは影を受けるが、落とさない。
> - Inspector での調整値は `save_data.json` に保存されない。
