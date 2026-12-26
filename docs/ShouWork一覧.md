---
tags: [index, engine, directx12]
aliases: [Home, MOC]
---
# 🏠 自作DirectX12エンジン 目次 (MOC)

← [[00_Index]]

> [!note] 旧版の目次
> 最新の目次は [[00_Index]]。このノートは以前の構成の記録として残しており、新しいノートは載っていない。

## 🧭 まず読む
- [[アーキテクチャ全体像]] ― 層構造とオブジェクトの関係
- [[ファイル一覧と依存関係]] ― どのファイルが何をするか
- [[未アップロードのモジュール]] ― 推測 vs 実際の答え合わせ
- [[気づき・改善候補]] ― 🔴 動作に影響する問題を先頭に

## 🧱 クラス・関数
### シーン・描画
| ノート | 役割 |
|---|---|
| [[GameScene]] | シーン本体。リソース生成・更新・描画・ImGui |
| [[ModelLoader]] | `Model` / `RenderMeshInstance` / OBJ→GPU |
| [[ModelDraw]] | OBJ描画 + instance別ブレンド切替 |
| [[BlendManager]] | ブレンドモード別PSOの管理(シングルトン) |
| [[TextureManager]] | テクスチャ読込・SRV・キャッシュ |
| [[DebugCamera]] | 自由移動カメラ |

### 入力・音
| ノート | 役割 |
|---|---|
| [[Input]] | キーボード(DirectInput8) |
| [[DirectInput]] | ゲームパッド(**実体はXInput**) |
| [[Sound]] | XAudio2でWAV再生(シングルトン) |

### 基盤・数学
| ノート | 役割 |
|---|---|
| [[Matrix4x4]] | 行列・ベクトル計算 |
| [[DirectXCommon関数群]] | ヒープ/シェーダー/OBJ読み込み(テクスチャ系は未使用) |
| [[Common構造体]] | Common.h内の共通構造体・インクルード順 |
| [[WinApp]] | WindowProcとクラッシュダンプ |
| `ImguiCode`（廃止） | ImGui include束ね → 現在は [[ImGuiManager]] |
| [[ConvertString]] | string ⇔ wstring (UTF-8) |
| [[ResourceObject]] | COM用自作スマートポインタ(未使用) |

## 🎨 シェーダー
- [[Object3d.hlsli]] ― 共通の入出力構造体
- [[Object3d_VS]] ― 頂点シェーダー
- [[Object3d_PS]] ― ピクセルシェーダー(ライティング3種)
- [[RootSignatureとCBV対応表]] ― C++とHLSLのレジスタ対応

## 🔄 処理の流れ
- [[初期化フロー]]
- [[フレームループ]]
- [[描画フロー]]
- [[カメラと座標変換]] 🆕
- [[OBJ読み込みフロー]]
- [[テクスチャアップロード]] ✏️ 実際の方式に訂正

## 📝 メモ
- [[気づき・改善候補]]
- [[用語集]]
