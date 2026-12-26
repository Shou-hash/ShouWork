---
tags: [class, rendering, particle, directx12, compute, collision]
file: Engine/base/Particle.h / Engine/base/Particle.cpp / Engine/shaders/Particle.CS.hlsl / Engine/shaders/Particle.VS.hlsl / Engine/shaders/Particle.PS.hlsl / Engine/shaders/Particle.hlsli
---

# Particle

← [[00_Index]] | 関連: [[SrvManager]] [[描画フロー]] [[用語集]] [[演出モードとEditor]] [[Particleシェーダー]] [[マウスと竜巻の操作]]

**GPU(Compute Shader)パーティクル**。粒の生成・移動・当たり判定・行列計算をすべて Compute Shader が行い、描画は1回の `DrawInstanced(頂点数, kNumMaxInstance)` で全粒をまとめて描く。

> [!warning] 現在はどのシーンからも使われていない
> `Common.h` が include しているだけで、`Particle` を生成しているコードは無い。[[GameScene]] は責務分離の際に `sceneMode_` ごと Particle を手放した。以下の `GameScene` に関する記述は、組み込まれていた当時の設計メモとして残している。再び使う場合は `Initialize` / `Update` / `Draw` の呼び出しをシーン側に追加する。

> [!note] 旧実装からの変化
> - 以前は CPU の `std::list` で最大100粒を更新していた → **GPUバッファに粒の状態が常駐**(最大 **10240** 粒)。CPU は定数バッファを書くだけ。
> - 以前は板ポリ(6頂点)だけ → **3Dモデル `Resources/particle/particle.obj` をインスタンス描画**できる(読み込めなければ板ポリにフォールバック)。
> - 演出モードは 0〜3 → **0〜5**(雪景色・サイバーパンクを追加)。※`GameScene` 側の `sceneMode_ == 6`(World) では `Particle` にモード `0` が渡される。

## 演出モード
| mode | 名前 | 空間 | 内容 | 背景 |
|---|---|---|---|---|
| 0 | Default | 3D | **3Dモデル粒子** + 球/AABB/床の当たり判定 + 加速フィールド | 描かない(従来のモデル群が出る) |
| 1 | Desert | **3Dワールド** | 砂煙・砂塵・飛翔砂・堆積砂。プレイヤーモデルと衝突、マウスは3D位置へ変換 | **描かない**(プレイヤーモデル+粒のみ) |
| 2 | Spring Petals | 画面ピクセル | 花びら | 単色背景 |
| 3 | Night Storm | 画面ピクセル | 霧・霧雨・豪雨・波紋・稲妻 | 単色背景 |
| 4 | Snowscape | 画面ピクセル | 雪の結晶・綿雪・積雪・ダイヤモンドダスト・オーロラ | 単色背景 |
| 5 | Cyberpunk | 画面ピクセル | ネオンオーブ・コードレイン・HUDレティクル・ワープリング・電脳ブラックホール | 単色背景 |

詳細 → [[演出モードとEditor]] / 操作 → [[マウスと竜巻の操作]]

## データ構造
| 型 | 内容 |
|---|---|
| `ParticleForGPU` | `WVP` / `World` / `color` / `position` / `currentTime` / `velocity` / `lifeTime` / `scale` / `padding`(HLSL側は `pad`)。GPU上の1粒 |
| `ParticleCSConstant` | CS用の定数バッファ。カメラ行列・時間・マウス・プリセット値・竜巻フラグ・**当たり判定**・**砂漠のモデル/マウス** → [[Particleシェーダー]] |
| `ParticlePreset` | モード1〜5の調整値(色・サイズ・寿命・速度・風・マウス影響・ブレンド) → [[演出モードとEditor]] |
| `ParticleCollider` | **モード0の当たり判定設定**: 球(`Sphere`)/ AABB / 床(`groundY`)、`particleRadius`、`restitution`(反発係数)、`useSphere` `useAABB` `useGround` |
| `Emitter` / `AccelerationField` | モード0だけで使う(`emitter_.transform.translate` が発生位置、加速フィールドが領域内の粒を加速)。`Emitter::count` / `frequency` は未使用 |

