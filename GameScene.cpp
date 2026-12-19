#define NOMINMAX
#include "GameScene.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/Base/WinApp.h"
#include "Engine/2d/TextureManager.h"
#include "Engine/Base/SrvManager.h"
#include "Engine/Base/SceneManager.h"
#include "Engine/2d/DebugConsole.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_set>

namespace {
	Matrix4x4 MakeInverseTranspose(const Matrix4x4& m) {
		const double m00 = m.m[0][0], m01 = m.m[0][1], m02 = m.m[0][2];
		const double m10 = m.m[1][0], m11 = m.m[1][1], m12 = m.m[1][2];
		const double m20 = m.m[2][0], m21 = m.m[2][1], m22 = m.m[2][2];

		const double c00 = m11 * m22 - m12 * m21;
		const double c01 = m12 * m20 - m10 * m22;
		const double c02 = m10 * m21 - m11 * m20;
		const double det = m00 * c00 + m01 * c01 + m02 * c02;
		if (std::abs(det) < 1e-24) {
			return MakeIdentity4x4();
		}
		const double invDet = 1.0 / det;

		Matrix4x4 r{};
		r.m[0][0] = static_cast<float>(c00 * invDet);
		r.m[0][1] = static_cast<float>(c01 * invDet);
		r.m[0][2] = static_cast<float>(c02 * invDet);
		r.m[1][0] = static_cast<float>((m21 * m02 - m22 * m01) * invDet);
		r.m[1][1] = static_cast<float>((m22 * m00 - m20 * m02) * invDet);
		r.m[1][2] = static_cast<float>((m20 * m01 - m21 * m00) * invDet);
		r.m[2][0] = static_cast<float>((m01 * m12 - m02 * m11) * invDet);
		r.m[2][1] = static_cast<float>((m02 * m10 - m00 * m12) * invDet);
		r.m[2][2] = static_cast<float>((m00 * m11 - m01 * m10) * invDet);
		r.m[3][3] = 1.0f;
		return r;
	}

	std::shared_ptr<Model> LoadModelIfExists(const std::string& path, const std::string& name) {
		std::error_code ec;
		if (!std::filesystem::exists(path, ec) || ec) {
			DebugConsole::LogError("Model file not found: " + path);
			return nullptr;
		}
		return Model::CreateFromFile(path, name);
	}

	std::shared_ptr<Model> LoadClusteredIfExists(
		const std::string& path,
		const std::string& name,
		ClusterPivotMode pivotMode,
		size_t maxClusters)
	{
		std::error_code ec;
		if (!std::filesystem::exists(path, ec) || ec) {
			DebugConsole::LogError("Plant model file not found: " + path);
			return nullptr;
		}
		return ModelLoader::LoadClusteredModel(path, name, pivotMode, maxClusters);
	}
}

void GameScene::Finalize() {
	if (ctx_.sound) {
		ctx_.sound->SoundUnload(&soundData);
	}
	if (srvManager_ && whiteSrvIndex_ != UINT32_MAX) {
		srvManager_->Free(whiteSrvIndex_);
		whiteSrvIndex_ = UINT32_MAX;
	}
}

void GameScene::Initialize() {
	ID3D12Device* device = ctx_.dxCommon->GetDevice();
	ID3D12GraphicsCommandList* commandList = ctx_.dxCommon->GetCommandList();

	if (ctx_.sound) {
		soundData = ctx_.sound->SoundLoadWave("Resources/fanfare.wav");
		ctx_.sound->SoundPlayWave(soundData);
	}

	contentBrowser_.Initialize("Resources");

	srvManager_ = ctx_.srvManager;
	rootSignature_ = ctx_.rootSignature;

	camera_.Initialize();
	debugCamera.Initialize();
	ResetCameraToPalace();

	viewMatrix = camera_.GetViewMatrix();
	projectionMatrix = camera_.GetProjectionMatrix();

	InitializeWhiteTexture(device);
	InitializeResources(device, commandList);

	DebugConsole::LogInfo("GameScene initialized (ForestCanal_Palace_v2 + Player_v2).");
}

void GameScene::ResetCameraToPalace() {
	const float refScale = std::max({ std::abs(palaceTransform_.scale.x), std::abs(palaceTransform_.scale.y), std::abs(palaceTransform_.scale.z), 0.01f });
	const float dist = 1100.0f * refScale;
	const Vector3 target = {
		palaceTransform_.translate.x,
		palaceTransform_.translate.y + 200.0f * refScale,
		palaceTransform_.translate.z
	};
	const Vector3 pos = {
		target.x,
		target.y + 40.0f * refScale,
		target.z - dist
	};

	camera_.SetFarClip(5000.0f);
	camera_.SetTranslate(pos);
	camera_.LookAt(target);

	debugCamera.SetFarClip(5000.0f);
	debugCamera.SetMoveSpeed(std::max(0.2f, 16.0f * refScale));
	debugCamera.SetTranslation(pos);
	debugCamera.SetRotation(camera_.GetRotate());
}

