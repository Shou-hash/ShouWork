#define NOMINMAX
#include "Engine/3d/LightManger.h"
#include "Engine/3d/ModelLoader.h"
#include "Engine/2d/ImGuiManager.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <numbers>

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

	// 3. ポイントライト用定数バッファの生成 (register(b3))
	pointLightResource_ = CreateBufferResource(device, sizeof(PointLight));
	pointLightResource_->Map(0, nullptr, reinterpret_cast<void**>(&pointLightData_));
	if (pointLightData_) {
		pointLightData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		pointLightData_->position = { 0.0f, 2.0f, 0.0f };
		pointLightData_->intensity = 1.0f;
		pointLightData_->radius = 10.0f;
		pointLightData_->decay = 1.0f;
		pointLightData_->padding[0] = 0.0f;
		pointLightData_->padding[1] = 0.0f;
	}

	// 4. スポットライト用定数バッファの生成 (register(b4))
	spotLightResource_ = CreateBufferResource(device, sizeof(SpotLight));
	spotLightResource_->Map(0, nullptr, reinterpret_cast<void**>(&spotLightData_));
	if (spotLightData_) {
		spotLightData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		spotLightData_->position = { 2.0f, 1.25f, 0.0f };
		spotLightData_->intensity = 4.0f;
		SetSpotLightDirection({ -1.0f, -1.0f, 0.0f });
		spotLightData_->distance = 7.0f;
		spotLightData_->decay = 2.0f;
		spotLightData_->cosAngle = std::cos(std::numbers::pi_v<float> / 3.0f);        // 60度
		spotLightData_->cosFalloffStart = std::cos(std::numbers::pi_v<float> / 4.0f); // 45度
		spotLightData_->padding[0] = 0.0f;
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
	if (pointLightResource_) {
		pointLightResource_->Unmap(0, nullptr);
		pointLightData_ = nullptr;
		pointLightResource_.Reset();
	}
	if (spotLightResource_) {
		spotLightResource_->Unmap(0, nullptr);
		spotLightData_ = nullptr;
		spotLightResource_.Reset();
	}
	externalLightResource_ = nullptr;
	externalPointLightResource_ = nullptr;
	externalSpotLightResource_ = nullptr;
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

	// RootParameter[5]: ポイントライト (b3)
	if (externalPointLightResource_) {
		commandList->SetGraphicsRootConstantBufferView(5, externalPointLightResource_->GetGPUVirtualAddress());
	}
	else if (pointLightResource_) {
		commandList->SetGraphicsRootConstantBufferView(5, pointLightResource_->GetGPUVirtualAddress());
	}

	// RootParameter[6]: スポットライト (b4)
	if (externalSpotLightResource_) {
		commandList->SetGraphicsRootConstantBufferView(6, externalSpotLightResource_->GetGPUVirtualAddress());
	}
	else if (spotLightResource_) {
		commandList->SetGraphicsRootConstantBufferView(6, spotLightResource_->GetGPUVirtualAddress());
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

void LightManger::SetPointLightColor(const Vector4& color) {
	if (pointLightData_) {
		pointLightData_->color = color;
	}
}

void LightManger::SetPointLightPosition(const Vector3& position) {
	if (pointLightData_) {
		pointLightData_->position = position;
	}
}

void LightManger::SetPointLightIntensity(float intensity) {
	if (pointLightData_) {
		pointLightData_->intensity = intensity;
	}
}

void LightManger::SetPointLightRadius(float radius) {
	if (pointLightData_) {
		pointLightData_->radius = radius;
	}
}

void LightManger::SetPointLightDecay(float decay) {
	if (pointLightData_) {
		pointLightData_->decay = decay;
	}
}

void LightManger::SetSpotLightColor(const Vector4& color) {
	if (spotLightData_) {
		spotLightData_->color = color;
	}
}

void LightManger::SetSpotLightPosition(const Vector3& position) {
	if (spotLightData_) {
		spotLightData_->position = position;
	}
}

void LightManger::SetSpotLightIntensity(float intensity) {
	if (spotLightData_) {
		spotLightData_->intensity = std::max(intensity, 0.0f);
	}
}

void LightManger::SetSpotLightDirection(const Vector3& direction) {
	if (spotLightData_) {
		float len = std::sqrt(direction.x * direction.x + direction.y * direction.y + direction.z * direction.z);
		if (len > 1e-5f) {
			spotLightData_->direction = { direction.x / len, direction.y / len, direction.z / len };
		}
		else {
			spotLightData_->direction = { 0.0f, -1.0f, 0.0f };
		}
	}
}

void LightManger::SetSpotLightDistance(float distance) {
	if (spotLightData_) {
		spotLightData_->distance = std::max(distance, 0.01f);
	}
}

void LightManger::SetSpotLightDecay(float decay) {
	if (spotLightData_) {
		spotLightData_->decay = std::max(decay, 0.01f);
	}
}

void LightManger::SetSpotLightCosAngle(float cosAngle) {
	if (spotLightData_) {
		spotLightData_->cosAngle = std::clamp(cosAngle, -1.0f, 1.0f - 1e-4f);
		// 0除算防止: 常に cosFalloffStart > cosAngle を保つ
		if (spotLightData_->cosFalloffStart <= spotLightData_->cosAngle + 1e-4f) {
			spotLightData_->cosFalloffStart = std::min(spotLightData_->cosAngle + 1e-4f, 1.0f);
		}
	}
}

void LightManger::SetSpotLightCosFalloffStart(float cosFalloffStart) {
	if (spotLightData_) {
		spotLightData_->cosFalloffStart = std::clamp(cosFalloffStart, -1.0f + 1e-4f, 1.0f);
		// 0除算防止: 常に cosFalloffStart > cosAngle を保つ
		if (spotLightData_->cosAngle >= spotLightData_->cosFalloffStart - 1e-4f) {
			spotLightData_->cosAngle = std::max(spotLightData_->cosFalloffStart - 1e-4f, -1.0f);
		}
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

void LightManger::DrawPointLightImGui() {
#ifdef USE_IMGUI
	if (pointLightData_) {
		ImGui::ColorEdit4("PointLight Color", &pointLightData_->color.x);
		ImGui::DragFloat3("PointLight Position", &pointLightData_->position.x, 0.05f, -50.0f, 50.0f);
		ImGui::DragFloat("PointLight Intensity", &pointLightData_->intensity, 0.01f, 0.0f, 10.0f);
		ImGui::DragFloat("PointLight Radius", &pointLightData_->radius, 0.1f, 0.1f, 100.0f);
		ImGui::DragFloat("PointLight Decay", &pointLightData_->decay, 0.05f, 0.01f, 10.0f);
	}
#endif
}

void LightManger::DrawSpotLightImGui() {
#ifdef USE_IMGUI
	if (spotLightData_) {
		constexpr float kRadToDeg = 180.0f / std::numbers::pi_v<float>;
		constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;

		ImGui::ColorEdit4("SpotLight Color", &spotLightData_->color.x);
		ImGui::DragFloat3("SpotLight Position", &spotLightData_->position.x, 0.05f, -50.0f, 50.0f);
		ImGui::DragFloat("SpotLight Intensity", &spotLightData_->intensity, 0.01f, 0.0f, 20.0f);
		if (ImGui::DragFloat3("SpotLight Direction", &spotLightData_->direction.x, 0.01f, -1.0f, 1.0f)) {
			SetSpotLightDirection(spotLightData_->direction);
		}
		ImGui::DragFloat("SpotLight Distance", &spotLightData_->distance, 0.1f, 0.1f, 100.0f);
		ImGui::DragFloat("SpotLight Decay", &spotLightData_->decay, 0.05f, 0.01f, 10.0f);

		float angleDeg = std::acos(std::clamp(spotLightData_->cosAngle, -1.0f, 1.0f)) * kRadToDeg;
		float falloffStartDeg = std::acos(std::clamp(spotLightData_->cosFalloffStart, -1.0f, 1.0f)) * kRadToDeg;

		bool angleChanged = ImGui::SliderFloat("SpotLight Angle (deg)", &angleDeg, 1.0f, 179.0f);
		bool falloffChanged = ImGui::SliderFloat("SpotLight FalloffStart (deg)", &falloffStartDeg, 0.0f, 178.0f);
		if (angleChanged || falloffChanged) {
			// 0除算防止のため、最低1度の差（cosFalloffStart > cosAngle）を維持
			if (falloffStartDeg >= angleDeg - 1.0f) {
				if (falloffChanged) {
					angleDeg = std::min(falloffStartDeg + 1.0f, 179.0f);
					falloffStartDeg = std::min(falloffStartDeg, angleDeg - 1.0f);
				}
				else {
					falloffStartDeg = std::max(angleDeg - 1.0f, 0.0f);
					angleDeg = std::max(angleDeg, falloffStartDeg + 1.0f);
				}
			}
			spotLightData_->cosAngle = std::cos(angleDeg * kDegToRad);
			spotLightData_->cosFalloffStart = std::cos(falloffStartDeg * kDegToRad);
		}

		ImGui::TextDisabled("cosAngle: %.4f / cosFalloffStart: %.4f",
			spotLightData_->cosAngle, spotLightData_->cosFalloffStart);
	}
#endif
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

		// ポイントライトパラメータの編集
		ImGui::Separator();
		DrawPointLightImGui();

		// スポットライトパラメータの編集
		ImGui::Separator();
		DrawSpotLightImGui();
		ImGui::Separator();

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