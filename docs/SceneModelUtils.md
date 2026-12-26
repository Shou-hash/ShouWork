---
tags: [utility, math, model]
file: SceneModelUtils.h
---

# SceneModelUtils

← [[00_Index]] | 関連: [[PalaceStage]] [[ExtraModelManager]] [[GameScene]] [[ModelLoader]] [[Matrix4x4]]

複数のシーン構成クラスから共通利用される、モデル向けの軽量ユーティリティ関数群（ヘッダーオンリー、`namespace SceneModelUtils`）。

## 提供関数
| 関数 | 役割 |
|---|---|
| `MakeInverseTranspose(const Matrix4x4& m)` | ワールド行列の左上 3×3 部分から `double` 精度の余因子展開で逆転置行列を高速算出（行列式が `1e-24` 未満なら単位行列を返す）。法線変換用 |
| `UpdateModelUV(const std::shared_ptr<Model>& model)` | `model->instances` および `model->mergedInstances` を走査し、`uiUVScale` / `uiUVRotate` / `uiUVTranslate` が前回キャッシュから変化したインスタンスだけ `uvTransform` を再計算 |

## 利用箇所
- [[PalaceStage]]：`palaceStatic_` の UV キャッシュ更新
- [[GameScene]]：`player_.GetBaseModel()` の UV キャッシュ更新
- [[ExtraModelManager]]：D&D 追加モデルの UV 更新および `WorldInverseTranspose` 算出

> [!note] 重複実装
> 同じ 3×3 逆転置行列の計算が [[ModelDraw]] と [[Player]] の無名名前空間にもある。共通化するならこの `MakeInverseTranspose` が候補。
