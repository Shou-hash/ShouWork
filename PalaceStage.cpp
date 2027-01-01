#define NOMINMAX
#include "PalaceStage.h"
#include "SceneModelUtils.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/3d/SceneEnvironment.h"
#include <algorithm>
#include <cstring>
#include <filesystem>
#include <format>

namespace {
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

void PalaceStage::Initialize(const std::string& palaceDir) {
	waterTime_ = 0.0f;

	palaceStatic_ = LoadModelIfExists(palaceDir + "ForestCanal_Palace_v2_Static.obj", "Palace_Static");

	// アニメ中クラスタ数を計 164 以下に削減（静止時は結合メッシュで5ドローコール）
	treeBark_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_TREE_Bark.obj", "TREE_Bark", ClusterPivotMode::Bottom, 32);
	folBushes_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_Bushes.obj", "FOL_Bushes", ClusterPivotMode::Bottom, 32);
	folLeafCore_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_LeafCore.obj", "FOL_LeafCore", ClusterPivotMode::Center, 32);
	folCanopy_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_Canopy.obj", "FOL_Canopy", ClusterPivotMode::Center, 36);
	folHanging_ = LoadClusteredIfExists(palaceDir + "ForestCanal_Palace_v2_FOL_Hanging.obj", "FOL_Hanging", ClusterPivotMode::Top, 32);

	// M_Water を自動検出して水面シェーダーモード(5)＋通常αブレンドに設定
	if (palaceStatic_) {
		for (auto& inst : palaceStatic_->instances) {
			const bool isFoliage = (inst.materialName.find("Foliage") != std::string::npos);
			const bool isWater = (inst.materialName.find("Water") != std::string::npos);
			if (isWater) {
				inst.blendMode = kBlendModeNormal;
				inst.doubleSided = true;
				inst.alphaCutout = false;
				if (inst.materialData) {
					inst.materialData->enableLighting = 5; // Water Mode
					inst.materialData->shininess = 220.0f;
					inst.materialData->color = { 0.04f, 0.14f, 0.16f, 0.90f };
				}
			}
			else {
				inst.blendMode = kBlendModeNone;
				inst.doubleSided = isFoliage;
				inst.alphaCutout = isFoliage;
			}
		}
	}

	if (treeBark_) { treeBark_->SetRenderState(kBlendModeNone, false, false); }
	if (folLeafCore_) { folLeafCore_->SetRenderState(kBlendModeNone, false, false); }
	if (folBushes_) { folBushes_->SetRenderState(kBlendModeNone, true, true); }
	if (folCanopy_) { folCanopy_->SetRenderState(kBlendModeNone, true, true); }
	if (folHanging_) { folHanging_->SetRenderState(kBlendModeNone, true, true); }

	// 葉は裏からの光を通す
	auto setTranslucency = [](const std::shared_ptr<Model>& model, float value) {
		if (!model) { return; }
		for (auto* list : { &model->instances, &model->mergedInstances }) {
			for (auto& inst : *list) {
				if (inst.materialData) { inst.materialData->translucency = value; }
			}
		}
		};
	setTranslucency(folBushes_, 0.7f);
	setTranslucency(folCanopy_, 0.7f);
	setTranslucency(folHanging_, 0.7f);
	setTranslucency(folLeafCore_, 0.25f);

	RebuildCollision();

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
}

void PalaceStage::RebuildCollision() {
	const auto& before = collisionTransform_;
	if (placementVersion_ > 0) {
		placementChange_ = Multiply(
			Inverse(MakeAffineMatrix(before.scale, before.rotate, before.translate)),
			MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate));
	}
	++placementVersion_;
	collisionTransform_ = transform_;
	previousTransform_ = transform_;
	if (!palaceStatic_) { return; }
	const Matrix4x4 world = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	collision_.Build(palaceStatic_->instances, world);
	if (treeBark_) { treeCollision_.Build(treeBark_->mergedInstances, world); }