void GameScene::InitializeWhiteTexture(ID3D12Device* device) {
	std::error_code ec;
	if (std::filesystem::exists("Resources/white1x1.png", ec) && !ec) {
		whiteTextureHandle = TextureManager::GetInstance()->LoadTextureAndCreateSRV("Resources/white1x1.png");
		return;
	}

	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = 1;
	resourceDesc.Height = 1;
	resourceDesc.MipLevels = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_CUSTOM;
	heapProperties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
	heapProperties.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;

	HRESULT hr = device->CreateCommittedResource(
		&heapProperties,
		D3D12_HEAP_FLAG_NONE,
		&resourceDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&whiteTextureResource_));
	assert(SUCCEEDED(hr));

	uint32_t whitePixel = 0xFFFFFFFF;
	hr = whiteTextureResource_->WriteToSubresource(0, nullptr, &whitePixel, sizeof(uint32_t), sizeof(uint32_t));
	assert(SUCCEEDED(hr));

	whiteSrvIndex_ = srvManager_->Allocate();
	srvManager_->CreateSRVforTexture2D(whiteSrvIndex_, whiteTextureResource_.Get(), DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 1);
	whiteTextureHandle = srvManager_->GetGPUDescriptorHandle(whiteSrvIndex_);
}

void GameScene::InitializeResources(ID3D12Device* device, ID3D12GraphicsCommandList* commandList) {
	directionalLightResource = CreateBufferResource(device, sizeof(DirectionalLight));
	directionalLightResource->Map(0, nullptr, reinterpret_cast<void**>(&directionalLightData));
	directionalLightData->color = { 1.0f, 0.98f, 0.92f, 1.0f };
	directionalLightData->direction = { 0.35f, -0.85f, 0.35f };
	directionalLightData->intensity = 1.2f;

	// M_Dark / M_LeafCore / M_Water が uvChecker にならないよう 1x1白テクスチャをデフォルトに設定
	ModelLoader::Initialize(device, commandList, whiteTextureHandle);
	ModelDraw::Initialize(commandList, directionalLightResource.Get());

	const std::string palaceDir = "Resources/ForestCanal_Palace_v2/";
	palaceStatic_ = LoadModelIfExists(palaceDir + "ForestCanal_Palace_v2_Static.obj", "Palace_Static");

	// アニメ中クラスタ数を計 164 以下に削減（静止時は結合メッシュで5ドローコール）
	treeBark_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_TREE_Bark.obj", "TREE_Bark", ClusterPivotMode::Bottom, 32);
	folBushes_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_Bushes.obj", "FOL_Bushes", ClusterPivotMode::Bottom, 32);
	folLeafCore_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_LeafCore.obj", "FOL_LeafCore", ClusterPivotMode::Center, 32);
	folCanopy_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_Canopy.obj", "FOL_Canopy", ClusterPivotMode::Center, 36);
	folHanging_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_Hanging.obj", "FOL_Hanging", ClusterPivotMode::Top, 32);

	// 描画ステート最適化: MTLがすべて d=1.0 のためブレンドOFF、葉・蔓のみ両面描画＋カットアウト
	if (palaceStatic_) {
		for (auto& inst : palaceStatic_->instances) {
			const bool isFoliage = (inst.materialName.find("Foliage") != std::string::npos);
			inst.blendMode = kBlendModeNone;
			inst.doubleSided = isFoliage;
			inst.alphaCutout = isFoliage;
		}
	}
	if (treeBark_) { treeBark_->SetRenderState(kBlendModeNone, false, false); }
	if (folLeafCore_) { folLeafCore_->SetRenderState(kBlendModeNone, false, false); }
	if (folBushes_) { folBushes_->SetRenderState(kBlendModeNone, true, true); }
	if (folCanopy_) { folCanopy_->SetRenderState(kBlendModeNone, true, true); }
	if (folHanging_) { folHanging_->SetRenderState(kBlendModeNone, true, true); }

	// 幹クラスタの中心をウェーブの起点に設定（Assimp X反転後の左手系座標）
	Vector3 waveOrigin = { 13.38f, 0.0f, -25.08f };
	if (treeBark_ && !treeBark_->instances.empty()) {
		Vector3 sum = { 0.0f, 0.0f, 0.0f };
		for (const auto& inst : treeBark_->instances) {
			sum.x += inst.pivot.x;
			sum.y += inst.pivot.y;
			sum.z += inst.pivot.z;
		}
		const float invN = 1.0f / static_cast<float>(treeBark_->instances.size());
		waveOrigin = { sum.x * invN, sum.y * invN, sum.z * invN };
	}

	foliage_.Clear();
	foliage_.RegisterClusteredModel(treeBark_, PlantRole::Trunk, waveOrigin);
	foliage_.RegisterClusteredModel(folBushes_, PlantRole::Bush, waveOrigin);
	foliage_.RegisterClusteredModel(folLeafCore_, PlantRole::LeafCore, waveOrigin);
	foliage_.RegisterClusteredModel(folCanopy_, PlantRole::Canopy, waveOrigin);
	foliage_.RegisterClusteredModel(folHanging_, PlantRole::Hanging, waveOrigin);
	foliage_.ResetHidden();

	playerV2Model_ = LoadModelIfExists("Resources/Characters_v2/Player/Player.glb", "Player_v2");
}

