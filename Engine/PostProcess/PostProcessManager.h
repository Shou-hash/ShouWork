#pragma once
#include <d3d12.h>
#include <dxcapi.h>
#include <wrl.h>
#include <cstdint>

class DirectXCommon;
class SrvManager;

struct PostProcessParams {
	uint32_t enablePostProcess = 1;
	uint32_t enableBloom = 1;
	uint32_t enableToneMapping = 1;
	uint32_t enableVignette = 1;

	float bloomThreshold = 0.85f;
	float bloomSoftKnee = 0.5f;
	float bloomIntensity = 0.65f;
	float exposure = 1.0f;

	float vignetteIntensity = 0.30f;
	float vignettePower = 1.6f;
	float chromaticAberration = 0.0f;
	float radialBlurStrength = 0.0f;

	float radialBlurCenterX = 0.5f;
	float radialBlurCenterY = 0.5f;
	float grayscale = 0.0f;
	float sepia = 0.0f;

	float contrast = 1.0f;
	float saturation = 1.05f;
	float brightness = 0.0f;
	float gamma = 1.0f;
};

struct BlurParams {
	float texelSizeX = 1.0f / 640.0f;
	float texelSizeY = 1.0f / 360.0f;
	float directionX = 1.0f;
	float directionY = 0.0f;
	float spread = 1.5f;
	float padding[3] = { 0.0f, 0.0f, 0.0f };
};

class PostProcessManager {
public:
	static PostProcessManager* GetInstance();

	void Initialize(
		DirectXCommon* dxCommon,
		SrvManager* srvManager,
		IDxcUtils* dxcUtils,
		IDxcCompiler3* dxcCompiler,
		IDxcIncludeHandler* dxcIncludeHandler);

	void Finalize();

	// オフスクリーン出力先（ImGui Scene ビュー用）へポストプロセス結果を書き込む
	void ExecuteToOffscreen(
		ID3D12GraphicsCommandList* commandList,
		D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle);

	// 現在バインド済みのレンダーターゲット（Release 時のバックバッファ等）へ書き込む
	void ExecuteToCurrentRenderTarget(
		ID3D12GraphicsCommandList* commandList,
		D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle,
		uint32_t targetWidth,
		uint32_t targetHeight);

	// ImGui インスペクタ表示
	void DrawImGui();

	// プリセット切替
	void ApplyPresetDefault();
	void ApplyPresetCyberpunk();
	void ApplyPresetCinematic();
	void ApplyPresetRetro();

	PostProcessParams& GetParams() { return params_; }
	const PostProcessParams& GetParams() const { return params_; }
	float& GetBloomSpread() { return bloomSpread_; }

	D3D12_GPU_DESCRIPTOR_HANDLE GetOutputSrvHandle() const { return outputSrvGPU_; }

	void PrepareBloom(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle);

private:
	PostProcessManager() = default;
	~PostProcessManager() = default;
	PostProcessManager(const PostProcessManager&) = delete;
	PostProcessManager& operator=(const PostProcessManager&) = delete;

	void CreateRootSignature();
	void CreatePipelines(IDxcUtils* dxcUtils, IDxcCompiler3* dxcCompiler, IDxcIncludeHandler* dxcIncludeHandler);
	void CreateRenderTargets();
	void CreateConstantBuffers();

	void SyncConstantBuffers();
	void RunBloomPasses(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle);
	void TransitionResource(ID3D12GraphicsCommandList* commandList, ID3D12Resource* resource, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);

private:
	DirectXCommon* dxCommon_ = nullptr;
	SrvManager* srvManager_ = nullptr;

	uint32_t width_ = 1280;
	uint32_t height_ = 720;
	uint32_t bloomWidth_ = 640;
	uint32_t bloomHeight_ = 360;

	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> bloomExtractPso_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> blurPso_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> compositePso_;

	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvHeap_;

	// [0] BloomExtract (HDR 1/2), [1] BlurH (HDR 1/2), [2] BlurV (HDR 1/2), [3] Output (Full UNORM)
	Microsoft::WRL::ComPtr<ID3D12Resource> bloomExtractTex_;
	Microsoft::WRL::ComPtr<ID3D12Resource> bloomBlurHTex_;
	Microsoft::WRL::ComPtr<ID3D12Resource> bloomBlurVTex_;
	Microsoft::WRL::ComPtr<ID3D12Resource> outputTex_;

	D3D12_CPU_DESCRIPTOR_HANDLE bloomExtractRtv_{};
	D3D12_CPU_DESCRIPTOR_HANDLE bloomBlurHRtv_{};
	D3D12_CPU_DESCRIPTOR_HANDLE bloomBlurVRtv_{};
	D3D12_CPU_DESCRIPTOR_HANDLE outputRtv_{};

	uint32_t bloomExtractSrvIdx_ = UINT32_MAX;
	uint32_t bloomBlurHSrvIdx_ = UINT32_MAX;
	uint32_t bloomBlurVSrvIdx_ = UINT32_MAX;
	uint32_t outputSrvIdx_ = UINT32_MAX;

	D3D12_GPU_DESCRIPTOR_HANDLE bloomExtractSrvGPU_{};
	D3D12_GPU_DESCRIPTOR_HANDLE bloomBlurHSrvGPU_{};
	D3D12_GPU_DESCRIPTOR_HANDLE bloomBlurVSrvGPU_{};
	D3D12_GPU_DESCRIPTOR_HANDLE outputSrvGPU_{};

	// H-Blur / V-Blur 間の GPU-CPU 上書き競合を避けるため CBV を分離
	Microsoft::WRL::ComPtr<ID3D12Resource> paramsResource_;
	PostProcessParams* mappedParams_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> blurHResource_;
	BlurParams* mappedBlurH_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> blurVResource_;
	BlurParams* mappedBlurV_ = nullptr;

	PostProcessParams params_{};
	float bloomSpread_ = 1.5f;
	bool initialized_ = false;
};