	// 影の計算範囲も宮殿全体に合わせる（元モデルで中心の高さ約400、半径約1000）
	auto* environment = SceneEnvironment::GetInstance();
	environment->SetShadowBounds({
		transform_.translate.x,
		transform_.translate.y + 400.0f * transform_.scale.y,
		transform_.translate.z }, 1000.0f * std::max({ transform_.scale.x, transform_.scale.y, transform_.scale.z }));
	environment->SetWorldScale(GetSizeRatio());
	environment->SetWaterLevel(transform_.translate.y - 10.0f * transform_.scale.y);
}

Vector3 PalaceStage::CarryToNewPlacement(const Vector3& position) const {
	return ::Transform(position, placementChange_);
}

void PalaceStage::GrowFoliageIfHidden() {
	if (!foliage_.IsTargetVisible()) {
		foliage_.TriggerToggle();
	}
}

void PalaceStage::Update(float dt) {
	waterTime_ += dt;

	// Inspector などで配置が変わったら、動かし終わった時点で当たり判定を作り直す
	const bool isMoving = std::memcmp(&previousTransform_, &transform_, sizeof(transform_)) != 0;
	previousTransform_ = transform_;
	if (!isMoving && std::memcmp(&collisionTransform_, &transform_, sizeof(transform_)) != 0) {
		RebuildCollision();
	}

	// M_Water マテリアルの経過時間を更新
	if (palaceStatic_) {
		for (auto& inst : palaceStatic_->instances) {
			if (inst.materialData && inst.materialData->enableLighting == 5) {
				inst.materialData->waterTime = waterTime_;
			}
		}
	}

	foliage_.Update(dt);
	SceneModelUtils::UpdateModelUV(palaceStatic_);
	InvalidateShadowIfChanged();
}

void PalaceStage::InvalidateShadowIfChanged() {
	std::vector<float> state = {
		transform_.scale.x, transform_.scale.y, transform_.scale.z,
		transform_.rotate.x, transform_.rotate.y, transform_.rotate.z,
		transform_.translate.x, transform_.translate.y, transform_.translate.z,
		foliage_.GetProgress(), foliage_.GetWaveSpread()
	};
	if (palaceStatic_) {
		for (const auto& inst : palaceStatic_->instances) {
			state.push_back(static_cast<float>((inst.visible ? 1 : 0) + (inst.alphaCutout ? 2 : 0) + static_cast<int>(inst.blendMode) * 4));
		}
	}
	if (state != shadowState_) {
		shadowState_ = std::move(state);
		SceneEnvironment::GetInstance()->InvalidateStaticShadow();
	}
}

void PalaceStage::Draw(
	const Matrix4x4& viewMatrix,
	const Matrix4x4& projectionMatrix,
	const Vector3& cameraPosition)
{
	if (palaceStatic_) { ModelDraw::Draw(palaceStatic_.get(), transform_, viewMatrix, projectionMatrix, cameraPosition); }
	if (treeBark_) { ModelDraw::Draw(treeBark_.get(), transform_, viewMatrix, projectionMatrix, cameraPosition); }
	if (folBushes_) { ModelDraw::Draw(folBushes_.get(), transform_, viewMatrix, projectionMatrix, cameraPosition); }
	if (folLeafCore_) { ModelDraw::Draw(folLeafCore_.get(), transform_, viewMatrix, projectionMatrix, cameraPosition); }
	if (folCanopy_) { ModelDraw::Draw(folCanopy_.get(), transform_, viewMatrix, projectionMatrix, cameraPosition); }
	if (folHanging_) { ModelDraw::Draw(folHanging_.get(), transform_, viewMatrix, projectionMatrix, cameraPosition); }
}

bool PalaceStage::AreTreesGrown() const {
	constexpr float kSolidProgress = 0.6f; // 幹がほぼ伸び切る成長度
	return foliage_.IsTargetVisible() && foliage_.GetProgress() >= kSolidProgress;
}

bool PalaceStage::RaycastCameraObstacle(const Vector3& from, const Vector3& to, float& outT) const {
	const bool hitBuilding = collision_.Raycast(from, to, outT);
	float treeT = 0.0f;
	if (AreTreesGrown() && treeCollision_.Raycast(from, to, treeT) && (!hitBuilding || treeT < outT)) {
		outT = treeT;
		return true;
	}
	return hitBuilding;
}

