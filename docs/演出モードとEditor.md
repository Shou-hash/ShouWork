---
tags:
  - particle
  - editor
  - json
aliases:
  - Particle Editor
  - 演出モード
---
# 演出モードとEditor

← [[00_Index]] | 関連: [[Particle]] / [[Particleシェーダー]] / [[マウスと竜巻の操作]] / [[背景と白テクスチャ]] / [[nlohmann_json]]

> [!warning] 現在の GameScene には組み込まれていない
> `sceneMode_`・`worldModel_`・`playerModel_`・Particle Editor は責務分離後の [[GameScene]] に無い。モード0〜5の実装は [[Particle]] とシェーダーに残っているため、再び使うときの設計メモとして残す。

`GameScene` の `sceneMode_` で演出を切り替える。実体は `Particle::SetMode()`(0〜5)。モード6(`World`)では `GameScene` 側で `worldModel_` のみを描画し、`Particle` には `0` を渡す。


## モード一覧
| mode | 名前 | キー | 空間 | モデル | 背景 | 内容 |
|---|---|---|---|---|---|---|
| 0 | Default | 1 | 3D | OBJ群・平面・球・スプライト | なし | **3Dモデル粒子**(`particle.obj`)+ 球/AABB/床の当たり判定 + 加速フィールド |
| 1 | Desert | 2 | **3Dワールド** | **playerのみ** | **描かない** | 砂煙・砂塵・飛翔砂・堆積砂。プレイヤーに当たると押し戻し・巻き上げ |
| 2 | Spring Petals | 3 | 画面ピクセル | なし | 単色 | 遠景ボケ光・舞う花びら・地面に積もる花びら |
| 3 | Night Storm | 4 | 画面ピクセル | なし | 単色 | 霧・霧雨・豪雨・水しぶき・波紋・稲妻・稲光 |
| 4 | Snowscape | 5 | 画面ピクセル | なし | 単色 | 遠景ボケ雪・雪の結晶・綿雪・積雪・ダイヤモンドダスト・オーロラ |
| 5 | Cyberpunk | 6 | 画面ピクセル | なし | 単色 | ネオンオーブ・コードレイン・HUDレティクル・ワープリング・電脳ブラックホール |
| 6 | World | 7 | 3D | **`worldModel_` のみ** | **描かない** | `worldModel_` を単独描画して `return`（`Particle` にはモード `0` を渡す） |

- モード2〜5は **モデルを描かず**、背景([[背景と白テクスチャ]])と演出が使うリソースだけを描く。
- 砂漠(1)だけは**3Dワールド空間**で動き、背景の板は描かない(`playerModel_` と粒だけ)。
- モード6(World)は `worldModel_` だけを描き、背景もパーティクルも描かない。
- 切替: ImGui の `Scene Mode (1-7)` コンボ、または **1〜7キー**。`SetMode` で値が変わると `reset_` が立ち、全粒が作り直される。
- モード2〜5の投影行列は `Particle::Update` 内で自前生成(ピクセル座標→クリップ空間、z=0.5固定、背景は z=0.99)。モード0・1は `view × projection`。

## 層構造(粒の番号の割合で層を決める)
| モード | 層 |
|---|---|
| 砂漠 | 0〜16% 巨大砂煙 / 〜40% 砂塵の帯 / 〜74% 飛翔砂粒 / 残り 地面の堆積砂 |
| 花びら | 0〜16% 遠景(ボケ光+大きな花びら) / 〜72% 舞う花びら / 残り 地面の絨毯 |
| 嵐 | 0〜10% 低空の霧 / 〜45% 奥の霧雨 / 残り 手前の豪雨(+水しぶき・波紋・稲妻) |
| 雪景色 | **0〜15% 遠景のボケ雪・冷気 / 15〜74% 空中の結晶・綿雪 / 残り 地面に積もる雪原**(+ダイヤモンドダスト・オーロラ) |
| サイバーパンク | 0〜14% 遠景ネオンオーブ・走査光 / 〜72% デジタルコードレイン / 残り HUDレティクル(+ワープリング) |

