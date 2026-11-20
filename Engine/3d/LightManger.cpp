#include "Engine/3d/LightManger.h"
#include "Engine/3d/ModelLoader.h"
#include "Engine/2d/ImGuiManager.h"
#include <cassert>
#include <cmath>

LightManger* LightManger::GetInstance() {
	static LightManger instance;
	return &instance;
}

void LightManger::Initialize(ID3D12Device* device) {
	assert(device);

	// 1. 平行光源用定数バッファの生成 (register(b1))
	directionalLightResource_ = CreateBufferResource(device, sizeof(DirectionalLight));
	directionalLightResource_->Map(0, nullptr, reinterpret_cast<void**>(&directionalLightData_));
	if (directionalLightData_) {
		directionalLightData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		directionalLightData_->direction = { 0.0f, -1.0f, 0.0f };
		directionalLightData_->intensity = 1.0f;
	}

	// 2. カメラ座標用定数バッファの生成 (register(b2))
	cameraResource_ = CreateBufferResource(device, sizeof(CameraForGPU));
	cameraResource_->Map(0, nullptr, reinterpret_cast<void**>(&cameraData_));
	if (cameraData_) {
		cameraData_->worldPosition = { 0.0f, 0.0f, -20.0f };
		cameraData_->padding = 0.0f;
	}
}

void LightManger::Finalize() {
	if (directionalLightResource_) {
		directionalLightResource_->Unmap(0, nullptr);
		directionalLightData_ = nullptr;
		directionalLightResource_.Reset();
	}
	if (cameraResource_) {
		cameraResource_->Unmap(0, nullptr);
		cameraData_ = nullptr;
		cameraResource_.Reset();
	}
	externalLightResource_ = nullptr;
}

void LightManger::Bind(ID3D12GraphicsCommandList* commandList) {
	assert(commandList);

	// RootParameter[1]: 平行光源 (b1)
	if (externalLightResource_) {
		commandList->SetGraphicsRootConstantBufferView(1, externalLightResource_->GetGPUVirtualAddress());
	}
	else if (directionalLightResource_) {
		commandList->SetGraphicsRootConstantBufferView(1, directionalLightResource_->GetGPUVirtualAddress());
	}

	// RootParameter[4]: カメラワールド座標 (b2)
	if (cameraResource_) {
		commandList->SetGraphicsRootConstantBufferView(4, cameraResource_->GetGPUVirtualAddress());
	}
}

void LightManger::SetLightColor(const Vector4& color) {
	if (directionalLightData_) {
		directionalLightData_->color = color;
	}
}

void LightManger::SetLightDirection(const Vector3& direction) {
	if (directionalLightData_) {
		float len = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
		if (len > 1e-5f) {
			directionalLightData_->direction = { direction.x / len, direction.y / len, direction.z / len };
		}
		else {
			directionalLightData_->direction = { 0.0f, -1.0f, 0.0f };
		}
	}
}

void LightManger::SetLightIntensity(float intensity) {
	if (directionalLightData_) {
		directionalLightData_->intensity = intensity;
	}
}

void LightManger::SetCameraPosition(const Vector3& worldPosition) {
	if (cameraData_) {
		cameraData_->worldPosition = worldPosition;
	}
}

void LightManger::ApplyMaterialSettings(Model* model, int32_t lightingMode, float shininess) {
	if (!model) { return; }
	for (auto& inst : model->instances) {
		if (inst.materialData) {
			inst.materialData->enableLighting = lightingMode;
			inst.materialData->shininess = shininess;
		}
	}
}

void LightManger::DrawImGui(Model* targetModel) {
#ifdef USE_IMGUI
	if (ImGui::CollapsingHeader("Lighting & Phong Settings", ImGuiTreeNodeFlags_DefaultOpen)) {
		// 平行光源パラメータの編集
		if (directionalLightData_) {
			ImGui::ColorEdit4("LightColor", &directionalLightData_->color.x);
			if (ImGui::DragFloat3("LightDirection", &directionalLightData_->direction.x, 0.01f, -1.0f, 1.0f)) {
				SetLightDirection(directionalLightData_->direction);
			}
			ImGui::DragFloat("Intensity", &directionalLightData_->intensity, 0.01f, 0.0f, 10.0f);
		}

		// カメラ座標の確認表示
		if (cameraData_) {
			ImGui::Text("CameraWorldPos: (%.2f, %.2f, %.2f)",
				cameraData_->worldPosition.x, cameraData_->worldPosition.y, cameraData_->worldPosition.z);
		}

		// ライティング方式と光沢度（Shininess）の切り替え
		const char* lightingItems[] = { "None", "Lambert", "Half Lambert", "Phong", "Blinn-Phong" };
		int currentMode = defaultLightingMode_;
		float currentShininess = defaultShininess_;

		if (targetModel && !targetModel->instances.empty() && targetModel->instances[0].materialData) {
			currentMode = targetModel->instances[0].materialData->enableLighting;
			currentShininess = targetModel->instances[0].materialData->shininess;
		}

		bool changed = false;
		if (ImGui::Combo("LightingMode", &currentMode, lightingItems, IM_ARRAYSIZE(lightingItems))) {
			defaultLightingMode_ = currentMode;
			changed = true;
		}
		if (ImGui::DragFloat("Shininess", &currentShininess, 0.5f, 1.0f, 256.0f)) {
			defaultShininess_ = currentShininess;
			changed = true;
		}

		if (changed && targetModel) {
			ApplyMaterialSettings(targetModel, currentMode, currentShininess);
		}
	}
#else
	(void)targetModel;
#endif
}