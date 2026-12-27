#define NOMINMAX
#include "SceneLighting.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/3d/SceneEnvironment.h"
#include "Engine/2d/TextureManager.h"
#include <cassert>
#include <cmath>
#include <filesystem>

void SceneLighting::Initialize(ID3D12Device* device, SrvManager* srvManager) {
	srvManager_ = srvManager;

	InitializeWhiteTexture(device);

	directionalLightResource_ = CreateBufferResource(device, sizeof(DirectionalLight));
	directionalLightResource_->Map(0, nullptr, reinterpret_cast<void**>(&directionalLightData_));
	directionalLightData_->color = { 1.0f, 0.98f, 0.92f, 1.0f };
	directionalLightData_->direction = { uiLightDirection_[0], uiLightDirection_[1], uiLightDirection_[2] };
	directionalLightData_->intensity = 5.0f;

	// 照明は太陽と環境光を主役にする。点光源・スポットライトは必要なときに Inspector で足す
	LightManger::GetInstance()->SetPointLightIntensity(0.0f);
	LightManger::GetInstance()->SetSpotLightIntensity(0.0f);
}

void SceneLighting::Finalize() {
	if (srvManager_ && whiteSrvIndex_ != UINT32_MAX) {
		srvManager_->Free(whiteSrvIndex_);
		whiteSrvIndex_ = UINT32_MAX;
	}
	whiteTextureResource_.Reset();
	directionalLightResource_.Reset();
	directionalLightData_ = nullptr;
	srvManager_ = nullptr;
}

void SceneLighting::InitializeWhiteTexture(ID3D12Device* device) {
	std::error_code ec;
	if (std::filesystem::exists("Resources/white1x1.png", ec) && !ec) {
		whiteTextureHandle_ = TextureManager::GetInstance()->LoadTextureAndCreateSRV("Resources/white1x1.png");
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
	whiteTextureHandle_ = srvManager_->GetGPUDescriptorHandle(whiteSrvIndex_);
}

void SceneLighting::Update() {
	if (!directionalLightData_) { return; }

	const float len = std::sqrt(
		uiLightDirection_[0] * uiLightDirection_[0] +
		uiLightDirection_[1] * uiLightDirection_[1] +
		uiLightDirection_[2] * uiLightDirection_[2]);
	if (len > 1e-6f) {
		directionalLightData_->direction = {
			uiLightDirection_[0] / len,
			uiLightDirection_[1] / len,
			uiLightDirection_[2] / len
		};
	}
	else {
		directionalLightData_->direction = { 0.0f, -1.0f, 0.0f };
	}
}

void SceneLighting::SetLightColor(const Vector4& color) {
	if (directionalLightData_) {
		directionalLightData_->color = color;
	}
}

void SceneLighting::SetLightIntensity(float intensity) {
	if (directionalLightData_) {
		directionalLightData_->intensity = intensity;
	}
}

void SceneLighting::DrawDirectionalLightImGui() {
#ifdef USE_IMGUI
	ImGui::Text("Directional Light");
	ImGui::Separator();
	if (directionalLightData_) {
		ImGui::ColorEdit4("Color", &directionalLightData_->color.x);
		ImGui::SliderFloat3("Direction", uiLightDirection_, -1.0f, 1.0f);
		ImGui::SliderFloat("Intensity", &directionalLightData_->intensity, 0.0f, 10.0f);
	}
	ImGui::Spacing();
	SceneEnvironment::GetInstance()->DrawImGui();
#endif
}