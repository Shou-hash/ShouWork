#pragma once
#include "Engine/Base/BaseScene.h"
#include "Engine/2d/TextureManager.h"
#include "Engine/base/SrvManager.h"
#include "Engine/2d/ContentBrowserPanel.h"
#include "Engine/2d/ImGuiManager.h"
#include <chrono>

class WinApp;

class GameScene : public BaseScene {
public:
	using BaseScene::BaseScene; // コンストラクタを継承

	// 初期化・終了・更新・描画
	void Initialize() override;
	void Finalize() override;
	void Update() override;
	void Draw() override;

public:
	// 内部初期化処理
	void InitializeInput(HWND hwnd, HINSTANCE hInstance);
	void InitializeResources(ID3D12Device* device, ID3D12GraphicsCommandList* commandList);
	void InitializeSphere(ID3D12Device* device);

	// ImGuiを描画
	void OnDrawFileMenu() override;
	void OnDrawWindowMenu() override;
	void OnDrawEditorPanels() override;
	void DrawToolbarPanel();
	void DrawHierarchyPanel();
	void DrawInspectorPanel();

	// 単色背景(white1x1.png を画面全体に引き伸ばす)
	void InitializeBackground(ID3D12Device* device);
	void DrawBackground(ID3D12GraphicsCommandList* commandList);

	// セーブ＆ロード処理
	void SaveGameData(const std::string& filePath = "save_data.json");
	void LoadGameData(const std::string& filePath = "save_data.json");

private:
	// Unity風Inspectorの選択対象
	enum class InspectorTarget {
		None,
		Model,
		CentralPlane,
		Sphere,
		Sprite,
		DirectionalLight,
		PointLight,
		SpotLight,
		Particle,
		Sound
	};

	// SrvManager 保持用ポインタ
	SrvManager* srvManager_ = nullptr;

	// 共通 RootSignature 保持用ポインタ
	ID3D12RootSignature* rootSignature_ = nullptr;

	// Inputクラスのポインタを管理
	std::unique_ptr<Input> input_ = nullptr;

	std::unique_ptr<DirectInput> gamePad;

	DebugCamera debugCamera;
	Sound* soundManager = nullptr;
	Sound::SoundData soundData;
	bool isDebugCamera = false;

	// スプライトの切り取り設定用変数
	Vector2 textureLeftTop = { 0.0f, 0.0f };
	Vector2 textureCutSize = { 100.0f, 100.0f };
	Vector2 textureSize = { 512.0f, 512.0f };

	// Particle クラスのインスタンス
	std::unique_ptr<Particle> particle_ = nullptr;
	bool showParticles = true;

	// ライト
	Microsoft::WRL::ComPtr<ID3D12Resource> directionalLightResource;
	DirectionalLight* directionalLightData = nullptr;
	float uiLightDirection[3] = { 0.0f, -1.0f, 0.0f };

	// 中央モデル (Plane)
	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource;
	TransformationMatrix* wvpData = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource;
	Material* materialData = nullptr;
	struct Transform transform = { {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f} };
	Vector3 uvScale = { 1.0f, 1.0f, 1.0f };
	Vector3 uvRotate = { 0.0f, 0.0f, 0.0f };
	Vector3 uvTranslate = { 0.0f, 0.0f, 0.0f };
	float uiUVScale[2] = { 1.0f, 1.0f };
	float uiUVRotate = 0.0f;
	float uiUVTranslate[2] = { 0.0f, 0.0f };
	bool showModel = true;
	bool useMonsterBall = true;

	// スプライト
	Microsoft::WRL::ComPtr<ID3D12Resource> spriteMaterialResource;
	Material* spriteMaterialData = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> spriteWvpResource;
	TransformationMatrix* spriteWvpData = nullptr;
	struct Transform spriteTransform = { { 300.0f, 300.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 100.0f, 100.0f, 0.0f } };
	Vector3 spriteUVScale = { 1.0f, 1.0f, 1.0f };
	Vector3 spriteUVRotate = { 0.0f, 0.0f, 0.0f };
	Vector3 spriteUVTranslate = { 0.0f, 0.0f, 0.0f };
	float uiSpriteUVScale[2] = { 1.0f, 1.0f };
	float uiSpriteUVRotate = 0.0f;
	float uiSpriteUVTranslate[2] = { 0.0f, 0.0f };
	float uiSpritePosition[2] = { 320.0f, 180.0f };
	float uiSpriteSize[2] = { 320.0f, 180.0f };
	bool showSprite = true;
	int spriteTextureIndex = 0;

