---
tags:
  - index
  - engine
  - directx12
aliases:
  - Home
  - MOC
---
# 自作DirectX12エンジン 目次 (MOC)

## まず読む
- [[アーキテクチャ全体像]] ― 層構造とオブジェクトの関係 ✏️
- [[ファイル一覧と依存関係]] ― どのファイルが何をするか ✏️
- [[未アップロードのモジュール]] ― コード確認状況(全コード照合済み)と未使用モジュール一覧 ✏️
- [[気づき・改善候補]] ― 動作に影響する問題を先頭に ✏️

## クラス・関数
### エンジン層の骨組み・シーン管理・エディタ基盤
| ノート | 役割 |
|---|---|
| [[Framework]] | ゲーム全体の骨組み(`Run` / 初期化・終了・RootSignature 11スロット・`Time`/`PostProcessManager`/`DebugDraw`初期化・リサイズ追従)+ アプリ層の `MyGame` |
| [[SceneManager]] | シーン切り替え(Singleton)+ 遷移ステートマシン + `BaseScene`(共通DockSpace/Viewport・`IsGameKeyboardBlocked`・分割ロードフック) / Factory |
| [[BaseTransition]] | シーン切り替え時のロード演出基底クラス + 標準演出 `DefaultFadeTransition` |
| [[ImGuiManager]] | ImGui(v1.93.1-docking)初期化・DockSpace(`UnityDefault` / `WideEditor` / `FocusScene`)・レイアウト保存(`imgui_editor_layout.ini`)・Multi-Viewport(独立OSウィンドウ対応)・`Console`パネルのドッキング対応・Draw(ReleaseではOFF) |
| [[DebugConsole]] | スレッドセーフなログコンソール(Singleton)。`Info`/`Warning`/`Error`レベル・自動判定・タイムスタンプ・フィルタ・`OutputDebugStringA`連携・ImGui `Console`ウィンドウ描画 |
| [[SrvManager]] | SRVヒープの一括管理(最大2048枠・空きインデックス再利用キュー。テクスチャ・Particle・ImGui・SceneオフスクリーンRT・PostProcess・白テクスチャ) ✏️ |
| [[PostProcessManager]] | ポストプロセス管理(Singleton)。4パス構成(Bloom抽出/H-Blur/V-Blur/合成)・ACESトーンマッピング・ビネット・色収差・ラジアルブラー・カラーグレーディング・プリセット4種(Default/Cyberpunk/Cinematic/Retro)・ImGui制御 |
| [[DebugDraw]] | デバッグライン描画(Singleton)。最大16384本の`Line`/`Grid`/`Axis`/`Box`/`AABB`/`Sphere`/`Ray`を蓄積し`Render`で一括描画(独自RS・`DebugLine`シェーダー・復帰RS指定可)(※現在は `Render` 未呼び出し) |
| [[SceneEnvironment]] | シーンの光と空気(Singleton)。影・空と森の背景・霧と光の筋・水面の波紋・水しぶき・視界を塞ぐ葉の消去・砂漠化と砂嵐 🆕 |
| [[EffectRenderer]] | 水柱・火花・砂煙・エネルギー弾など、粒の動きと形をシェーダーだけで計算するエフェクト(Singleton) 🆕 |
| [[ScreenEffect]] | 照準マーク・黒帯・速度線・命中の光など、画面に重ねる演出をシェーダーだけで描く(Singleton) 🆕 |
| [[SkeletonPose]] | 骨アニメーションの姿勢の計算・補間・SkinningBuffer への書き込み([[Player]] と [[Boss]] が共用) 🆕 |

