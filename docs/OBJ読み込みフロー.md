---
tags: [flow, obj, loader, assimp]
---

# OBJ読み込みフロー (LoadModelFile / Assimp)

← [[00_Index]] | 実装: [[DirectXCommon関数群]] の `LoadModelFile` → 呼び出し元 [[ModelLoader]]

OBJ・glTF・GLB を同じ関数で読む。`LoadObjFile` は `LoadModelFile` を呼ぶだけの旧名で、現在の呼び出し元は無い。

```mermaid
flowchart TD
  A["Assimp::Importer::ReadFile でモデルを開く"] --> B["ポストプロセス適用<br/>FlipWindingOrder / FlipUVs / Triangulate / GenNormals / LimitBoneWeights"]
  B --> C{"scene && HasMeshes?"}
  C -->|No| D["エラーログ出力 + assert(false) → 空のModelData返却"]
  C -->|Yes| E["scene->mMeshes をループ"]
  E --> F["各 face(3頂点) から position / normal / texcoord を取得"]
  F --> G["右手系→左手系変換<br/>position.x *= -1, normal.x *= -1"]
  G --> H["meshData.vertices と modelData.vertices に追加"]
  H --> I["aiMaterial からテクスチャ取得<br/>BASE_COLOR → 無ければ DIFFUSE"]
  I --> I2{"ファイル内に埋め込み?"}
  I2 -->|Yes| I3["画像データを ModelData にコピー"]
  I2 -->|No| J["directoryPath と結合<br/>(存在しなければ同ディレクトリのファイル名へフォールバック)"]
  I3 --> K
  J --> K["modelData.meshes に追加"]
  K --> N["ボーン・スケルトン・アニメーションを解析"]
  N --> O["ModelData返却"]
```

## 右手系 → 左手系 変換

| 処理 | 担当 | 理由 |
|---|---|---|
| `position.x *= -1` / `normal.x *= -1` | `LoadModelFile` 側で明示反転 | X軸反転 |
| UV の V 成分反転 | `aiProcess_FlipUVs` | UV原点の違い (OBJ=左下 / DX=左上) |
| 面インデックスの巻き順反転 | `aiProcess_FlipWindingOrder` | X反転で裏返る面の巻き順補正 (背面カリング対策) |
| 多角形の三角形分割・法線補完 | `aiProcess_Triangulate` / `aiProcess_GenNormals` | 四角形ポリゴンや法線欠損OBJへの対応 |

## 特徴・制約
- **多角形・マルチメッシュ・マルチマテリアル対応**（Assimp がマテリアル単位で `aiMesh` を自動分割し、四角形以上の面も三角形化される）
- 法線が未定義の OBJ でも `aiProcess_GenNormals` により自動生成される（テクスチャ座標がない場合は `u=0, v=0`）
- ノードの変換行列に鏡像（行列式が負）が含まれるメッシュは、面の向きが裏返らないよう補正する
- テクスチャは `aiTextureType_BASE_COLOR`（glTF）を優先し、無ければ `aiTextureType_DIFFUSE`（MTL の `map_Kd` 相当）の 0 番目を取得。GLB などの埋め込みテクスチャにも対応。MTL 側に絶対パス等が書かれていて見つからない場合は、OBJ と同じフォルダ内の同名ファイルへフォールバックする
- 読み込み失敗またはメッシュ無しの場合は `importer.GetErrorString()` をログ出力し、`assert(false)` で停止して空の `ModelData` を返す

## GPUへの載せ方
`LoadModelFile` が返した `ModelData.meshes` を [[ModelLoader]] が 1 メッシュ = 1 `RenderMeshInstance` に変換し、頂点 / Material / WVP の Upload バッファを作成する。読み込み済みモデルは `sModelMap_` にキャッシュされ、同一パスの再読み込みを省略する。`Model::CreateFromOBJ(名前)` のファイル探索は `Resources/<名前>/<名前>`（`.obj` → `.glb` → `.gltf`）→ 無ければ `Resources/<名前>`（同順）。`smoothing` 引数は未使用。

植物モデルは `LoadClusteredModel` が同じ `ModelData` を連結成分に分け、頂点へピボットを焼き込んでからバッファを作る → [[ModelLoader]]