	// 球体 (Sphere)
	Microsoft::WRL::ComPtr<ID3D12Resource> sphereVertexResource;
	D3D12_VERTEX_BUFFER_VIEW sphereVertexBufferView{};
	std::vector<VertexData> sphereVertices;
	Microsoft::WRL::ComPtr<ID3D12Resource> sphereMaterialResource;
	Material* sphereMaterialData = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> sphereWvpResource;
	TransformationMatrix* sphereWvpData = nullptr;
	struct Transform sphereTransform = { {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f} };
	Vector3 sphereUVScale = { 1.0f, 1.0f, 1.0f };
	Vector3 sphereUVRotate = { 0.0f, 0.0f, 0.0f };
	Vector3 sphereUVTranslate = { 0.0f, 0.0f, 0.0f };
	float uiSphereUVScale[2] = { 1.0f, 1.0f };
	float uiSphereUVRotate = 0.0f;
	float uiSphereUVTranslate[2] = { 0.0f, 0.0f };
	float sphereRotate[3] = { 0.0f, 0.0f, 0.0f };
	bool showSphere = true;
	int sphereTextureIndex = 0;

	// モデル・テクスチャデータ
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU1{};
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU2{};
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleGPU3{};
	D3D12_GPU_DESCRIPTOR_HANDLE textureSrvHandleCircle{};
	std::vector<std::shared_ptr<Model>> modelEntries;
	std::shared_ptr<Model> playerModel_;
	std::shared_ptr<Model> worldModel_; // 追加
	std::shared_ptr<Model> planeModel;

	// 砂漠モードでのplayerモデル当たり判定設定
	Vector3 playerColliderOffset_ = { 0.0f, 1.0f, 0.0f };
	float playerColliderBaseRadius_ = 1.2f;

	// カメラ行列
	Matrix4x4 viewMatrix{};
	Matrix4x4 projectionMatrix{};

	// 演出モード (0:従来 / 1:砂漠 / 2:花びら / 3:嵐の夜 / 4:雪景色 / 5:サイバーパンク / 6:World) ※1~7キーでも切替
	int sceneMode_ = 0;
	D3D12_GPU_DESCRIPTOR_HANDLE whiteTextureHandle{};
	Microsoft::WRL::ComPtr<ID3D12Resource> whiteTextureResource_;
	uint32_t whiteSrvIndex_ = UINT32_MAX;
	Microsoft::WRL::ComPtr<ID3D12Resource> bgVertexResource;
	D3D12_VERTEX_BUFFER_VIEW bgVertexBufferView{};
	Microsoft::WRL::ComPtr<ID3D12Resource> bgMaterialResource;
	Material* bgMaterialData = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> bgWvpResource;

	// ブレンドモード変数
	BlendMode planeBlendMode_ = kBlendModeNormal;
	BlendMode sphereBlendMode_ = kBlendModeNormal;
	BlendMode spriteBlendMode_ = kBlendModeNormal;

	// コンテンツブラウザ & ドラッグ&ドロップ用テクスチャ
	ContentBrowserPanel contentBrowser_;
	D3D12_GPU_DESCRIPTOR_HANDLE customPlaneTexture_{};
	D3D12_GPU_DESCRIPTOR_HANDLE customSphereTexture_{};
	D3D12_GPU_DESCRIPTOR_HANDLE customSpriteTexture_{};

	// Hierarchy / Inspector 選択状態
	InspectorTarget selectedTarget_ = InspectorTarget::None;
	int selectedModelIndex_ = -1;
	int selectedMeshIndex_ = 0;

	// 各エディタパネルの表示状態（Windowメニューから開閉可能）
	bool showToolbar_ = true;
	bool showHierarchy_ = true;
	bool showInspector_ = true;
	bool showContentBrowser_ = true;

	// 非スキニング描画（CentralPlane / Sphere / Sprite / 背景）用の共通ダミー SkinningBuffer (useSkinning = 0)
	Microsoft::WRL::ComPtr<ID3D12Resource> defaultSkinningResource_;

	// アニメーション更新用 deltaTime 計測
	std::chrono::steady_clock::time_point lastUpdateTime_{};
	bool hasLastUpdateTime_ = false;
};