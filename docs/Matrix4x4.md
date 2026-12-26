---

tags: [class, math]

file: Matrix4x4.h / Matrix4x4.cpp

---

# Matrix4x4 (数学ライブラリ)

  

← [[00_Index]] | 関連: [[カメラと座標変換]] [[DebugCamera]] [[Object3d_VS]]

  

## 型

`Vector3 {x,y,z}` と `Matrix4x4 { float m[4][4]; }` の2つだけ(`Vector2`/`Vector4` は [[Common構造体]] 側)。

> [!warning] コンストラクタ無し

> `Matrix4x4` は初期値を持たない。`Matrix4x4 viewMatrix;` と宣言しただけでは値は不定(→ [[気づき・改善候補]] #1)。

  

## 規約

**行ベクトル規約**(`v' = v × M`)。平行移動は `m[3][0..2]` に入る。HLSL側は `-Zpr`(row-major)+`mul(vector, matrix)` で一致([[Object3d_VS]])。

  

## 関数一覧 (ヘッダー公開分)

| 関数 | 内容 |

|---|---|

| `MakeIdentity4x4()` | 単位行列 |

| `Multiply(a,b)` | 行列積 `a×b` (先に`a`を適用) |

| `Inverse(m)` | ガウス・ジョルダン法の逆行列 |

| `Transform(v,m)` | 座標変換(平行移動あり、`w`で除算) |

| `TransformNormal(v,m)` | 方向ベクトル変換(平行移動なし) |

| `MakeScaleMatrix` / `MakeRotateX/Y/Z` / `MakeTranslateMatrix` | 基本変換 |

| `MakeAffineMatrix(S,R,T)` | `S × (Rx×Ry×Rz) × T` |

| `MakePerspectiveFovMatrix(fovY,aspect,near,far)` | 透視投影 (Z: 0〜1) |

| `MakeOrthographicMatrix(left,right,top,bottom,near,far)` | 正射影 |

| `MakeUVTransformMatrix(S,R,T)` | UV用(Scale/Z回転/平行移動のみ) |

  

cpp内だけの補助: `identity` / `rotationX/Y/Z` / `MakeTranslationMatrix` / `MakeViewportMatrix`(ヘッダー未公開)。

  

## 注意点

- **`MakeOrthographicMatrix` の引数順は `top, bottom`**。`GameScene` は `(0,1280,0,720,...)` を渡しており、top=0・bottom=720 → `m[1][1]` が負になり**Y下向きのピクセル座標系**になる([[カメラと座標変換]])。

- **`Inverse` にピボット選択が無い**: `pivot==0` なら行をスキップするだけ。回転90°のように対角成分が0になる行列では**誤った逆行列**になる → [[DebugCamera]] のビュー行列に影響([[気づき・改善候補]] #2)。

- 同じ処理の関数が重複(`identity`/`MakeIdentity4x4`、`rotationX`/`MakeRotateXMatrix`、`MakeTranslationMatrix`/`MakeTranslateMatrix`)。`MakeAffineMatrix` は旧名側を使用。

- `#define _USE_MATH_DEFINES` が `#include` の後ろにあり無効(使っていないので実害なし)。