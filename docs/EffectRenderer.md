---
tags: [class, singleton, effect, particle, shader]
file: Engine/3d/EffectRenderer.h / Engine/3d/EffectRenderer.cpp / Engine/shaders/Effect.hlsli / Engine/shaders/Effect.VS.hlsl / Engine/shaders/Effect.PS.hlsl
---

# EffectRenderer

← [[00_Index]] | 関連: [[Boss]] [[SceneEnvironment]] [[GameScene]] [[RootSignatureとCBV対応表]] [[描画フロー]] [[Framework]] [[PlayerSkillEffects]]

水柱・火花・砂煙・エネルギー弾などを描く Singleton（エンジン層）。**頂点バッファもテクスチャも使わず、粒の動きと形をすべてシェーダーの計算で作る**。CPU が持つのは放出器（位置・経過時間・色など 64B）だけ。

```mermaid
classDiagram
  class EffectRenderer {
    +GetInstance()$ EffectRenderer*
    +Initialize(dxCommon, rootSignature, dxc...)
    +Finalize()
    +Emit(data) uint32_t
    +Move(id, position, direction)
    +SetSize(id, size)
    +SetStrength(id, strength)
    +SetFrozen(isFrozen)
    +Stop(id) / Clear()
    +Update(dt)
    +Draw()
    -emitters_ : vector~Emitter~
  }
  class EffectData {
    position / age / direction / duration
    color / size / type / seed / strength
  }
  EffectRenderer *-- EffectData
  Boss ..> EffectRenderer
  PlayerSkillEffects ..> EffectRenderer
  GameScene ..> EffectRenderer : Update / Draw
```

## 使い方
1. `Emit` に `EffectData` を渡すと番号が返る（0 は無効）。
2. 動く物に付けるときは、毎フレーム `Move` を呼ぶ。
3. `Stop` で新しい粒を止める。出た粒は寿命まで残る。
4. `SetFrozen(true)` の間は、その時点で出ていた粒だけがその場で止まる。後から出した粒は動く（ボスを止めてプレイヤーの技を見せるため）。

## 種類 (`EffectType`)
| 種類 | 粒の数 / 寿命 | 見た目 |
|---|---|---|
| `WaterColumn` | 620 / 2.0秒 | 水柱（砂漠では砂柱になる） |
| `Sparks` / `Flash` | 150 / 1.0秒、1 / 0.38秒 | 火花 / 衝撃の閃光 |
| `Cotton` | 70 / 2.0秒 | 縫い目から飛び出す綿 |
| `Gather` / `Aura` | 130 / 0.75秒、220 / 1.7秒 | 吸い込まれる光 / 渦巻いて昇る光 |
| `SandWind` | 1500 / 1.3秒 | カメラの周りを流れる砂 |
| `Dust` | 34 / 2.2秒 | 砂煙・水煙 |
| `Trail` / `Orb` | 90 / 0.55秒、1 / ― | 光の尾 / エネルギー弾の本体 |
| `Bubbles` / `Embers` / `Leaves` | 130 / 1.1秒、260 / 1.9秒、420 / 4.0秒 | 泡 / 燃えかす / 枯れ葉 |
| `WaterWall` | 96 / 最大半径まで | 輪になって広がる水の壁。カメラの目の前では透ける |
| `LifeMotes` / `Sprouts` | 260 / 2.0秒、320 / 3.0秒 | 地面から昇る花粉の光 / 足元から芽吹く草と花 |
| `LeafSpiral` / `LeafBurst` | 110 / 0.6秒、130 / 1.7秒 | 動く物に巻き付く若葉 / 弾け飛ぶ若葉 |
| `WindRing` | 1 / 0.55秒 | `direction` に垂直な面で広がる風の輪 |
| `Vine` | 160 / 止めるまで | `direction` の先まで伸びる3本の蔓と葉。`strength` が伸びた割合 |

## 描画
- 共通ルートシグネチャを使い、放出器の定数は**スロット2**、色と砂漠の範囲は [[SceneEnvironment]] の `b5` から読む。
- シーンの深度を読んで地形との境目をぼかすため、`DrawAtmosphere` の後に呼ぶ。
- 乗算済みアルファで合成するので、煙（隠す）と光（足す）を同じ PSO で描ける。

> [!warning] 注意点
> - 放出器は同時に64個まで。
> - `EffectType` / `EffectData` の並びは `Effect.hlsli` と二重管理。粒の数と寿命は `EffectRenderer.cpp` の `kTypeInfos` にある。
> - [[Particle]]（Compute Shader 版、未使用）とは別の仕組み。
