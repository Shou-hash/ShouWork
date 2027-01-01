---
tags: [class, scene, camera, cinematic]
file: CinematicDirector.h / CinematicDirector.cpp
---

# CinematicDirector

← [[00_Index]] | 関連: [[GameScene]] [[Boss]] [[Player]] [[GameCameraController]] [[ScreenEffect]] [[PlayerSkillEffects]]

戦いの演出の進行役（アプリ層）。[[GameScene]] が値として所有する。カメラを「いつ・どの構図で」見せるかだけを決め、壁を避ける調整は [[GameCameraController]] に任せる。

```mermaid
classDiagram
  class CinematicDirector {
    +Reset()
    +Update(dt, boss, player, camera)
    +IsBossScene() bool
    +GetTimeScale() float
    +GetLetterbox() / GetImpact() float
    +DrawImGui()
    -scene_ / slowScene_ : BossScene*
    -cooldowns_ : array~float~
  }
  GameScene *-- CinematicDirector
  CinematicDirector ..> Boss : 動作の時刻・構図・速さ
  CinematicDirector ..> Player : Protect
  CinematicDirector ..> GameCameraController : PlayCinematic / EndCinematic
```

## 誰が止まるか
| 場面 | プレイヤー | ボス |
|---|---|---|
| ボスの演出中（カメラが戻り切るまで） | 操作できない・無敵 | 動く |
| プレイヤーの技の間（Skill1・Skill2 の移動・突進） | 動く・無敵（終わってから 0.45 秒も） | 止まる |
| 木に掴まって狙っている間 | 動く | 動く |
| 突進が命中した瞬間 | 約 0.07 秒ほぼ止まり、合計 0.55 秒かけて戻る | 同じ |

プレイヤーの技の途中でボスの演出が始まったとき（突進で倒したときなど）は、ボスの演出を優先する。

## ボスの演出 (`kScenes`)
追従カメラのときだけ再生する。時刻はボスの動作の秒数。

| 動作 | 構図の数 | 内容 |
|---|---|---|
| `Appear` | 2 | 水面すれすれ → 立ち上がりに合わせて引く |
| `AttackTwoHands` | 1 | 振りかぶりを正面から。落ちる前に戻す |
| `Jump` | 1 | 踏み切りと空中の体を追う。着地の前に戻す |
| `SkillDesert` | 3 | 全身 → 顔に寄る → 広がる砂漠を高い所から |
| `SkillSandstorm` | 2 | 回り込み → 渦の中心を引いて見せる |
| `AwakenSink` / `AwakenRise` | 3 / 4 | 沈む体 → 静かな水面 → 噴き上がる巨体 → 咆哮 |
| `Victory` / `Death` | 2 / 3 | 回り込み / 裂ける胸元 → 全身 → 見送り |

- 両手の叩きつけと跳躍は、操作が戻ってから避ける時間を残すため、当たる直前まで動きを 0.42 倍に遅くする。同じ演出は 9 秒に1回まで。
- 1つの構図は `BossShot`（開始時刻・移る秒数・角度・大きさ・注視点の高さの「始まり → 終わり」）。**大きさ 1 で全身が黒帯の内側に収まる**。演出を足すときは `kScenes` に行を追加する。

Inspector では `Boss (GLB)` の下の `Boss Cinematics` で ON/OFF できる。

> [!warning] 注意点
> - 構図の時刻は動作の秒数で書いている。アニメーションを差し替えたら [[Boss]] の `UpdateAction` と一緒に合わせ直す。
> - 橋のすぐ近くでは、どの角度からも手足の一部が橋に隠れることがある。
