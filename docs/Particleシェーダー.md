---
tags: [shader, hlsl, particle]
file: Engine/shaders/Particle.CS.hlsl / Engine/shaders/Particle.VS.hlsl / Engine/shaders/Particle.PS.hlsl / Engine/shaders/Particle.hlsli
---
# Particleシェーダー

← [[00_Index]] | 関連: [[Particle]] / [[演出モードとEditor]] / [[RootSignatureとCBV対応表]] / [[マウスと竜巻の操作]]

## 役割
| ファイル | 役割 |
|---|---|
| CS | 全粒の生成(Emit)・1フレーム分の挙動(Step)・当たり判定・行列計算をGPUで実行 |
| VS | 粒のWVPで頂点変換。`pad` から **見た目の種類とシード** を取り出してPSへ |
| PS | モード0は従来のテクスチャ抜き（**`textureColor.a <= 0.01f` で `discard`**）。モード1〜5は **white1x1.png をベースにUVから形状・質感を生成**(砂煙のFBMノイズ、花びらの切れ込み、雨の筋、**六角形の雪結晶**、**HUDレティクル**、波紋リング、霧、稲妻 など) |
| hlsli | VS→PS 構造体。`mode : TEXCOORD1` と `seed : TEXCOORD2` |

## `pad` の符号化(重要)
粒の `pad` の **整数部 = 見た目の種類**、**小数部 = 粒ごとのシード**。

| 整数部 | 意味 |
|---|---|
| 0 | 従来演出(モード0) |
| 1 | 砂漠(煙 1.0〜1.45 / 砂粒 1.52〜1.97 / 堆積砂 1.05〜1.50) |
| 2 | 花びら(花びら 2.05〜2.45 / ボケ光 2.55〜2.95) |
| 3 | 雨 |
| 4 | 水しぶき |
| 5 | 水たまりの波紋 |
| 6 | 霧 |
| 7 | 稲妻 |
| 8 | 雪の結晶(六角形) |
| 9 | 綿雪・ボケ雪・積雪 |
| 10 | ダイヤモンドダスト |
| 11 | オーロラ |
| 12 | ネオンオーブ・走査光 |
| 13 | デジタルコードレイン |
| 14 | サイバーHUDレティクル |
| 15 | ワープリング |

## 粒の構造体フィールドの使い回し(`ParticleForGPU`)
| フィールド | モード1〜5での意味 |
|---|---|
| `scale.z` | 基準アルファ(`color.a = scale.z * fade`) |
| `position.z` | 画面モード: 粒ごとの固有値(落下速度・着地ライン・回転角など)/ **砂漠: 3DのZ座標** |
| `velocity.z` | 状態フラグ(0=飛翔 / 1=堆積 / **2=ブラックホール収束中(サイバー)**) |
| `pad` | 上記の種類+シード |

## 定数バッファ `ParticleCSConstant`(C++とHLSLで並びを完全一致させる)
- **従来**: `viewProjection` / `billboard` / `emitterPos` / `deltaTime` / `acceleration` / `maxParticles` / `fieldMin` / `fieldMax`
- **モード1〜5用**: `mode` `frame` `activeCount` `reset` / `screenW` `screenH` `mouseX` `mouseY` / `mouseRadius` `mouseForce` `mouseDown` `time` / `colorA` `colorB` / `sizeMin` `sizeMax` `lifeMin` `lifeMax` / `speedMin` `speedMax` `wind` `turbulence` / `stretch` `tornado` `mouseVelX` `mouseVelY`
- **モード0の当たり判定用**: `colliderSphereCenter` `colliderSphereRadius` / `colliderAABBMin` `particleRadius` / `colliderAABBMax` `restitution` / `groundY` `collisionFlags`(bit0=球, bit1=AABB, bit2=床)
- **砂漠のモデル当たり判定用**: `modelColliderCenter`(XZ)`modelColliderRadius` `modelColliderActive`
- **砂漠の3Dマウス用**: `desertMouseWorldPos` `desertMouseActive`

どちらか片方だけ変更すると値がずれる。追加・削除は必ず両方で(`float3` の後ろに `float` を置くと16バイトに収まる並びにしてある)。

## UAV(u0 / u1)
- `u0`: `RWStructuredBuffer<ParticleForGPU> gParticles`(粒の状態)
- **`u1`: `RWStructuredBuffer<uint> gHitCounter`**(衝突数。`InterlockedAdd` で加算。CPU側で毎フレーム0クリア→Readback)

## 主な関数(CS)
- **乱数・ノイズ**: `Hash` / `Rand`(フレームごとに変わる)/ `FixedRand`(粒固有)/ `Hash2D` / `Noise2D` / `SampleAirFlow`(2D気流)/ `SampleAirFlow3D`(3D気流)
- **層・地表**: `GetDesertLayer` / `GetPetalLayer` / `GetStormLayer` / `GetSnowLayer`（0〜15%: 遠景ボケ雪・冷気 / 15〜74%: 結晶・綿雪 / 残り: 積雪）/ `GetCyberLayer` / `GetDuneSurfaceY`(`Y3D`)/ `GetParticleDepositY`(`Y3D`)/ `GetPetalGroundY` / `GetSnowGroundY` / `GetCyberNeonColor`
- **当たり判定**: `Resolve3DCollision`(モード0。球・AABB・床。反発係数と色変化、ヒット数加算)/ `ApplyDesertModelCollision`(砂漠。プレイヤーの球との衝突・押し戻し・反射・巻き上げ)
- **マウス**: `ApplyMouse`（モード2〜5共通・放射状の押しのけ＋任意の浮き上がり）/ `ApplyDesertMouse3D`（接線方向成分 `tangent * side` の渦を含む）/ `ApplyMouseToSettledSand` / `ApplyMouseToSettledPetals` / `ApplyMouseToSettledSnow`
- **スペース(竜巻など)**: `ApplyTornado`(砂漠)/ `ApplyPetalTornado`（花びらの渦）/ `ApplyStormTornado`(稲妻の放電粒子を含む)/ `ApplySnowAuroraAndDiamondDust`(オーロラのカーテン・ダイヤモンドダスト)/ `ApplyCyberBlackHole`(収束・回転リング・事象の地平面スキャナー)
- **生成・更新**: `Emit`(モードごとに層ごとの初期値)/ `Step`(1フレーム分。画面外で `true` を返して作り直し)/ `main`(モードごとの色・回転・フェードを仕上げて行列を計算)

## 注意
- 砂漠(モード1)は3Dワールド単位で動く。C++側 `Particle::Update` が、サイズ(×0.022)・速度(×0.016)・マウス半径などを**ワールド単位に換算**して渡している。
- `CompileShader` は dxc が警告を1つでも出すと `assert(false)` で止まる(HLSLの警告=クラッシュ)。エラー文は VS の「出力」ウィンドウ。
- CS の Update は **コマンドリストが開いている間**(`PreDraw` 後)に呼ぶ。シーンの `Draw` の中で実行する（現在は Particle 自体が未使用 → [[Particle]]）。