## 主なメンバー
- `kNumMaxInstance = 10240`
- `model_`(`Resources/particle/particle.obj`)/ `vertexBuffer_`(板ポリのフォールバック)
- `particleBufferResource_`(DEFAULTヒープ・UAV可)/ `uavIndex_` / `srvIndex_` / `hasDescriptors_`
- **当たり判定ヒット数**: `hitCountBufferResource_`(GPU・UAV u1)/ `hitCountZeroResource_`(0クリア用)/ `hitCountReadbackResource_`(CPUで読む)/ `hitCountUavIndex_` / `collisionHitCount_`
- `csConstantResource_` / `csConstantData_`
- `computeRootSignature_` / `computePipelineState_`、`rootSignature_` / `pipelineState_`(加算)/ `pipelineStateAlpha_`(通常α)
- `presets_[6]`(0番は未使用)/ `mode_` / `reset_` / `frame_` / `time_` / `flash_`
- `mouseX_` `mouseY_` `prevMouseX_` `prevMouseY_` `mouseDown_` `tornado_`
- 砂漠用: `desertModelColliderCenter_` / `Radius_` / `Active_`(プレイヤーモデルの円)、`desertMouseWorldPos_` / `desertMouseActive_`(マウスの3D位置)
- `hotReload_` / `lastWriteTime_`

## 処理の流れ
### `Initialize(device, srvManager, dxc...)`
1. `CreateRootSignatureAndPSO`(描画用)と `CreateComputePipeline`(CS用)
2. **`Model::CreateFromOBJ("particle", true)`** で粒用の3Dモデルを読み込む
3. 板ポリ(6頂点)のフォールバック頂点バッファ、Material CBV(白・ライティングなし)、CS定数バッファ
4. 粒バッファ(`sizeof(ParticleForGPU) * 10240`)を作り、[[SrvManager]] から **UAV と SRV の2枠**
5. **当たり判定ヒットカウンタ**: 4バイトのGPUバッファ + 0クリア用アップロードバッファ + Readbackバッファを作り、3枠目のUAV(u1)を確保
6. `InitDefaultPresets` → `LoadPresets("particle_presets.json")`(読めなければ既定値で `SavePresets`)

### デストラクタ
UAV / SRV / ヒットカウンタUAV の**3枠**を [[SrvManager]] へ `Free`。

### `Update(commandList, view, projection)`
1. **前フレームのヒット数を Readback バッファから読む**(GPU→CPUは1フレーム遅れ)
2. 約30フレームに1回 `CheckHotReload`
3. `time_` 加算、**マウス速度**(±4000 px/s にクランプ)
4. `SetDescriptorHeaps`
5. 定数バッファ更新
   - **モード0・1**: `view * projection` とビルボード行列(3D)
   - モード2〜5: 画面ピクセル→クリップ空間の行列(z=0.5固定)、ビルボードは単位行列
   - **砂漠(1)は3Dワールド単位に換算**(サイズ×0.022、速度×0.016、マウス半径×0.022 など)
   - プリセット値・マウス・`tornado`・`reset`・**コライダー**・**砂漠のモデル円/マウス3D位置**を書く
   - 稲光(嵐): 通常は低頻度、竜巻中は高頻度で強く光る
6. ヒットカウンタを 0 クリア(コピー+バリア)
7. バリア → `Dispatch((10240+1023)/1024 = 10, 1, 1)` → バリア
8. ヒットカウンタを Readback バッファへ `CopyBufferRegion`

### `Draw(commandList, textureHandle = {})`
PSO選択(モード0=加算 / 他=プリセットの `additive`)→ Particle専用 RootSignature → Root[0]=Material CBV / [1]=粒バッファ SRV(頂点シェーダー用)。
- **`model_` が読み込めていれば**: モデルの各 instance ごとに、`textureHandle` が空なら **モデル自身のマテリアルのテクスチャ(`defaultSrvGpuHandle`)** を使い、`DrawInstanced(inst.vertexCount, 10240)`。
- 読み込めなければ板ポリ: `DrawInstanced(6, 10240)`。