void GameScene::SaveGameData(const std::string& filePath) {
	json j;
	j["palaceTransform"] = palaceTransform_;
	j["playerTransform"] = playerTransform_;
	j["uiLightDirection"] = { uiLightDirection[0], uiLightDirection[1], uiLightDirection[2] };
	if (directionalLightData) {
		j["lightColor"] = Vector4{ directionalLightData->color.x, directionalLightData->color.y, directionalLightData->color.z, directionalLightData->color.w };
		j["lightIntensity"] = directionalLightData->intensity;
	}
	j["foliageDuration"] = foliage_.GetTotalDuration();
	j["foliageWaveSpread"] = foliage_.GetWaveSpread();
	j["cameraTranslate"] = camera_.GetTranslate();
	j["cameraRotate"] = camera_.GetRotate();
	j["cameraFarClip"] = camera_.GetFarClip();
	j["debugCamMoveSpeed"] = debugCamera.GetMoveSpeed();

	std::ofstream file(filePath);
	if (file.is_open()) {
		file << j.dump(4);
		DebugConsole::LogInfo("Saved scene data: " + filePath);
	}
	else {
		DebugConsole::LogError("Failed to save scene data: " + filePath);
	}
}

void GameScene::LoadGameData(const std::string& filePath) {
	std::ifstream file(filePath);
	if (!file.is_open()) {
		DebugConsole::LogWarning("Save file not found: " + filePath);
		return;
	}

	json j;
	file >> j;

	if (j.contains("palaceTransform")) { palaceTransform_ = j["palaceTransform"].get<struct Transform>(); }
	if (j.contains("playerTransform")) { playerTransform_ = j["playerTransform"].get<struct Transform>(); }
	if (j.contains("uiLightDirection")) {
		auto v = j["uiLightDirection"].get<std::vector<float>>();
		if (v.size() >= 3) { uiLightDirection[0] = v[0]; uiLightDirection[1] = v[1]; uiLightDirection[2] = v[2]; }
	}
	if (directionalLightData) {
		if (j.contains("lightColor")) {
			auto col = j["lightColor"].get<Vector4>();
			directionalLightData->color = { col.x, col.y, col.z, col.w };
		}
		if (j.contains("lightIntensity")) {
			directionalLightData->intensity = j["lightIntensity"].get<float>();
		}
	}
	if (j.contains("foliageDuration")) { foliage_.SetTotalDuration(j["foliageDuration"].get<float>()); }
	if (j.contains("foliageWaveSpread")) { foliage_.SetWaveSpread(j["foliageWaveSpread"].get<float>()); }
	if (j.contains("cameraTranslate")) { camera_.SetTranslate(j["cameraTranslate"].get<Vector3>()); }
	if (j.contains("cameraRotate")) { camera_.SetRotate(j["cameraRotate"].get<Vector3>()); }
	if (j.contains("cameraFarClip")) {
		float farClip = j["cameraFarClip"].get<float>();
		camera_.SetFarClip(farClip);
		debugCamera.SetFarClip(farClip);
	}
	if (j.contains("debugCamMoveSpeed")) { debugCamera.SetMoveSpeed(j["debugCamMoveSpeed"].get<float>()); }

	DebugConsole::LogInfo("Loaded scene data: " + filePath);
}