### アプリ層（GameScene と責務分離クラス群）
| ノート                      | 役割                                                                                              |
| ------------------------ | ----------------------------------------------------------------------------------------------- |
| [[TitleScene]] | タイトル画面(`BaseScene` 継承)。`monsterBall.png` の2D表示と SPACE での `GAMEPLAY` 遷移 🆕 |
| [[GameScene]]            | メインゲームシーン(`BaseScene` 継承)。各管理クラスの連携・ショートカット入力・ライフサイクル管理へ集約 ✏️                                   |
| [[PalaceStage]]          | `ForestCanal_Palace_v2` 静的本体・植物5モデル・水面時間(`M_Water`自動検出)・[[FoliageGrowController]]管理・木ターゲット座標収集・当たり判定の所有 🆕 |
| [[FoliageGrowController]] | 植物5モデルの成長・格納アニメーション(`useSkinning == 2` の頂点シェーダー方式・役割別の生え方・進行度と描画状態の管理) 🆕 |
| [[StageCollision]] | 宮殿と木の三角形から作る当たり判定。床の高さ・壁滑り・移動範囲の制限・レイ判定 🆕 |
| [[Player]] | プレイヤーの移動・ジャンプ・Skill1(種まき)/Skill2(つる移動)・木掴まり・建物との当たり判定・水面の接触通知・HPと突進攻撃・8種GLBアニメのクロスフェード 🆕 |
| [[Boss]] | 運河のボス。覚醒前(全身)と覚醒後(上半身)の2形態・15種の動作・攻撃判定・砂漠化と砂嵐・毛束の重みの補正 🆕 |
| [[CinematicDirector]] | 演出の進行役。ボスの大技・登場・覚醒・決着のカメラ、演出中の無敵、命中のスロー 🆕 |
| [[PlayerSkillEffects]] | プレイヤーの技(Skill1・Skill2・突進)の粒・光・水面への影響 🆕 |
| [[GameCameraController]] | `Camera`/`DebugCamera`の3モード切替(`Locked`/`Debug`/`PlayerFollow`)・オービット追従・建物と木の手前で止まる距離の自動調整・ボス戦の広い視野と揺れ・演出カメラ・照準の吸い付き・宮殿フォーカス・カメラImGui 🆕      |
| [[SceneLighting]]        | 平行光源(`DirectionalLight`)とデフォルト用1×1白テクスチャ(SRV確保・解放含む)の管理 🆕                                      |
| [[ExtraModelManager]]    | ContentBrowserからD&D追加された任意モデル(`.obj`/`.gltf`/`.glb`)の追加・削除・アニメ/UV/WVP更新・描画・Inspector 🆕         |
| [[GameSceneEditorUI]]    | Unity風ドッキングパネル(`Toolbar`/`Hierarchy`/`Inspector`/`ContentBrowser`/`Console`)描画と選択対象管理 🆕        |
| [[GameSceneSerializer]]  | `save_data.json` のセーブ＆ロード処理 🆕                                                                  |
| [[SceneModelUtils]]      | 逆転置行列計算(`MakeInverseTranspose`)・UVキャッシュ更新(`UpdateModelUV`)の共通ユーティリティ 🆕                         |

### 描画・カメラ・エディタ部品
| ノート | 役割 |
|---|---|
| [[ContentBrowserPanel]] | `Resources` フォルダのブラウザと `.obj`/`.gltf`/`.glb`・画像のドラッグ&ドロップ送信元(`"CONTENT_BROWSER_ITEM"`) |
| [[Sprite]] | 2Dスプライト描画(静的初期化・共通RS利用)。アンカー/回転/反転/UV切り抜き・変換/BlendMode/ライティング設定・`LightManger::Bind`およびslot 7ダミーSkinningBuffer対応(※現在未使用) |
| [[LightManager]] | 平行光源(`DirectionalLight`)・点光源(`PointLight`)・スポットライト(`SpotLight`)とカメラ位置のGPUバインド・外部リソース差替え対応・`defaultLightingMode`/`defaultShininess`管理・ImGui制御(実装クラス名: `LightManger`) |
| [[Particle]] | GPU(Compute Shader)パーティクル・3Dモデル粒子・当たり判定・演出モード0〜5(※現在どのシーンからも未使用) |
| [[演出モードとEditor]] | モード0〜5・JSONプリセット・ImGui Editor・ホットリロード・当たり判定(※Particle 組み込み時の設計メモ) |
| [[マウスと竜巻の操作]] | マウス影響(Sceneビューポート座標変換対応)・左クリック・スペース特殊演出・キー操作一覧(※Particle 組み込み時の設計メモ) |
| [[背景と白テクスチャ]] | white1x1.png(未存在時は1×1白テクスチャをメモリ生成。現行GameSceneでは [[SceneLighting]] が管理) |
| [[ModelLoader]] | `Model` / `RenderMeshInstance` / OBJ・`.glb/.gltf`読込・スキニング/アニメーション更新・連結成分ピボット頂点焼込み結合メッシュ(`LoadClusteredModel`)・行列/UVキャッシュ |
| [[ModelDraw]] | OBJ/glTF描画 + `mergedInstances`切替 + `doubleSided`/`alphaCutout`別PSO・テクスチャ・Skinning CBV(`slot 7`)のステートキャッシュ + 高速3x3逆転置・`LightManger::Bind`経由のライトバインド |
| [[BlendManager]] | ブレンドモード別PSO管理(シングルトン)。`doubleSided`・`alphaCutout`・5要素InputLayout(`INDEX`/`WEIGHT`追加)・RTのα保護 |
| [[TextureManager]] | テクスチャ読込(ファイル・埋め込みメモリ画像/非圧縮RGBA8・DDS/TGA/WIC対応)・自動ミップマップ生成・`WriteToSubresource`転送・SRV・キャッシュ |
| [[Camera]] | 汎用透視投影カメラ(`LookAt`・方向ベクトル取得・`World`/`View`/`Projection`/`ViewProjection`計算) 🆕 |
| [[DebugCamera]] | 自由移動カメラ(`GetTranslation` で点光源・スポットライトの鏡面反射計算にも利用) |