## モード0: 3Dモデル粒子と当たり判定
- `Resources/particle/particle.obj` を **インスタンス描画**(読み込めなければ板ポリ)。
- `ParticleCollider` で、**球 / AABB / 床** のどれを有効にするか、粒の半径、反発係数、床の高さを設定する(ImGui の `3D Particle Collision` パネル)。
- 当たり判定は CS の `Resolve3DCollision` が行い、衝突した粒は押し戻し・反射・色変化し、**ヒットカウンタ**に加算される。
- `Hit Count (Frame)` に前フレームの衝突数を表示する(Readbackのため1フレーム遅れ)。
- シーンの**球(Sphere)**は `showSphere` のとき、位置と最大スケールが自動で球コライダーに同期される([[GameScene]])。
- CPU側の単体判定関数 `CheckCollisionSphere` / `CheckCollisionSphereAABB` も公開されている([[Particle]])。

## Editor(ImGui の Particle タブ、モード1〜5のみ)
編集項目 = `ParticlePreset`

| 項目 | 意味 |
|---|---|
| count | 有効な粒の数(最大 `kNumMaxInstance` = 10240) |
| background | 背景色(white1x1.png に掛ける) |
| colorA / colorB | 粒の色。A〜B間でランダム。`a` が基準アルファ |
| size | 横幅(px。砂漠は内部でワールド単位に換算) |
| life | 寿命(秒) |
| speed | 初速(px/s) |
| wind / turbulence | 風(+で右) / ゆらぎの強さ |
| stretch | 縦横比(雨は縦長) |
| mouseRadius / mouseForce | マウスの影響半径(px)・押しのけの強さ |
| additive | true=加算 / false=通常α(PSOを2種類用意) |

ボタン: `Save Presets` / `Load Presets` / `Restart` と `Hot Reload` チェック。

> [!note] 表示条件
> Editor は Particle タブの `Show Particle` がONのときだけ表示される。

## 既定のプリセット(`InitDefaultPresets`)
| モード | name | count |
|---|---|---|
| 1 | Desert | 9200 |
| 2 | Spring Petals | 3200 |
| 3 | Night Storm | 7800 |
| 4 | Snowscape | 5200 |
| 5 | Cyberpunk | 7200 |

## JSON とホットリロード
- ファイル: `particle_presets.json`(実行時のカレント=プロジェクトルート直下)。`{"presets":[...]}` の配列で、**モード1〜5の順に5エントリ**。読み書きは [[nlohmann_json]] だが、構造体↔JSONの変換は**マクロではなく手書き**(`PresetToJson` / `JsonToPreset`)。
- 初回起動で無ければ既定値で自動生成。**古い3エントリのファイルでも読める**(足りないモード4・5は既定値のまま)。
- **ホットリロード**: 約0.5秒(30フレーム)ごとに更新時刻を確認し、変わっていれば再読込。
- 壊れたJSONは無視して現在値を保つ(次回また試す)。`Save Presets` 直後は自分の保存を再読込しない。
- `Vector4` は `{x,y,z,w}` のオブジェクト。`w` が基準アルファ。
- 範囲外の値は `Update` 内でクランプされる(`lifeMin>=0.1`、`max>=min` など)。

## 数値の取り扱い(`Particle::Update`)
- `activeCount = clamp(count, 0, kNumMaxInstance)`。count を超える番号の粒は scale=0 で非表示。
- 稲光(`flash_`): 嵐でランダムに発生し背景色へ加算。竜巻中は頻度・強さが上がる。
- `GetBackground()`: 砂嵐の霞み(砂漠)、花吹雪中の明るさ(花びら)、オーロラ中の暗転(雪)、ブラックホール中の脈動(サイバー)、稲光を反映。