void GameScene::Update() {
	bool blockGameKeyboard = false;
#ifdef USE_IMGUI
	const ImGuiIO& io = ImGui::GetIO();
	blockGameKeyboard =
		io.WantTextInput ||
		ImGui::IsAnyItemActive() ||
		ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
#endif

	if (!blockGameKeyboard && ctx_.input) {
		if (ctx_.input->TriggerKey(DIK_F)) {
			foliage_.TriggerToggle();
		}
		if (ctx_.input->TriggerKey(DIK_TAB)) {
			isDebugCamera = !isDebugCamera;
			if (isDebugCamera) {
				debugCamera.SetTranslation(camera_.GetTranslate());
				debugCamera.SetRotation(camera_.GetRotate());
			}
			else {
				camera_.SetTranslate(debugCamera.GetTranslation());
				camera_.SetRotate(debugCamera.GetRotation());
			}
		}
		const bool ctrlDown = ctx_.input->PushKey(DIK_LCONTROL) || ctx_.input->PushKey(DIK_RCONTROL);
		if (ctrlDown && ctx_.input->TriggerKey(DIK_S)) {
			SaveGameData();
		}
		if (ctrlDown && ctx_.input->TriggerKey(DIK_L)) {
			LoadGameData();
		}
		if (ctx_.input->TriggerKey(DIK_ESCAPE)) {
			SceneManager::GetInstance()->ChangeScene("TITLE");
		}
	}

	if (isDebugCamera) {
		if (!blockGameKeyboard && ctx_.input) {
			debugCamera.Update(ctx_.input);
		}
		viewMatrix = debugCamera.GetViewMatrix();
		projectionMatrix = debugCamera.GetProjectionMatrix();
	}
	else {
		camera_.Update();
		viewMatrix = camera_.GetViewMatrix();
		projectionMatrix = camera_.GetProjectionMatrix();
	}

	if (directionalLightData) {
		float len = std::sqrt(
			uiLightDirection[0] * uiLightDirection[0] +
			uiLightDirection[1] * uiLightDirection[1] +
			uiLightDirection[2] * uiLightDirection[2]);
		if (len > 1e-6f) {
			directionalLightData->direction = {
				uiLightDirection[0] / len,
				uiLightDirection[1] / len,
				uiLightDirection[2] / len
			};
		}
		else {
			directionalLightData->direction = { 0.0f, -1.0f, 0.0f };
		}
	}

	const float animDeltaTime = Time::GetDeltaTime();

	foliage_.Update(animDeltaTime);

	if (playerV2Model_) {
		playerV2Model_->UpdateAnimation(animDeltaTime);
	}

	// UVが変化したインスタンスだけ行列を再生成
	auto UpdateModelUV = [](const std::shared_ptr<Model>& model) {
		if (!model) { return; }
		auto UpdateList = [](std::vector<RenderMeshInstance>& list) {
			for (auto& inst : list) {
				if (!inst.materialData) { continue; }
				const bool unchanged = inst.uvCacheValid &&
					inst.cachedUvScale[0] == inst.uiUVScale[0] &&
					inst.cachedUvScale[1] == inst.uiUVScale[1] &&
					inst.cachedUvRotate == inst.uiUVRotate &&
					inst.cachedUvTranslate[0] == inst.uiUVTranslate[0] &&
					inst.cachedUvTranslate[1] == inst.uiUVTranslate[1];
				if (unchanged) { continue; }

				inst.uvScale.x = inst.uiUVScale[0];
				inst.uvScale.y = inst.uiUVScale[1];
				inst.uvRotate.z = inst.uiUVRotate * (std::numbers::pi_v<float> / 180.0f);
				inst.uvTranslate.x = inst.uiUVTranslate[0];
				inst.uvTranslate.y = inst.uiUVTranslate[1];
				inst.materialData->uvTransform = MakeUVTransformMatrix(inst.uvScale, inst.uvRotate, inst.uvTranslate);

				inst.cachedUvScale[0] = inst.uiUVScale[0];
				inst.cachedUvScale[1] = inst.uiUVScale[1];
				inst.cachedUvRotate = inst.uiUVRotate;
				inst.cachedUvTranslate[0] = inst.uiUVTranslate[0];
				inst.cachedUvTranslate[1] = inst.uiUVTranslate[1];
				inst.uvCacheValid = true;
			}
			};
		UpdateList(model->instances);
		UpdateList(model->mergedInstances);
		};

	UpdateModelUV(palaceStatic_);
	UpdateModelUV(playerV2Model_);

	std::unordered_set<Model*> updatedAnimModels;
	for (auto& model : extraModels_) {
		if (!model) { continue; }
		if (updatedAnimModels.insert(model.get()).second) {
			model->UpdateAnimation(animDeltaTime);
		}
		UpdateModelUV(model);
		for (auto& inst : model->instances) {
			if (inst.wvpData) {
				Matrix4x4 mWorld = MakeAffineMatrix(inst.transform.scale, inst.transform.rotate, inst.transform.translate);
				inst.wvpData->WVP = Multiply(mWorld, Multiply(viewMatrix, projectionMatrix));
				inst.wvpData->World = mWorld;
				inst.wvpData->WorldInverseTranspose = MakeInverseTranspose(mWorld);
			}
		}
	}
}

void GameScene::OnDrawFileMenu() {
#ifdef USE_IMGUI
	if (ImGui::MenuItem("Save Scene", "Ctrl+S")) { SaveGameData(); }
	if (ImGui::MenuItem("Load Scene", "Ctrl+L")) { LoadGameData(); }
#endif
}

void GameScene::OnDrawWindowMenu() {
#ifdef USE_IMGUI
	ImGui::MenuItem("Toolbar", nullptr, &showToolbar_);
	ImGui::MenuItem("Hierarchy", nullptr, &showHierarchy_);
	ImGui::MenuItem("Inspector", nullptr, &showInspector_);
	ImGui::MenuItem("Content Browser", nullptr, &showContentBrowser_);
	if (auto* console = DebugConsole::GetInstance()) {
		ImGui::MenuItem("Console", nullptr, console->GetOpenPtr());
	}
#endif
}

void GameScene::OnDrawEditorPanels() {
#ifdef USE_IMGUI
	DrawToolbarPanel();
	DrawHierarchyPanel();
	DrawInspectorPanel();
	contentBrowser_.Draw(&showContentBrowser_);
	if (auto* console = DebugConsole::GetInstance()) {
		console->Draw();
	}
#endif
}

void GameScene::DrawToolbarPanel() {
#ifdef USE_IMGUI
	if (!showToolbar_) { return; }
	if (ImGui::Begin("Toolbar", &showToolbar_)) {
		if (ImGui::Button("Save", ImVec2(60, 24))) { SaveGameData(); }
		ImGui::SameLine();
		if (ImGui::Button("Load", ImVec2(60, 24))) { LoadGameData(); }
		ImGui::SameLine();
		if (ImGui::Checkbox("Debug Camera (Tab)", &isDebugCamera)) {
			if (isDebugCamera) {
				debugCamera.SetTranslation(camera_.GetTranslate());
				debugCamera.SetRotation(camera_.GetRotate());
			}
			else {
				camera_.SetTranslate(debugCamera.GetTranslation());
				camera_.SetRotate(debugCamera.GetRotation());
			}
		}
		ImGui::SameLine();
		if (ImGui::Button(foliage_.IsTargetVisible() ? "Hide Foliage (F)" : "Grow Foliage (F)")) {
			foliage_.TriggerToggle();
		}
		ImGui::SameLine();
		if (ImGui::Button("Focus Palace")) {
			ResetCameraToPalace();
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset Layout")) {
			resetDockLayout_ = true;
		}
		ImGui::SameLine();
		bool paused = Time::IsPaused();
		if (ImGui::Button(paused ? "Resume" : "Pause", ImVec2(68, 24))) {
			Time::SetPaused(!paused);
		}
		ImGui::SameLine();
		float timeScale = Time::GetTimeScale();
		ImGui::SetNextItemWidth(85.0f);
		if (ImGui::SliderFloat("Speed", &timeScale, 0.0f, 3.0f, "%.2fx")) {
			Time::SetTimeScale(timeScale);
		}
		ImGui::SameLine();
		ImGui::Text("FPS: %.1f", Time::GetFPS());
	}
	ImGui::End();
#endif
}

