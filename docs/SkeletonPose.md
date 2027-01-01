---
tags: [module, animation, skinning]
file: Engine/3d/SkeletonPose.h / Engine/3d/SkeletonPose.cpp
---

# SkeletonPose

← [[00_Index]] | 関連: [[Player]] [[Boss]] [[ModelLoader]] [[Object3d_VS]] [[Common構造体]]

骨アニメーションの姿勢を計算する関数群（エンジン層・名前空間）。[[Player]] と [[Boss]] が共用する。姿勢は関節ごとのローカル変換（`QuaternionTransform`）の配列で表す。

| 関数 | 内容 |
|---|---|
| `Slerp(a, b, t)` | クォータニオンの球面線形補間 |
| `Evaluate(skeleton, clip, time, outPose)` | クリップの指定時刻の姿勢を求める。キーは二分探索で探す。動かない関節は基本姿勢のまま |
| `Blend(from, to, t, outPose)` | 2つの姿勢を混ぜる（要素数は同じであること） |
| `Apply(model, pose)` | 親子順に行列へ直し、`inverseBindPose × skeletonSpace` と逆転置行列を SkinningBuffer に書く |

```mermaid
flowchart LR
  A["Evaluate<br/>今の動作の姿勢"] --> C["Blend<br/>切り替え直後だけ"]
  B["切り替えた瞬間の姿勢"] --> C
  C --> D["Apply → SkinningBuffer"]
```

> [!note] 経緯
> もとは `Player.cpp` の中にあった計算。ボスでも使うため独立させた。[[ModelLoader]] のアニメーション更新は別の実装のまま。
