#pragma once
#include "Engine/Base/Common.h"
#include <cstdint>
#include <dxcapi.h>
#include <wrl.h>

class DirectXCommon;

// ScreenEffect.PS.hlsl の ScreenEffectParams と同じ並び
struct ScreenEffectParams {
	static constexpr uint32_t kMaxMarkers = 2;

	float aspect = 16.0f / 9.0f;
	float time = 0.0f;
	float letterbox = 0.0f;  // 演出中の上下の黒帯 (0〜1)
	float speedLines = 0.0f; // 突進の速度線 (0〜1)
	Vector2 speedDirection = { 1.0f, 0.0f }; // 画面上で流れる向き。0 なら中心から放射状
	float lifeGlow = 0.0f;   // 画面の縁ににじむ森の力 (0〜1)
	float impact = 0.0f;     // 命中の瞬間の光 (0〜1)
	float reticle = 0.0f;    // 照準の濃さ (0〜1)
	float lock = 0.0f;       // 狙いが定まった度合い (0〜1)
	float isHead = 0.0f;     // 1 なら頭を狙っている
	float padding = 0.0f;
	Vector4 markers[kMaxMarkers] = {}; // 狙える部位。xy: 画面位置(-1〜1), z: 大きさ（画面の高さ基準）, w: 濃さ
};

// 照準・黒帯・速度線など、画面に重ねる演出をピクセルシェーダーの計算だけで描く
class ScreenEffect {
public:
	static ScreenEffect* GetInstance();

	void Initialize(
		DirectXCommon* dxCommon,
		ID3D12RootSignature* rootSignature,
		IDxcUtils* dxcUtils,
		IDxcCompiler3* dxcCompiler,
		IDxcIncludeHandler* dxcIncludeHandler);
	void Finalize();

	ScreenEffectParams& GetParams() { return params_; }
	// 全てのモデルとエフェクトを描いた後に呼ぶ
	void Draw();

private:
	ScreenEffect() = default;
	~ScreenEffect() = default;
	ScreenEffect(const ScreenEffect&) = delete;
	ScreenEffect& operator=(const ScreenEffect&) = delete;

	DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState_;
	Microsoft::WRL::ComPtr<ID3D12Resource> constantResource_;
	ScreenEffectParams* constantData_ = nullptr;
	ScreenEffectParams params_{};
};