void GameScene::DrawHierarchyPanel() {
#ifdef USE_IMGUI
	if (!showHierarchy_) { return; }
	ImGui::Begin("Hierarchy", &showHierarchy_);

	if (ImGui::CollapsingHeader("Main Scene", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Selectable("ForestCanal Palace (Static)", selectedTarget_ == InspectorTarget::PalaceStatic)) {
			selectedTarget_ = InspectorTarget::PalaceStatic;
			selectedMeshIndex_ = 0;
		}
		if (ImGui::Selectable("Foliage Growth (F Key)", selectedTarget_ == InspectorTarget::Foliage)) {
			selectedTarget_ = InspectorTarget::Foliage;
		}
		if (ImGui::Selectable("Player_v2 (GLB)", selectedTarget_ == InspectorTarget::PlayerV2)) {
			selectedTarget_ = InspectorTarget::PlayerV2;
			selectedMeshIndex_ = 0;
		}
	}

	if (ImGui::CollapsingHeader("Camera / Lights / System", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Selectable("Camera", selectedTarget_ == InspectorTarget::Camera)) {
			selectedTarget_ = InspectorTarget::Camera;
		}
		if (ImGui::Selectable("Directional Light", selectedTarget_ == InspectorTarget::DirectionalLight)) {
			selectedTarget_ = InspectorTarget::DirectionalLight;
		}
		if (ImGui::Selectable("Point Light", selectedTarget_ == InspectorTarget::PointLight)) {
			selectedTarget_ = InspectorTarget::PointLight;
		}
		if (ImGui::Selectable("Spot Light", selectedTarget_ == InspectorTarget::SpotLight)) {
			selectedTarget_ = InspectorTarget::SpotLight;
		}
		if (ImGui::Selectable("Post Process", selectedTarget_ == InspectorTarget::PostProcess)) {
			selectedTarget_ = InspectorTarget::PostProcess;
		}
		if (ImGui::Selectable("Audio (Sound)", selectedTarget_ == InspectorTarget::Sound)) {
			selectedTarget_ = InspectorTarget::Sound;
		}
	}

	if (!extraModels_.empty() && ImGui::CollapsingHeader("Added Models", ImGuiTreeNodeFlags_DefaultOpen)) {
		for (int i = 0; i < static_cast<int>(extraModels_.size()); ++i) {
			ImGui::PushID(i);
			bool isSelected = (selectedTarget_ == InspectorTarget::ExtraModel && selectedExtraModelIndex_ == i);
			std::string label = std::format("{} [{}]", extraModels_[i]->name, i);
			if (ImGui::Selectable(label.c_str(), isSelected)) {
				selectedTarget_ = InspectorTarget::ExtraModel;
				selectedExtraModelIndex_ = i;
				selectedMeshIndex_ = 0;
			}
			if (ImGui::BeginPopupContextItem()) {
				if (ImGui::MenuItem("Delete")) {
					extraModels_.erase(extraModels_.begin() + i);
					if (selectedExtraModelIndex_ == i) {
						selectedTarget_ = InspectorTarget::None;
						selectedExtraModelIndex_ = -1;
					}
					else if (selectedExtraModelIndex_ > i) {
						selectedExtraModelIndex_--;
					}
					ImGui::EndPopup();
					ImGui::PopID();
					break;
				}
				ImGui::EndPopup();
			}
			ImGui::PopID();
		}
	}

	ImGui::Separator();
	ImGui::TextDisabled("Drop .obj / .gltf / .glb here to add");
	ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, std::max(40.0f, ImGui::GetContentRegionAvail().y)));
	if (ImGui::BeginDragDropTarget()) {
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM")) {
			std::string droppedPath(static_cast<const char*>(payload->Data));
			std::filesystem::path p(droppedPath);
			std::string ext = p.extension().string();
			std::transform(ext.begin(), ext.end(), ext.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			if (ext == ".obj" || ext == ".gltf" || ext == ".glb") {
				auto newModel = Model::CreateFromFile(droppedPath);
				if (newModel) {
					extraModels_.push_back(newModel);
					selectedTarget_ = InspectorTarget::ExtraModel;
					selectedExtraModelIndex_ = static_cast<int>(extraModels_.size()) - 1;
					selectedMeshIndex_ = 0;
				}
			}
		}
		ImGui::EndDragDropTarget();
	}

	ImGui::End();
#endif
}

