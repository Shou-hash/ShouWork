---
tags: [class, singleton, lighting, shadow, fog, water, shader]
file: Engine/3d/SceneEnvironment.h / Engine/3d/SceneEnvironment.cpp / Engine/shaders/Environment.hlsli / Engine/shaders/Shadow.VS.hlsl / Engine/shaders/Shadow.PS.hlsl / Engine/shaders/Sky.PS.hlsl / Engine/shaders/Atmosphere.PS.hlsl / Engine/shaders/Splash.hlsli / Engine/shaders/Splash.VS.hlsl / Engine/shaders/Splash.PS.hlsl
---

# SceneEnvironment

← [[00_Index]] | 関連: [[GameScene]] [[PalaceStage]] [[Player]] [[SceneLighting]] [[ModelDraw]] [[Object3d_PS]] [[RootSignatureとCBV対応表]] [[描画フロー]]

シーン全体の光と空気を担当する Singleton（エンジン層）。**影・空と森の背景・霧と光の筋・水面の波紋・水しぶき・視界を塞ぐ葉の消去**をまとめて扱う。`SetEnabled(true)` のシーンだけで働き、[[TitleScene]] は従来の見た目のまま。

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
    +SetCamera(view, projection, cameraPosition)
    +BeginStaticShadowPass() bool / EndStaticShadowPass()
    +InvalidateStaticShadow()
    +BeginShadowPass() / EndShadowPass()
    +SetLeafClearing(center, radius, viewTarget, viewRadius)
    +DrawSky() / DrawAtmosphere() / DrawSplashes()
    +GetShadowPso(alphaCutout)
    +AddRipple(position, strength)
    +AddSplash(position, velocity, strength)
    +ClearWaterEffects()
    +DrawImGui()
    -data_ : EnvironmentData*
    -shadowMap_ / staticShadowMap_ : ComPtr~ID3D12Resource~
  }
  GameScene ..> SceneEnvironment
  PalaceStage ..> SceneEnvironment : 影の範囲・水面の高さ
  ModelDraw ..> SceneEnvironment : 影用PSO
```

## 描画の順番
```mermaid
flowchart TD
  S["SetCamera"] --> Q{"BeginStaticShadowPass<br/>宮殿・植物・光に変化あり？"}
  Q -->|Yes| P["宮殿・植物を staticShadowMap_ へ描く<br/>→ EndStaticShadowPass"]
  Q -->|No| A
  P --> A["BeginShadowPass<br/>staticShadowMap_ を shadowMap_ へコピー"]
  A --> B["プレイヤーの影を重ねて描く"]
  B --> C["EndShadowPass → Scene RT へ戻す"]
  C --> D["DrawSky<br/>空と森を画面全体に描く"]
  D --> E["通常のモデル描画"]
  E --> F["DrawAtmosphere<br/>Scene の深度を読み、霧と光の筋を重ねる"]
  F --> G["DrawSplashes<br/>水しぶきの粒"]
```
`DrawSky` が画面全体を塗るため、建物の隙間からクリア色（青）が見えない。

## 影の使い回し
宮殿と植物は普段動かないため、その影は `staticShadowMap_`（4096×4096）に一度だけ描いて使い回す。描き直すのは次のときだけ。
- 光の向き・影の範囲が変わったとき（`lightViewProj` を比較）
- `InvalidateStaticShadow()` が呼ばれたとき。[[PalaceStage]] が、植物の成長中・配置の変更・メッシュの表示や切り抜き設定の変更を見つけて呼ぶ

> [!note] 効果（GPU時間の計測例: Release・1280×720・RTX 4060 Laptop・植物あり）
> | | 変更前 | 変更後 |
> |---|---|---|
> | 影 | 約12.6ms | 約0.6ms（植物の成長中は約4.7ms） |
> | シーン全体 | 約24ms | 約2.2〜2.5ms（成長中は約6.5ms） |
>
> 頂点を GPU 専用メモリへ移した効果（→ [[ModelLoader]]）も含む。

## 視界を塞ぐ葉の消去
`SetLeafClearing` で指定した範囲の葉（`translucency > 0` の素材）を [[Object3d_PS]] が点描のように間引いて消す。幹・枝と影は残る。[[GameScene]] が毎フレーム設定する。

| 範囲 | 形 | 使う場面 |
|---|---|---|
| `leafClearCenter` / `leafClearRadius` | プレイヤーを中心とする球（最大 6m） | Skill2 の発動から着地まで。半径をなめらかに増減する |
| `leafViewTarget` / `leafViewRadius` | カメラから注視点までの筒（半径 0.9m） | 追従カメラ中は常に |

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
> - 宮殿や植物の形を変える処理を足すときは、`InvalidateStaticShadow()` も呼ばないと古い影が残る。
> - [[ExtraModelManager]] の追加モデルは影を受けるが、落とさない。
> - Inspector での調整値は `save_data.json` に保存されない。