std::vector<Vector3> PalaceStage::CollectTreeTargets() const {
	std::vector<Vector3> targets;
	if (!treeBark_ || treeBark_->foliagePivots.empty()) {
		return targets;
	}
	if (!AreTreesGrown()) { return targets; }
	const Matrix4x4 palaceWorld = MakeAffineMatrix(
		transform_.scale,
		transform_.rotate,
		transform_.translate);

	targets.reserve(treeBark_->foliagePivots.size());
	for (const Vector3& p : treeBark_->foliagePivots) {
		Vector3 wp = {
			p.x * palaceWorld.m[0][0] + p.y * palaceWorld.m[1][0] + p.z * palaceWorld.m[2][0] + palaceWorld.m[3][0],
			p.x * palaceWorld.m[0][1] + p.y * palaceWorld.m[1][1] + p.z * palaceWorld.m[2][1] + palaceWorld.m[3][1],
			p.x * palaceWorld.m[0][2] + p.y * palaceWorld.m[1][2] + p.z * palaceWorld.m[2][2] + palaceWorld.m[3][2]
		};
		targets.push_back(wp);
	}
	return targets;
}

void PalaceStage::DrawTransformImGui() {
#ifdef USE_IMGUI
	if (ImGui::CollapsingHeader("Palace Transform (All Parts)", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::DragFloat3("Position", &transform_.translate.x, 0.2f);
		ImGui::DragFloat3("Rotation", &transform_.rotate.x, 0.01f);
		ImGui::DragFloat3("Scale", &transform_.scale.x, 0.005f, 0.001f, 5.0f, "%.4f");
		if (ImGui::Button("Scale 0.02")) { transform_.scale = { 0.02f, 0.02f, 0.02f }; }
		ImGui::SameLine();
		if (ImGui::Button("0.05")) { transform_.scale = { 0.05f, 0.05f, 0.05f }; }
		ImGui::SameLine();
		if (ImGui::Button("0.1")) { transform_.scale = { 0.1f, 0.1f, 0.1f }; }
		ImGui::SameLine();
		if (ImGui::Button("0.12")) { transform_.scale = { 0.12f, 0.12f, 0.12f }; }
		ImGui::SameLine();
		if (ImGui::Button("0.15")) { transform_.scale = { 0.15f, 0.15f, 0.15f }; }
		ImGui::SameLine();
		if (ImGui::Button("0.17")) { transform_.scale = { 0.17f, 0.17f, 0.17f }; }
	}
#endif
}

void PalaceStage::DrawStaticInspectorImGui(int& selectedMeshIndex) {
#ifdef USE_IMGUI
	static const char* blendModeNames[] = {
		"None", "Normal", "Add", "Subtract", "Multiply", "Screen"
	};
	static const char* lightingTypes5[] = {
		"None (0)", "Lambert (1)", "Half Lambert (2)", "Phong (3)", "Blinn-Phong (4)", "Water (5)"
	};

	ImGui::Text("ForestCanal Palace (Static)");
	ImGui::Separator();
	DrawTransformImGui();

	if (palaceStatic_ && !palaceStatic_->instances.empty()) {
		if (ImGui::CollapsingHeader("Static Mesh Material")) {
			selectedMeshIndex = std::clamp(selectedMeshIndex, 0, static_cast<int>(palaceStatic_->instances.size()) - 1);
			auto& cur = palaceStatic_->instances[selectedMeshIndex];
			std::string preview = std::format("[{}] {} ({})", selectedMeshIndex, cur.name, cur.materialName);
			if (ImGui::BeginCombo("Sub-Mesh", preview.c_str())) {
				for (int i = 0; i < static_cast<int>(palaceStatic_->instances.size()); ++i) {
					auto& m = palaceStatic_->instances[i];
					std::string item = std::format("[{}] {} ({})", i, m.name, m.materialName);
					if (ImGui::Selectable(item.c_str(), i == selectedMeshIndex)) {
						selectedMeshIndex = i;
					}
				}
				ImGui::EndCombo();
			}
			auto& inst = palaceStatic_->instances[selectedMeshIndex];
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
#else
	(void)selectedMeshIndex;
#endif
}

void PalaceStage::DrawFoliageInspectorImGui() {
#ifdef USE_IMGUI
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
	DrawTransformImGui();
#endif
}