### 入力・音
| ノート | 役割 |
|---|---|
| [[Input]] | キーボード(DirectInput8)+ マウス座標・左ボタン |
| [[DirectInput]] | ゲームパッド(**実体はXInput**)。毎フレーム更新されるが現在は値を未使用 |
| [[Sound]] | XAudio2で音声再生(シングルトン)。WAV解析 + Media Foundation によるデコード |

### 基盤・数学
| ノート | 役割 |
|---|---|
| [[Time]] | 時間管理(デルタタイム・スパイク防止クランプ・`timeScale`・ポーズ・移動平均FPS・`totalTime`) |
| [[Matrix4x4]] | 行列・ベクトル計算 |
| [[Collision]] | 当たり判定ライブラリ(`Sphere`/`AABB`/`Plane`/`Ray`/`Segment`/`Capsule`交差判定・レイキャスト・`InvertMatrix4x4`・`ScreenToWorldRay`)(※判定関数は現在未使用) |
| [[DirectXCommon関数群]] | ヒープ/シェーダー/Assimpモデル読込(`LoadModelFile`・右手系→左手系変換・スキニング/アニメ解析) + `DirectXCommon`(オフスクリーンScene RT・`SetSceneDisplaySrvHandle`・`ResizeSwapChain`・GPU待機・60FPS固定・`DebugConsole`連携`Log`) |
| [[Common構造体]] | Common.h内の共通構造体(`Material::waterTime`/`shininess` / `WorldInverseTranspose` / `CameraForGPU` / `PointLight` / `SpotLight` + スキニング・アニメーション・埋め込みテクスチャ用構造体 / `nlohmann/json`変換マクロ) ✏️ |
| [[WinApp]] | ウィンドウ生成・メッセージ処理・リサイズ検知(`ConsumeResize`)・クラッシュダンプ |
| [[ConvertString]] | string ⇔ wstring (UTF-8) |
| [[ResourceObject]] | COM用自作スマートポインタ(未使用) |
| [[nlohmann_json]] | JSONライブラリ(`save_data.json` / `particle_presets.json`) |

## シェーダー
- [[Object3d.hlsli]] ― 共通の入出力構造体(ボーンインデックス/ウェイト `INDEX0`/`WEIGHT0` 追加)
- [[Object3d_VS]] ― 頂点シェーダー(`gSkinning(b1)` による通常スキニング(`useSkinning==1`)と植生ウェーブ成長アニメ(`useSkinning==2`)対応)
- [[Object3d_PS]] ― ピクセルシェーダー(2値抜き `alpha <= 0.5` discard・ライティング6種: None / Lambert / HalfLambert / Phong / Blinn-Phong / Water(5) + 点光源 + スポットライト。環境が有効なときは影・環境光・葉の透過・波紋) ✏️
- [[PostProcessシェーダー]] ― `Fullscreen.VS` / `BloomExtract.PS` / `GaussianBlur.PS` / `PostProcess.PS`
- [[DebugLineシェーダー]] ― `DebugLine.VS` / `PS`
- [[RootSignatureとCBV対応表]] ― C++とHLSLのレジスタ対応(スロット4:Camera / 5:PointLight / 6:SpotLight / 7:SkinningBuffer / 8:Environment / 9:影 / 10:深度)
- [[Particleシェーダー]] ― Particle.CS / VS / PS / hlsli

## 処理の流れ
- [[初期化フロー]] ✏️ 更新(SrvManager 2048枠・11スロットRS・分割後の `GameScene::Initialize` 反映)
- [[フレームループ]] ✏️ 更新(分割後の `GameScene::Update` 反映)
- [[描画フロー]] ✏️ 更新(分割後の `GameScene::Draw` 反映)
- [[カメラと座標変換]] ✏️ 更新(`Camera` / `GameCameraController` 3モード対応・`SceneModelUtils` 反映)
- [[OBJ読み込みフロー]] ✏️ 更新(`LoadModelFile`・glTF/GLB・埋め込みテクスチャ対応を反映)
- [[テクスチャアップロード]] ✏️ 更新(`SrvManager` 経由の確保・色空間の説明を訂正)

## メモ
- [[気づき・改善候補]] ✏️
- [[用語集]] ✏️