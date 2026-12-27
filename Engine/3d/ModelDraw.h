#pragma once
#include <d3d12.h>
#include <wrl.h>
#include "Engine/Base/Common.h"

class Model;
class DebugCamera;

class ModelDraw {
public:
	static void Initialize(ID3D12GraphicsCommandList* commandList, ID3D12Resource* directionalLightResource);
	static void Finalize();
	// true の間は影用の PSO で深度だけを描く（SceneEnvironment が切り替える）
	static void SetShadowPass(bool enabled) { sShadowPass_ = enabled; }

	static void PreDraw();
	static void PostDraw();
	static void SetCommandList(ID3D12GraphicsCommandList* commandList);
	static void SetDirectionalLightResource(ID3D12Resource* lightResource);
	static void SetCameraPosition(const Vector3& cameraPos);

	static void Draw(
		Model* model,
		const struct Transform& transform,
		const DebugCamera& camera,
		D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle = { 0 });

	// 通常 Camera / DebugCamera 共通で使えるオーバーロード
	static void Draw(
		Model* model,
		const struct Transform& transform,
		const Matrix4x4& viewMatrix,
		const Matrix4x4& projectionMatrix,
		const Vector3& cameraPos,
		D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle = { 0 });

	static void Draw(Model* model, D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle = { 0 });

private:
	static ID3D12GraphicsCommandList* sCommandList_;
	static ID3D12Resource* sDirectionalLightResource_;
	static Microsoft::WRL::ComPtr<ID3D12Resource> sCameraResource_;
	static CameraForGPU* sCameraData_;
	static Microsoft::WRL::ComPtr<ID3D12Resource> sDefaultSkinningResource_;
	static SkinningBuffer* sDefaultSkinningData_;

	// PreDraw() 〜 PostDraw() 間の重複ステート設定をスキップするキャッシュ
	static ID3D12PipelineState* sLastPso_;
	static bool sShadowPass_;
	static UINT64 sLastTexPtr_;
	static D3D12_GPU_VIRTUAL_ADDRESS sLastSkinningCbv_;
};