void GameScene::DrawInspectorPanel() {
#ifdef USE_IMGUI
	if (!showInspector_) { return; }

	static const char* blendModeNames[] = {
		"None", "Normal", "Add", "Subtract", "Multiply", "Screen"
	};
	static const char* lightingTypes5[] = {
		"None (0)", "Lambert (1)", "Half Lambert (2)", "Phong (3)", "Blinn-Phong (4)"
	};

	auto DrawPalaceTransformUI = [&]() {
		if (ImGui::CollapsingHeader("Palace Transform (All Parts)", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat3("Position", &palaceTransform_.translate.x, 0.2f);
			ImGui::DragFloat3("Rotation", &palaceTransform_.rotate.x, 0.01f);
			ImGui::DragFloat3("Scale", &palaceTransform_.scale.x, 0.005f, 0.001f, 5.0f, "%.4f");
			if (ImGui::Button("Scale 0.02")) { palaceTransform_.scale = { 0.02f, 0.02f, 0.02f }; }
			ImGui::SameLine();
			if (ImGui::Button("0.05")) { palaceTransform_.scale = { 0.05f, 0.05f, 0.05f }; }
			ImGui::SameLine();
			if (ImGui::Button("0.1")) { palaceTransform_.scale = { 0.1f, 0.1f, 0.1f }; }
			ImGui::SameLine();
			if (ImGui::Button("1.0")) { palaceTransform_.scale = { 1.0f, 1.0f, 1.0f }; }
		}
		};

	ImGui::Begin("Inspector", &showInspector_);

	switch (selectedTarget_) {
	case InspectorTarget::None:
		ImGui::TextDisabled("Select an object in Hierarchy.");
		break;

	case InspectorTarget::PalaceStatic:
		ImGui::Text("ForestCanal Palace (Static)");
		ImGui::Separator();
		DrawPalaceTransformUI();

		if (palaceStatic_ && !palaceStatic_->instances.empty()) {
			if (ImGui::CollapsingHeader("Static Mesh Material")) {
				selectedMeshIndex_ = std::clamp(selectedMeshIndex_, 0, static_cast<int>(palaceStatic_->instances.size()) - 1);
				auto& cur = palaceStatic_->instances[selectedMeshIndex_];
				std::string preview = std::format("[{}] {} ({})", selectedMeshIndex_, cur.name, cur.materialName);
				if (ImGui::BeginCombo("Sub-Mesh", preview.c_str())) {
					for (int i = 0; i < static_cast<int>(palaceStatic_->instances.size()); ++i) {
						auto& m = palaceStatic_->instances[i];
						std::string item = std::format("[{}] {} ({})", i, m.name, m.materialName);
						if (ImGui::Selectable(item.c_str(), i == selectedMeshIndex_)) {
							selectedMeshIndex_ = i;
						}
					}
					ImGui::EndCombo();
				}
				auto& inst = palaceStatic_->instances[selectedMeshIndex_];
				ImGui::Checkbox("Visible", &inst.visible);
				ImGui::Checkbox("Double Sided", &inst.doubleSided);
				ImGui::Checkbox("Alpha Cutout", &inst.alphaCutout);
				int blendIdx = static_cast<int>(inst.blendMode);
				if (ImGui::Combo("Blend Mode", &blendIdx, blendModeNames, IM_ARRAYSIZE(blendModeNames))) {
					inst.blendMode = static_cast<BlendMode>(blendIdx);
				}
				if (inst.materialData) {
					ImGui::ColorEdit4("Color", &inst.materialData->color.x);
					int lighting = inst.materialData->enableLighting;
					if (ImGui::Combo("Lighting Mode", &lighting, lightingTypes5, IM_ARRAYSIZE(lightingTypes5))) {
						inst.materialData->enableLighting = lighting;
					}
					ImGui::DragFloat("Shininess", &inst.materialData->shininess, 0.5f, 1.0f, 256.0f);
				}
			}
		}
		else {
			ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "ForestCanal_Palace_v2_Static.obj is not loaded.");
		}
		break;

	case InspectorTarget::Foliage:
		ImGui::Text("Foliage Grow Controller (Toggle: F Key)");
		ImGui::Separator();
		ImGui::Text("State: %s", foliage_.IsTargetVisible() ? "Grown (Visible)" : "Hidden");
		ImGui::Text("Draw Mode: %s", foliage_.GetActiveDrawMode());
		if (ImGui::Button("Toggle Grow / Hide (F)", ImVec2(180.0f, 28.0f))) {
			foliage_.TriggerToggle();
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset Hidden", ImVec2(110.0f, 28.0f))) {
			foliage_.ResetHidden();
		}

		{
			float prog = foliage_.GetProgress();
			if (ImGui::SliderFloat("Progress", &prog, 0.0f, 1.0f, "%.3f")) {
				foliage_.SetProgress(prog);
			}
			float dur = foliage_.GetTotalDuration();
			if (ImGui::SliderFloat("Total Duration (s)", &dur, 0.2f, 10.0f, "%.2f")) {
				foliage_.SetTotalDuration(dur);
			}
			float spread = foliage_.GetWaveSpread();
			if (ImGui::SliderFloat("Wave Spread", &spread, 0.0f, 0.5f, "%.2f")) {
				foliage_.SetWaveSpread(spread);
			}
		}

		ImGui::Separator();
		ImGui::Text("Clusters Registered: %zu", foliage_.GetRegisteredCount());
		ImGui::BulletText("TREE_Bark:    %zu clusters / %zu merged", treeBark_ ? treeBark_->instances.size() : 0, treeBark_ ? treeBark_->mergedInstances.size() : 0);
		ImGui::BulletText("FOL_Bushes:   %zu clusters / %zu merged", folBushes_ ? folBushes_->instances.size() : 0, folBushes_ ? folBushes_->mergedInstances.size() : 0);
		ImGui::BulletText("FOL_LeafCore: %zu clusters / %zu merged", folLeafCore_ ? folLeafCore_->instances.size() : 0, folLeafCore_ ? folLeafCore_->mergedInstances.size() : 0);
		ImGui::BulletText("FOL_Canopy:   %zu clusters / %zu merged", folCanopy_ ? folCanopy_->instances.size() : 0, folCanopy_ ? folCanopy_->mergedInstances.size() : 0);
		ImGui::BulletText("FOL_Hanging:  %zu clusters / %zu merged", folHanging_ ? folHanging_->instances.size() : 0, folHanging_ ? folHanging_->mergedInstances.size() : 0);

		ImGui::Separator();
		DrawPalaceTransformUI();
		break;

	case InspectorTarget::PlayerV2:
		ImGui::Text("Player_v2 (Resources/Characters_v2/Player/Player.glb)");
		ImGui::Separator();
		if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
			ImGui::DragFloat3("Position", &playerTransform_.translate.x, 0.1f);
			ImGui::DragFloat3("Rotation", &playerTransform_.rotate.x, 0.02f);
			ImGui::DragFloat3("Scale", &playerTransform_.scale.x, 0.05f, 0.01f, 50.0f);
		}
		if (playerV2Model_) {
			if (playerV2Model_->hasSkinning || !playerV2Model_->animations.empty()) {
				if (ImGui::CollapsingHeader("Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::Text("Skinning: %s | Bones: %zu | Clips: %zu",
						playerV2Model_->hasSkinning ? "Yes" : "No",
						playerV2Model_->skeleton.joints.size(),
						playerV2Model_->animations.size());

					if (!playerV2Model_->animations.empty()) {
						size_t safeIdx = std::min(playerV2Model_->currentAnimationIndex, playerV2Model_->animations.size() - 1);
						std::string currentName = playerV2Model_->GetAnimationName(safeIdx);
						if (ImGui::BeginCombo("Clip", currentName.c_str())) {
							for (size_t aIdx = 0; aIdx < playerV2Model_->animations.size(); ++aIdx) {
								bool isSelected = (safeIdx == aIdx);
								std::string clipLabel = std::format("{}##anim_{}", playerV2Model_->GetAnimationName(aIdx), aIdx);
								if (ImGui::Selectable(clipLabel.c_str(), isSelected)) {
									playerV2Model_->PlayAnimation(aIdx, playerV2Model_->loopAnimation, true);
								}
								if (isSelected) {
									ImGui::SetItemDefaultFocus();
								}
							}
							ImGui::EndCombo();
						}
						if (ImGui::Button(playerV2Model_->isPlayingAnimation ? "Pause" : "Play", ImVec2(72.0f, 0.0f))) {
							playerV2Model_->isPlayingAnimation = !playerV2Model_->isPlayingAnimation;
						}
						ImGui::SameLine();
						if (ImGui::Button("Restart", ImVec2(72.0f, 0.0f))) {
							playerV2Model_->PlayAnimation(safeIdx, playerV2Model_->loopAnimation, true);
						}
						ImGui::SameLine();
						ImGui::Checkbox("Loop", &playerV2Model_->loopAnimation);

						float duration = playerV2Model_->animations[safeIdx].duration;
						if (duration > 0.0f) {
							if (ImGui::SliderFloat("Time (s)", &playerV2Model_->animationTime, 0.0f, duration, "%.2f")) {
								playerV2Model_->UpdateAnimation(0.0f);
							}
						}
					}
				}
			}
		}
		else {
			ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "Player.glb is not loaded.");
		}
		break;

	case InspectorTarget::ExtraModel:
		if (selectedExtraModelIndex_ >= 0 && selectedExtraModelIndex_ < static_cast<int>(extraModels_.size())) {
			auto& model = extraModels_[selectedExtraModelIndex_];
			ImGui::Text("Added Model: %s", model->name.c_str());
			ImGui::Separator();
			if (!model->instances.empty()) {
				if (model->instances.size() > 1) {
					ImGui::SliderInt("Mesh Index", &selectedMeshIndex_, 0, static_cast<int>(model->instances.size()) - 1);
				}
				selectedMeshIndex_ = std::clamp(selectedMeshIndex_, 0, static_cast<int>(model->instances.size()) - 1);
				auto& inst = model->instances[selectedMeshIndex_];
				ImGui::Checkbox("Visible", &inst.visible);
				ImGui::Checkbox("Double Sided", &inst.doubleSided);
				ImGui::Checkbox("Alpha Cutout", &inst.alphaCutout);
				int blendIdx = static_cast<int>(inst.blendMode);
				if (ImGui::Combo("Blend Mode", &blendIdx, blendModeNames, IM_ARRAYSIZE(blendModeNames))) {
					inst.blendMode = static_cast<BlendMode>(blendIdx);
				}
				if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::DragFloat3("Position", &inst.transform.translate.x, 0.05f);
					ImGui::DragFloat3("Rotation", &inst.transform.rotate.x, 0.02f);
					ImGui::DragFloat3("Scale", &inst.transform.scale.x, 0.02f, 0.01f, 50.0f);
				}
				if (inst.materialData && ImGui::CollapsingHeader("Material & Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::ColorEdit4("Color", &inst.materialData->color.x);
					int lighting = inst.materialData->enableLighting;
					if (ImGui::Combo("Lighting Mode", &lighting, lightingTypes5, IM_ARRAYSIZE(lightingTypes5))) {
						inst.materialData->enableLighting = lighting;
					}
					ImGui::DragFloat("Shininess", &inst.materialData->shininess, 0.5f, 1.0f, 256.0f);
				}
			}
		}
		break;

	case InspectorTarget::Camera:
		ImGui::Text("Camera Settings");
		ImGui::Separator();
		if (ImGui::Checkbox("Debug Camera (Tab)", &isDebugCamera)) {
			if (isDebugCamera) {
				debugCamera.SetTranslation(camera_.GetTranslate());
				debugCamera.SetRotation(camera_.GetRotate());
			}
			else {
				camera_.SetTranslate(debugCamera.GetTranslation());
				camera_.SetRotate(debugCamera.GetRotation());
			}
		}
		if (isDebugCamera) {
			Vector3 pos = debugCamera.GetTranslation();
			Vector3 rot = debugCamera.GetRotation();
			if (ImGui::DragFloat3("Debug Pos", &pos.x, 0.5f)) { debugCamera.SetTranslation(pos); }
			if (ImGui::DragFloat3("Debug Rot", &rot.x, 0.01f)) { debugCamera.SetRotation(rot); }
			float moveSpeed = debugCamera.GetMoveSpeed();
			if (ImGui::SliderFloat("Move Speed", &moveSpeed, 0.05f, 20.0f, "%.2f")) {
				debugCamera.SetMoveSpeed(moveSpeed);
			}
		}
		else {
			Vector3 pos = camera_.GetTranslate();
			Vector3 rot = camera_.GetRotate();
			if (ImGui::DragFloat3("Camera Pos", &pos.x, 0.5f)) { camera_.SetTranslate(pos); }
			if (ImGui::DragFloat3("Camera Rot", &rot.x, 0.01f)) { camera_.SetRotate(rot); }
		}
		{
			float farClip = isDebugCamera ? debugCamera.GetFarClip() : camera_.GetFarClip();
			if (ImGui::DragFloat("Far Clip", &farClip, 10.0f, 100.0f, 20000.0f)) {
				camera_.SetFarClip(farClip);
				debugCamera.SetFarClip(farClip);
			}
		}
		if (ImGui::Button("Focus Palace", ImVec2(140.0f, 26.0f))) {
			ResetCameraToPalace();
		}
		ImGui::TextDisabled("DebugCamera: WASD / Space / LShift / Arrow Keys");
		break;

	case InspectorTarget::DirectionalLight:
		ImGui::Text("Directional Light");
		ImGui::Separator();
		if (directionalLightData) {
			ImGui::ColorEdit4("Color", &directionalLightData->color.x);
			ImGui::SliderFloat3("Direction", uiLightDirection, -1.0f, 1.0f);
			ImGui::SliderFloat("Intensity", &directionalLightData->intensity, 0.0f, 5.0f);
		}
		break;

	case InspectorTarget::PointLight:
		LightManger::GetInstance()->DrawPointLightImGui();
		break;

	case InspectorTarget::SpotLight:
		LightManger::GetInstance()->DrawSpotLightImGui();
		break;

	case InspectorTarget::PostProcess:
		PostProcessManager::GetInstance()->DrawImGui();
		break;

	case InspectorTarget::Sound:
		ImGui::Text("Audio Control");
		ImGui::Separator();
		if (ImGui::Button("Play Fanfare", ImVec2(140, 32))) {
			if (ctx_.sound) {
				ctx_.sound->SoundPlayWave(soundData);
				DebugConsole::LogInfo("Play Fanfare triggered.");
			}
		}
		break;
	}

	ImGui::End();
