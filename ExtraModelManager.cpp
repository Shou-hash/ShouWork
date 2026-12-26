#define NOMINMAX
#include "ExtraModelManager.h"
#include "SceneModelUtils.h"
#include "Engine/2d/ImGuiManager.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <unordered_set>

int ExtraModelManager::AddFromFile(const std::string& filePath) {
	std::filesystem::path p(filePath);
	std::string ext = p.extension().string();
	std::transform(ext.begin(), ext.end(), ext.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	if (ext != ".obj" && ext != ".gltf" && ext != ".glb") {
		return -1;
	}

	auto newModel = Model::CreateFromFile(filePath);
	if (!newModel) {
		return -1;
	}

	models_.push_back(newModel);
	return static_cast<int>(models_.size()) - 1;
}

void ExtraModelManager::RemoveAt(int index) {
	if (index < 0 || index >= static_cast<int>(models_.size())) {
		return;
	}
	models_.erase(models_.begin() + index);
}

void ExtraModelManager::Update(float dt, const Matrix4x4& viewMatrix, const Matrix4x4& projectionMatrix) {
	const Matrix4x4 viewProj = Multiply(viewMatrix, projectionMatrix);
	std::unordered_set<Model*> updatedAnimModels;

	for (auto& model : models_) {
		if (!model) { continue; }
		if (updatedAnimModels.insert(model.get()).second) {
			model->UpdateAnimation(dt);
		}
		SceneModelUtils::UpdateModelUV(model);
		for (auto& inst : model->instances) {
			if (inst.wvpData) {
				Matrix4x4 mWorld = MakeAffineMatrix(inst.transform.scale, inst.transform.rotate, inst.transform.translate);
				inst.wvpData->WVP = Multiply(mWorld, viewProj);
				inst.wvpData->World = mWorld;
				inst.wvpData->WorldInverseTranspose = SceneModelUtils::MakeInverseTranspose(mWorld);
			}
		}
	}
}

void ExtraModelManager::Draw() {
	for (auto& model : models_) {
		if (model) {
			ModelDraw::Draw(model.get());
		}
	}
}

void ExtraModelManager::DrawInspectorImGui(int modelIndex, int& selectedMeshIndex) {
#ifdef USE_IMGUI
	if (modelIndex < 0 || modelIndex >= static_cast<int>(models_.size())) {
		return;
	}

	static const char* blendModeNames[] = {
		"None", "Normal", "Add", "Subtract", "Multiply", "Screen"
	};
	static const char* lightingTypes5[] = {
		"None (0)", "Lambert (1)", "Half Lambert (2)", "Phong (3)", "Blinn-Phong (4)", "Water (5)"
	};

	auto& model = models_[modelIndex];
	ImGui::Text("Added Model: %s", model->name.c_str());
	ImGui::Separator();

	if (model->instances.empty()) {
		return;
	}

	if (model->instances.size() > 1) {
		ImGui::SliderInt("Mesh Index", &selectedMeshIndex, 0, static_cast<int>(model->instances.size()) - 1);
	}
	selectedMeshIndex = std::clamp(selectedMeshIndex, 0, static_cast<int>(model->instances.size()) - 1);

	auto& inst = model->instances[selectedMeshIndex];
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
#else
	(void)modelIndex;
	(void)selectedMeshIndex;
#endif
}