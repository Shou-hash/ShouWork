#pragma once
#include "Engine/Base/Common.h"
#include "Engine/Base/SrvManager.h"
#include <array>

class SceneLighting {
public:
	void Initialize(ID3D12Device* device, SrvManager* srvManager);
	void Finalize();
	void Update();
	void DrawDirectionalLightImGui();

	D3D12_GPU_DESCRIPTOR_HANDLE GetWhiteTextureHandle() const { return whiteTextureHandle_; }
	ID3D12Resource* GetDirectionalLightResource() const { return directionalLightResource_.Get(); }
	DirectionalLight* GetDirectionalLightData() const { return directionalLightData_; }

	std::array<float, 3> GetUiLightDirection() const {
		return { uiLightDirection_[0], uiLightDirection_[1], uiLightDirection_[2] };
	}
	void SetUiLightDirection(float x, float y, float z) {
		uiLightDirection_[0] = x;
		uiLightDirection_[1] = y;
		uiLightDirection_[2] = z;
	}
	void SetLightColor(const Vector4& color);
	void SetLightIntensity(float intensity);

private:
	void InitializeWhiteTexture(ID3D12Device* device);

	SrvManager* srvManager_ = nullptr;

	// テクスチャ無しマテリアル用 1x1白テクスチャ
	D3D12_GPU_DESCRIPTOR_HANDLE whiteTextureHandle_{};
	Microsoft::WRL::ComPtr<ID3D12Resource> whiteTextureResource_;
	uint32_t whiteSrvIndex_ = UINT32_MAX;

	// 平行光源
	Microsoft::WRL::ComPtr<ID3D12Resource> directionalLightResource_;
	DirectionalLight* directionalLightData_ = nullptr;
	float uiLightDirection_[3] = { -0.252f, -0.755f, -0.605f }; // 奥の上空から手前へ差し込む逆光（単位ベクトル）
};