#endif
}

void GameScene::Draw() {
	const Vector3 activeCameraPos = isDebugCamera ? debugCamera.GetTranslation() : camera_.GetTranslate();
	LightManger::GetInstance()->SetCameraPosition(activeCameraPos);

	ModelDraw::PreDraw();

	if (palaceStatic_) {
		ModelDraw::Draw(palaceStatic_.get(), palaceTransform_, viewMatrix, projectionMatrix, activeCameraPos);
	}
	if (treeBark_) {
		ModelDraw::Draw(treeBark_.get(), palaceTransform_, viewMatrix, projectionMatrix, activeCameraPos);
	}
	if (folBushes_) {
		ModelDraw::Draw(folBushes_.get(), palaceTransform_, viewMatrix, projectionMatrix, activeCameraPos);
	}
	if (folLeafCore_) {
		ModelDraw::Draw(folLeafCore_.get(), palaceTransform_, viewMatrix, projectionMatrix, activeCameraPos);
	}
	if (folCanopy_) {
		ModelDraw::Draw(folCanopy_.get(), palaceTransform_, viewMatrix, projectionMatrix, activeCameraPos);
	}
	if (folHanging_) {
		ModelDraw::Draw(folHanging_.get(), palaceTransform_, viewMatrix, projectionMatrix, activeCameraPos);
	}
	if (playerV2Model_) {
		ModelDraw::Draw(playerV2Model_.get(), playerTransform_, viewMatrix, projectionMatrix, activeCameraPos);
	}

	for (auto& model : extraModels_) {
		if (model) {
			ModelDraw::Draw(model.get());
		}
	}

	ModelDraw::PostDraw();
}