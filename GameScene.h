#pragma once
#include "Engine/Base/BaseScene.h"
#include "Engine/2d/TextureManager.h"
#include "Engine/base/SrvManager.h"
#include "Engine/2d/ContentBrowserPanel.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/3d/Camera.h"
#include "FoliageGrowController.h"

class WinApp;

class GameScene : public BaseScene {
public:
	using BaseScene::BaseScene;

	void Initialize() override;
	void Finalize() override;
	void Update() override;
	void Draw() override;

public:
	void InitializeWhiteTexture(ID3D12Device* device);
	void InitializeResources(ID3D12Device* device, ID3D12GraphicsCommandList* commandList);
	void ResetCameraToPalace();

	// ImGui描画
	void OnDrawFileMenu() override;
	void OnDrawWindowMenu() override;
	void OnDrawEditorPanels() override;
	void DrawToolbarPanel();
	void DrawHierarchyPanel();
	void DrawInspectorPanel();

	// セーブ＆ロード処理
	void SaveGameData(const std::string& filePath = "save_data.json");
	void LoadGameData(const std::string& filePath = "save_data.json");

private:
	enum class InspectorTarget {
		None,
		PalaceStatic,
		Foliage,
		PlayerV2,
		ExtraModel,
		Camera,
		DirectionalLight,
		PointLight,
		SpotLight,
		PostProcess,
		Sound
	};

	Camera camera_;
	DebugCamera debugCamera;
	bool isDebugCamera = false;

	SrvManager* srvManager_ = nullptr;
	ID3D12RootSignature* rootSignature_ = nullptr;
	Sound::SoundData soundData;

	// ライト
	Microsoft::WRL::ComPtr<ID3D12Resource> directionalLightResource;
	DirectionalLight* directionalLightData = nullptr;
	float uiLightDirection[3] = { 0.35f, -0.85f, 0.35f };

	// テクスチャ無しマテリアル（M_Dark / M_LeafCore / M_Water）用 1x1白テクスチャ
	D3D12_GPU_DESCRIPTOR_HANDLE whiteTextureHandle{};
	Microsoft::WRL::ComPtr<ID3D12Resource> whiteTextureResource_;
	uint32_t whiteSrvIndex_ = UINT32_MAX;

	// ForestCanal_Palace_v2 モデル群
	std::shared_ptr<Model> palaceStatic_;
	std::shared_ptr<Model> treeBark_;
	std::shared_ptr<Model> folLeafCore_;
	std::shared_ptr<Model> folCanopy_;
	std::shared_ptr<Model> folHanging_;
	std::shared_ptr<Model> folBushes_;

	// 宮殿全体の Transform（Inspector で位置・回転・スケールを一括調整）
	struct Transform palaceTransform_ = {
		{ 0.05f, 0.05f, 0.05f },
		{ 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f }
	};

	// 植物成長アニメーション（Fキー トグル）
	FoliageGrowController foliage_;

	// Player_v2 (GLB・アニメーション付き)
	std::shared_ptr<Model> playerV2Model_;
	struct Transform playerTransform_ = {
		{ 1.0f, 1.0f, 1.0f },
		{ 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, -15.0f }
	};

	// Content Browser からドラッグ&ドロップ追加された任意モデル用
	std::vector<std::shared_ptr<Model>> extraModels_;

	// カメラ行列
	Matrix4x4 viewMatrix{};
	Matrix4x4 projectionMatrix{};

	// コンテンツブラウザ
	ContentBrowserPanel contentBrowser_;

	// Hierarchy / Inspector 選択状態
	InspectorTarget selectedTarget_ = InspectorTarget::Foliage;
	int selectedExtraModelIndex_ = -1;
	int selectedMeshIndex_ = 0;

	// エディタパネル表示状態
	bool showToolbar_ = true;
	bool showHierarchy_ = true;
	bool showInspector_ = true;
	bool showContentBrowser_ = true;
};