> [!tip] `textureHandle` の使い分け
> モード0は引数を省略(`particle.obj` のマテリアルの `circle.png`)。モード1〜5は白テクスチャ(`whiteTextureHandle`)を渡し、形状はPSがUVから生成する。

### 公開API
| 関数 | 内容 |
|---|---|
| `SetMode(int)` | 0〜5。値が変わると `reset_` を立て、マウス速度の履歴もリセット |
| `SetMouse(x, y, down)` | 画面ピクセル(1280×720基準) |
| `SetTornado(bool)` | スペースキー押下中(モードごとに別の特殊演出) |
| `GetBackground()` | 背景色。砂嵐の霞み・竜巻中の変化・稲光を反映 |
| `SetCollider` / `GetCollider` / `SetColliderSphere` / `SetColliderAABB` | モード0の当たり判定設定 |
| `GetCollisionHitCount()` | 前フレームの衝突数 |
| `CheckCollisionSphere` / `CheckCollisionSphereAABB` | **CPU側の単体判定**(球vs球、球vsAABB。押し戻しベクトルも返せる) |
| `SetDesertModelCollider(center, radius, active)` | 砂漠: プレイヤーモデルの円(XZ平面) |
| `SetDesertMouseWorld(pos, active)` | 砂漠: マウスの3D位置 |
| `LoadPresets` / `SavePresets` | `particle_presets.json`(5エントリ) |
| `DrawImGui()` | モード0=従来項目+**3D Particle Collision パネル** / モード1〜5=Editor |

## シェーダーとの連携
- `Particle.CS.hlsl`: `RWStructuredBuffer<ParticleForGPU>`(u0)・`RWStructuredBuffer<uint>`(u1・ヒット数)・`ConstantBuffer`(b0)。**行列まで計算して書き戻す** → [[Particleシェーダー]]
- `Particle.VS.hlsl`: `StructuredBuffer<ParticleForGPU>`(t0)を `SV_InstanceID` で読む。`pad` から **見た目の種類(整数部)とシード(小数部)** を取り出してPSへ
- `Particle.PS.hlsl`: モード0は従来(テクスチャ×色、**`textureColor.a <= 0.01f` は `discard`**)。モード1〜5は white1x1 をベースに UV から形状を生成
- `Particle.hlsli`: 入出力・`Material`・`ParticleForGPU` の共有定義

## 注意点
> [!warning]
> - **Update は `PreDraw` の後(コマンドリストが開いている間)に呼ぶ**。`GameScene::Draw` の先頭で実行している
> - `ParticleCSConstant`(C++)と HLSL の `cbuffer` は**並びを手で一致**させている。片方だけ変えると値がずれる
> - 時間は `1/60` 固定で進む
> - 描画時に RootSignature を Particle 専用に切り替える。後に別の描画をするなら `SetGraphicsRootSignature(rootSignature_)` で戻す
> - ヒット数は Readback で **1フレーム遅れ**。`Map` を毎フレーム行う(粒数は4バイト1つだけなので軽い)
> - 加算ブレンド(モード0)は **カリングなし・深度書き込みなし**。モード1〜5は通常αに切替可能
> - `Particle.CS.hlsl` は約1700行。dxc の警告が1つでもあると `CompileShader` の `assert(false)` で止まる → [[気づき・改善候補]]
> - PSO の `RTVFormats[0]` は `R8G8B8A8_UNORM_SRGB` だが、Scene RT の RTV は `R8G8B8A8_UNORM` で一致していない → [[DirectXCommon関数群]]
> - `Draw` はプリミティブトポロジを設定しない。呼び出し側で `TRIANGLELIST` にしておく
> - 稲光の抽選は `std::rand` を使う。RT の α は書き込みマスク RGB と `ZERO` / `ONE` で保護している