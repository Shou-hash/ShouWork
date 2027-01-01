---
tags: [class, player, effect, shader]
file: PlayerSkillEffects.h / PlayerSkillEffects.cpp
---

# PlayerSkillEffects

← [[00_Index]] | 関連: [[Player]] [[EffectRenderer]] [[SceneEnvironment]] [[ScreenEffect]] [[GameScene]]

プレイヤーの技の見た目を出すクラス（アプリ層）。[[GameScene]] が値として所有する。[[Player]] の `GetSkillPhase()` を毎フレーム見て、段階が変わった瞬間と続いている間に、粒・光・水面の変化を出す。描くのはすべてシェーダー。

```mermaid
flowchart LR
  P["Player::GetSkillPhase"] --> S["PlayerSkillEffects"]
  C["Skill1 のコールバック"] -->|OnPlantSeeds| S
  S --> E["EffectRenderer（粒・蔓・風の輪）"]
  S --> V["SceneEnvironment（光・命の波・航跡・波紋・水しぶき）"]
  S -->|"GetSpeedLines / GetLifeGlow"| G["GameScene → ScreenEffect"]
```

| 段階 (`PlayerSkillPhase`) | 粒 | 環境と画面 |
|---|---|---|
| `PlantSeeds`（溜め） | 集まる光・巻き付く若葉 | 手元の光、画面の縁に葉脈の光 |
| `OnPlantSeeds`（発動） | 芽吹く草・花粉の光・風の輪・閃光 | 命の波、水面の輪、画面の縁の光 |
| `ExtendVine` | 木へ伸びる蔓 | 手元の光 |
| `PullToTree` | 風の輪・水煙・若葉 | 水面近くでは水しぶきと波紋、速度線 |
| `Cling`（着いた瞬間） | 弾ける若葉・風の輪 | 光 |
| `Dash` | 若葉の渦・光の尾・連なる風の輪 | 水面の航跡と水しぶき、速度線 |
| 着地 | 風の輪・砂煙 | ― |

広がる範囲と速さには宮殿の倍率を掛ける。
