---
tags: [class, scene, boss, animation, shader]
file: Boss.h / Boss.cpp / SkinWeightCleaner.h / SkinWeightCleaner.cpp
---

# Boss

← [[00_Index]] | 関連: [[GameScene]] [[Player]] [[GameCameraController]] [[SceneEnvironment]] [[EffectRenderer]] [[SkeletonPose]] [[PalaceStage]] [[Object3d_PS]] [[CinematicDirector]]

運河に現れるボス（アプリ層）。[[GameScene]] が値として所有する。**覚醒前（全身）と覚醒後（膨れ上がった上半身だけが水面に浮かぶ）の2形態**を持ち、行動・攻撃判定・演出の指示を担当する。見た目の演出そのものは [[SceneEnvironment]] と [[EffectRenderer]] のシェーダーが描く。

## クラス図
```mermaid
classDiagram
  class Boss {
    +Initialize(bossDir) / Finalize()
    +Update(dt, context)
    +Draw(view, projection, cameraPosition)
    +DrawImGui()
    +Restart()
    +StartAction(action) bool
    +RestoreForest(center)
    +RaycastBody(from, to, outT) bool
    +GetFraming() Framing
    +GetWeakPoints() vector~WeakPoint~
    +SetActionSpeed(speed)
    +GetActionTime() / GetActionSerial() / GetHitSerial()
    +GetForm() / GetAction() / GetHp()
    -ChooseNextAction(context)
    -UpdateAction(dt, context)
    -UpdateSkeleton(dt)
    -Slam(...) / FireProjectiles(...) / EmitDamageWave(...)
    -UpdatePlayerContact(dt, context)
    -TakeHit(...) / DamagePlayer(...)
    -forms_ : array~FormData, 2~
    -projectiles_ / damageWaves_ : vector
  }
  GameScene *-- Boss
  Boss ..> Player : ダメージ・押し出し
  Boss ..> GameCameraController : 揺れ・広い視野
  Boss ..> SceneEnvironment : 砂漠・砂嵐・光・衝撃波
  Boss ..> EffectRenderer : 粒のエフェクト
  Boss ..> SkeletonPose : 姿勢の計算
  Boss ..> SkinWeightCleaner : 毛束の重みの補正
```

## 戦いの流れ
```mermaid
flowchart TD
  A["Appear（運河から登場）"] --> B["覚醒前 HP100"]
  B -->|"HP50以下"| C["AwakenSink（運河に沈む）"]
  C --> D["AwakenRise（上半身だけ浮上・咆哮）"]
  D --> E["覚醒後"]
  E -->|"HP0"| F["Death（溶けて沈む・森が戻る）→ プレイヤーの Victory"]
  B -->|"プレイヤーのHP0"| G["Victory"]
  E -->|"プレイヤーのHP0"| G
```
- 自分から行動するのは、カメラが `PlayerFollow` モードのときだけ（`UpdateContext::isFighting`）。
- **プレイヤーの技と演出の間は止まる**（`UpdateContext::isPaused`）。動作・弾・衝撃波・クールダウンがその瞬間で止まり、終わると続きから動く。止まっている間も突進は当たる。
- 大技・登場・覚醒・決着の間は [[CinematicDirector]] がカメラをボスへ向け、プレイヤーを無敵にする。
- `B` キーで最初からやり直し。`R` はプレイヤーだけを復帰させる。

## 動作一覧 (`BossAction`)
GLB は `Resources/Characters_v2/Boss/` の `BossNormal_*.glb` / `BossAwakened_*.glb`。

| 動作 | クリップ | 内容と環境への影響 |
|---|---|---|
| `Appear` | `Awaken_Sink` の逆再生（覚醒後は `Awaken_Rise`） | 渦 → 水柱 → 浮上 |
| `Turn` | `Turn_ToPlayer` | プレイヤーから約60度以上ずれたときに振り向く |
| `AttackOneHand` | `Attack_OneHand` | 片手の叩きつけ。水柱・閃光・衝撃波 |
| `AttackTwoHands` | `Attack_TwoHands` | 両手の叩きつけ。輪になって広がる水の壁 |
| `AttackPalmShot` | `Attack_PalmShot` | 手のひらに光を集めて弾を撃つ（覚醒後は3発で、緩く追う） |
| `SkillDesert` | `Skill_DesertTransform` | ボスを中心に、森が砂漠へ変わる |
| `SkillSandstorm` | `Skill_Sandstorm` | 12秒間の砂嵐。視界が悪くなり、風に押される |
| `Jump` | `Jump` | 覚醒前だけ。プレイヤーの近くへ跳び、着地で大波を起こす |
| `HitHead` / `HitChest` | `Hit_Head` / `Hit_Chest` | 攻撃を受けた場所で変わる。綿と火花 |
| `AwakenSink` / `AwakenRise` | `Awaken_Sink` / `Awaken_Rise` | 辺りが暗くなり、渦に沈んでから上半身が浮かぶ |
| `Victory` / `Death` | `Victory` / `Death` | 死亡時は綿を吹き、燃えるように溶けて沈む |

