---
tags: [class, math, collision]
file: Engine/math/Collision.h / Engine/math/Collision.cpp
---

# Collision (当たり判定ライブラリ)

← [[00_Index]] | 関連: [[Matrix4x4]] [[DebugDraw]] [[Particle]] [[気づき・改善候補]]

`namespace Collision` にまとめたプリミティブ定義・交差判定・レイキャスト・逆行列/レイ生成ユーティリティ。

## 構造体一覧
| 構造体 | メンバー（既定値） | 備考 |
|---|---|---|
| `Sphere` | `center` `{0,0,0}` / `radius` `0.5f` | 球 |
| `AABB` | `min` `{-0.5,-0.5,-0.5}` / `max` `{0.5,0.5,0.5}` | 軸平行境界ボックス |
| `Plane` | `normal` `{0,1,0}` / `distance` `0.0f` | 原点からの符号付き距離（`dot(n, p) = distance`） |
| `Ray` | `origin` `{0,0,0}` / `direction` `{0,0,1}` | `direction` は正規化済み推奨（関数内でも `NormalizeSafe`） |
| `Segment` | `origin` `{0,0,0}` / `diff` `{0,1,0}` | 終点 = `origin + diff` |
| `Capsule` | `start` `{0,0,0}` / `end` `{0,1,0}` / `radius` `0.5f` | カプセル |
| `RaycastHit` | `hit` `false` / `distance` `0.0f` / `point` `{0,0,0}` / `normal` `{0,1,0}` | レイキャスト結果 |

## 行列・レイユーティリティ
| 関数 | 内容 |
|---|---|
| `InvertMatrix4x4(m, outInv)` | 余因子展開による 4×4 逆行列。`\|det\| < 1e-6f` で `false` を返す |
| `ScreenToWorldRay(screenX, screenY, viewportWidth, viewportHeight, viewMatrix, projectionMatrix)` | `view × projection` の逆行列で NDC（`z = 0` / `1`）を逆変換し、ワールド空間の `Ray` を生成。サイズ `<= 0` や逆行列失敗時は既定 `Ray{}` を返す（`w` 除算ガード: `\|w\| > 1e-6f`） |

## 交差判定 (`IsHit`)
| 組み合わせ | 判定方式 |
|---|---|
| `Sphere` vs `Sphere` | 中心間距離の 2 乗 `<= (a.radius + b.radius)^2` |
| `AABB` vs `AABB` | X/Y/Z 各軸の範囲重複（境界接触を含む） |
| `Sphere` vs `AABB` | AABB 上へクランプした最近接点との距離 2 乗 `<= radius^2` |
| `Sphere` vs `Plane` | 法線を正規化し `\|dot(n, center) - distance\| <= radius` |
| `Sphere` vs `Capsule` | 線分 `start`–`end` 上の最近接点との距離 2 乗 `<= (r1 + r2)^2` |
| `Capsule` vs `Capsule` | `SegmentSegmentDistanceSq` による線分同士の最短距離 2 乗 `<= (r1 + r2)^2` |

## レイキャスト
| 関数 | 内容 |
|---|---|
| `RaycastPlane(ray, plane)` | `\|dot(n, d)\| < 1e-6f`（平行）または `t < 0`（後方）は非ヒット。裏面ヒット時は `normal = -n` |
| `RaycastSphere(ray, sphere)` | 2 次方程式で交点を算出。`c > 0 && b > 0` や判別式 `< 0` は非ヒット。始点が球内部の場合は `t = 0` にクランプ |
| `RaycastAABB(ray, aabb)` | スラブ法（`tMin = 0`）。`\|dir[i]\| < 1e-6f` の平行軸判定あり。ヒット軸と符号から `normal` を設定 |

## 内部ヘルパー（無名名前空間）
- ベクトル演算: `Dot` / `Add` / `Sub` / `Scale` / `LengthSq` / `NormalizeSafe`（`lenSq < 1e-12f` で `{0,0,0}`）
- 距離計算: `ClosestPointOnSegment` / `SegmentSegmentDistanceSq`（縮退判定 `kEps = 1e-8f`）

## 注意点
> [!note]
> - `Segment` 構造体は定義されているが、`Segment` を直接引数に取る `IsHit` / `Raycast` オーバーロードは現時点で未実装。
> - `RaycastAABB` でレイの始点が AABB 内部にある場合、`tMin = 0` のまま `hitAxis == -1` となり、`hit = true` だが `normal` は既定値 `{0, 1, 0}` になる。
> - `Plane::normal` がゼロベクトルの場合、`IsHit(Sphere, Plane)` は `\|-distance\| <= radius` と評価されるため、有効な法線を渡す前提。
> - `InvertMatrix4x4` は余因子展開のため、対角成分が 0 の回転行列でも動作する（[[Matrix4x4]] の `Inverse` との整理候補）。
> - 使っているのは [[DebugDraw]] の `DrawAABB` が受け取る `Collision::AABB` 型だけで、判定関数はどこからも呼ばれていない。
> - [[Particle]] の `Particle.h` にもグローバルの `struct AABB` があるが、`Collision::AABB` とは別の型。