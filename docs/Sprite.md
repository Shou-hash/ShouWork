---
tags: [class, engine, 2d, sprite]
file: Engine/2d/Sprite.h / Engine/2d/Sprite.cpp
---

# Sprite

← [[00_Index]] | 関連: [[TextureManager]] [[BlendManager]] [[LightManager]] [[RootSignatureとCBV対応表]] [[WinApp]] [[カメラと座標変換]]

2D スプライト描画クラス。`plane` モデル流用ではなく独立した 6 頂点バッファ（非インデックス・2 三角形）を持ち、共通 11 スロットの RootSignature を利用して描画する。

## 静的共通リソース・API
| 名前 | 内容 |
|---|---|
| `sDevice_` / `sRootSignature_` | `StaticInitialize(device, rootSignature)` で設定 |
| `sDefaultLightResource_` | slot 1 用ダミー `DirectionalLight` CBV（白 / `{0,-1,0}` / intensity `1.0f`） |
| `sDefaultSkinningResource_` | slot 7 用ダミー `SkinningBuffer` CBV（サイズ `kSkinningBufferSize`、全体 0 埋め＝`useSkinning = 0`、`kMaxBones` 分を単位行列初期化） |
| `StaticFinalize()` | 静的ダミー CBV を解放し、静的ポインタをクリア |
| `PreDraw(commandList)` | `sRootSignature_` 設定＋`TRIANGLELIST`（省略しても `Draw()` 単体で描画可 ※RS は呼び出し側でセット済み前提） |
| `Create(handle / filePath, position, size)` | `std::unique_ptr<Sprite>` 生成ヘルパー（既定: `position = {0,0}`, `size = {100,100}`） |

## インスタンス設定・公開 API
| カテゴリ | 内容 |
|---|---|
| Transform / 表示 | `position` / `depth` / `rotation` (rad) / `size` / `anchorPoint` (`{0,0}`) / `isFlipX` / `isFlipY` / `isVisible` (`true`) |
| Material / Blend | `color` (`{1,1,1,1}`) / `enableLighting` (`0`) / `blendMode` (`kBlendModeNormal`) / `shininess` 初期値 `40.0f` |
| Texture / UV | `SetTextureHandle` / `SetTexture(filePath)` / `SetTextureRect(leftTop, cutSize, textureFullSize)` / `ResetTextureRect()` / `SetUVTransform(scale, rotateRad, translate)` |

setter 呼び出し時に `isDirty_ = true` を立て、`Update()`（`Draw()` 内からも自動呼び出し）で必要なときだけ頂点・Material・WVP を更新する。

## 座標・反転・行列の仕様
- **アンカーとサイズ**: 四隅座標を `anchorPoint_` と `size_` から直接ピクセル単位で頂点へ書き込む（`worldMatrix` の scale は `{1,1,1}`）。左上原点・時計回り・法線 `{0, 0, -1}`。
- **反転 (`isFlipX` / `isFlipY`)**: 頂点位置ではなく **UV (`uLeft`/`uRight`, `vTop`/`vBottom`) を `std::swap`** するため、巻き順が壊れず背面カリングされない。
- **投影行列**: `MakeOrthographicMatrix(0, WinApp::kWindowWidth, 0, WinApp::kWindowHeight, 0, 100)`（左上原点・Y 下向き）。
- **`WorldInverseTranspose`**: `MakeRotateZMatrix(rotation_)`。

## `Draw()` のバインド手順
1. `isVisible_`・`commandList`・`textureHandle_.ptr != 0`・ダミーリソースの存在を確認
2. `Update()`
3. `BlendManager::GetInstance()->SetPipelineState(commandList, blendMode_)`
4. `LightManger::GetInstance()->Bind(commandList)`（スロット `1` / `4` / `5` / `6`）
5. `IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST)`
6. `Root[0]` = `materialResource_` / `Root[1]` = **`sDefaultLightResource_`** / `Root[2]` = `wvpResource_` / `Root[3]` = `textureHandle_` / `Root[7]` = `sDefaultSkinningResource_`
7. `IASetVertexBuffers(0, 1, &vertexBufferView_)` → `DrawInstanced(6, 1, 0, 0)`

## 注意点
> [!warning]
> - **`Draw()` 内で `LightManger::Bind()` の直後に `Root[1]` を `sDefaultLightResource_` で上書きしている**。`enableLighting == 0` なら影響ないが、ライティング有効時は `LightManger` 側の平行光源ではなくダミー平行光源が使われる（slot 4/5/6 は `LightManger` の値のまま）。
> - `Draw()` 自体は `SetGraphicsRootSignature` を呼ばないため、`Sprite::PreDraw()` または呼び出し側で共通 RS がバインドされている必要がある。
> - 投影行列が `WinApp::kWindowWidth` / `kWindowHeight` 固定。Scene RT も 1280×720 固定なので現状は一致する（[[Framework]] はリサイズを Scene RT へ伝えない）。
> - `Draw()` は PSO・テクスチャ・slot 7 を直接変更するが、[[ModelDraw]] のステートキャッシュは更新されない。`Sprite` の後に再びモデルを描く場合は `ModelDraw::PreDraw()` を呼んでキャッシュをリセットする。
> - **現状未使用**: `StaticInitialize()` / `StaticFinalize()` を含め、エンジン層・アプリ層のどこからも呼ばれていない。使う場合は先に `StaticInitialize()` を呼ぶ（`Initialize()` 内で `assert`）。[[TitleScene]] のロゴは `Sprite` ではなく `plane` モデルで描いている。