## 行動の選び方 (`ChooseNextAction`)
上から順に、当てはまったものを選ぶ。
1. 覚醒待ち（HP50以下になった） → `AwakenSink`
2. 向きが大きくずれている → `Turn`
3. 砂漠ではない（覚醒後、または HP75以下） → `SkillDesert`（森を戻された後は18秒以上空ける）
4. 砂漠になっている → `SkillSandstorm`（24秒に1回まで）
5. 手が届く距離 → 片手と両手を交互に
6. 離れている → 覚醒前は `Jump` か `AttackPalmShot`、覚醒後は `AttackPalmShot`。覚醒後は水面を滑って近づく

## 攻撃とダメージ
| 攻撃 | ダメージ | 避け方 |
|---|---|---|
| 片手 / 両手 | 12 / 18 | 手の落ちる場所から離れる |
| ジャンプの着地 | 16 | 着地点から離れる |
| 衝撃波 | 8〜12 | ジャンプで飛び越える（足が水面から 0.75 × 宮殿の倍率より高ければ当たらない） |
| エネルギー弾 | 12 | 横へ動く |

プレイヤーの攻撃は **Skill2 の突進**。頭に当たると16、それ以外の体に当たると10のダメージを与え、跳ね返る → [[Player]]

当たり判定は、骨に沿った丸い棒（`GetHitCapsules`: 頭・胸・胴・腕・脚）。前のフレームの位置からの線を細かく刻んで調べるので、速い突進もすり抜けない。Inspector の `Show Hit Areas` で範囲を描く。

`GetWeakPoints` は狙いの対象になる頭と胸を返す。木の上からの照準が吸い付く → [[GameCameraController]]

## 位置と大きさ
位置と向きは**宮殿モデルの座標**で持つため、宮殿の配置や縮尺を変えても運河からずれない。大きさは宮殿と同じ縮尺（`bodyScale_ = 1`）。判定・距離・エフェクトの大きさには `unit_`（宮殿の倍率 × `bodyScale_`）、弾・衝撃波・吹き飛ばしの速さには `speedUnit_`（`unit_` の平方根）を掛ける。行動範囲は `kCanalAreas` に収める。

| 形態 | 行動範囲（宮殿モデルの座標） |
|---|---|
| 覚醒前 | `|x| ≤ 80`、`z = 40〜350` |
| 覚醒後 | `|x| ≤ 50`、`z = 75〜295` |

呼吸と力を溜めたときの膨らみは、体全体の拡大縮小で表す。法線方向に押し出すと、目の模様や縫い目が体に埋もれるため。

## 毛束の重みの補正 (`SkinWeightCleaner`)
素材は、腕の毛束の一部が脚・腰・胴の骨にも付いていて、腕を上げると糸のように伸びる。素材は変えず、`LoadForm` が読み込み直後に `SkinWeightCleaner::Separate` で直す。
- つながった三角形を1つの部品とみなし、両方の骨に引っ張られている小さな部品（400面未満）を探す。
- 片側に3倍以上偏っていればその側だけで、そうでなければ一番近い体の表面と同じように動かす。

> [!warning] 呼ぶタイミング
> アップロード用の頂点バッファを書き換えるため、GPU 専用メモリへの転送コマンドが実行される前（読み込んだフレームの中）に呼ぶ必要がある → [[ModelLoader]]

## Inspector
Hierarchy の `Boss (GLB)` を選ぶと、HP・AI の ON/OFF・形態の切り替え・**各動作の再生ボタン**・位置・大きさ・砂漠化と森の復帰を操作できる。

> [!warning] 注意点
> - ボスとプレイヤーの HP は Inspector でしか見られない（画面上の HP バーは未実装）。
> - ボスの効果音は未実装。
> - 位置や HP は `save_data.json` に保存されない。
> - 動作ごとの GLB もメッシュごと読み込まれ、終了まで残る（[[Player]] と同じ）→ [[ModelLoader]]
> - 攻撃の当たる時刻は `UpdateAction` に秒数で書かれている。アニメーションを差し替えたら合わせ直す。
