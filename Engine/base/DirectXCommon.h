#pragma once
#include "Engine/Base/Common.h"
#include <chrono>
#include <thread>
#include <fstream>
#include <sstream>

class WinApp;
class SrvManager;

// =========================================================
// 1. DirectX12 ユーティリティ関数のプロトタイプ宣言
// =========================================================
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> CreateDescriptorHeap(
	ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE heapType, UINT numDescriptors, bool shadervisible);

void Log(std::ostream& os, const std::string& message);
void Log(const std::string& message);

std::wstring ConvertString(const std::string& str);
std::string ConvertString(const std::wstring& str);

Microsoft::WRL::ComPtr<IDxcBlob> CompileShader(
	const std::wstring& filePath, const wchar_t* profile,
	IDxcUtils* dxcUtils, IDxcCompiler3* dxcCompiler, IDxcIncludeHandler* includeHandler);

Microsoft::WRL::ComPtr<ID3D12Resource> CreateBufferResource(ID3D12Device* device, size_t sizeInBytes);

DirectX::ScratchImage LoadTexture(const std::string& filePath);
Microsoft::WRL::ComPtr<ID3D12Resource> CreateTextureResource(ID3D12Device* device, const DirectX::TexMetadata& metadata);
Microsoft::WRL::ComPtr<ID3D12Resource> CreateDepthStenciTextureResource(ID3D12Device* device, int32_t width, int32_t height);

D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, uint32_t descriptorSize, uint32_t Index);
D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, uint32_t descriptorSize, uint32_t Index);

ModelData LoadModelFile(const std::string& directoryPath, const std::string& fileName);
ModelData LoadObjFile(const std::string& directoryPath, const std::string& fileName);
MaterialData LoadMaterialTemplateFile(const std::string& directoryPath, const std::string& fileName);

Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureData(
	Microsoft::WRL::ComPtr<ID3D12Resource> texture,
	const DirectX::ScratchImage& mipImages,
	ID3D12Device* device,
	ID3D12GraphicsCommandList* commandList);

// =========================================================
// 2. DirectX12 基盤クラスの定義
// =========================================================
// オフスクリーン Scene の色形式。日なたと日陰の明暗差を潰さないよう HDR で描き、ポストプロセスで画面用に変換する
inline constexpr DXGI_FORMAT kSceneColorFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

class DirectXCommon {
public:
	// DirectX12基盤の初期化
	void Initialize(WinApp* winApp);

	// Unity風Sceneビュー用オフスクリーンレンダーターゲットの初期化
	void InitializeSceneRenderTarget(SrvManager* srvManager);

	// オフスクリーン3D描画の開始・終了
	void PreDrawScene();
	void PostDrawScene();

	// 描画先をオフスクリーン Scene に戻す（影の描画などで別の描画先に切り替えた後に使う）
	void BindSceneRenderTarget();

	// Scene の深度をシェーダーから読める状態にする / 書き込める状態へ戻す
	void BeginSceneDepthRead();
	void EndSceneDepthRead();
	D3D12_GPU_DESCRIPTOR_HANDLE GetSceneDepthSrvHandle() const { return sceneDepthSrvHandleGPU_; }

	// バックバッファ描画の前処理・後処理
	void PreDraw();
	void PostDraw();

	// FPS固定機能
	void InitializeFixFPS();
	void UpdateFixFPS();

	// getter群
	ID3D12Device* GetDevice() const { return device_.Get(); }
	ID3D12GraphicsCommandList* GetCommandList() const { return commandList_.Get(); }
	ID3D12CommandQueue* GetCommandQueue() const { return commandQueue_.Get(); }
	ID3D12DescriptorHeap* GetSrvDescriptorHeap() const { return srvDescriptorHeap_.Get(); }
	UINT GetDescriptorSize() const { return descriptorSize_; }
	uint32_t& GetSrvIndexCounter() { return srvIndexCounter_; }
	size_t GetSwapChainResourcesNum() const { return _countof(swapChainResources_); }

	// Sceneビュー表示用 SRV ハンドル取得（ポストプロセス出力が設定されていればそちらを返す）
	D3D12_GPU_DESCRIPTOR_HANDLE GetSceneSrvHandle() const {
		return (sceneDisplaySrvHandleGPU_.ptr != 0) ? sceneDisplaySrvHandleGPU_ : sceneSrvHandleGPU_;
	}
	// ポストプロセス入力用の生シーン SRV ハンドル取得
	D3D12_GPU_DESCRIPTOR_HANDLE GetSceneRawSrvHandle() const { return sceneSrvHandleGPU_; }
	// Sceneビューに表示する最終 SRV ハンドルを設定
	void SetSceneDisplaySrvHandle(D3D12_GPU_DESCRIPTOR_HANDLE handle) { sceneDisplaySrvHandleGPU_ = handle; }

	uint32_t GetBackBufferWidth() const { return backBufferWidth_; }
	uint32_t GetBackBufferHeight() const { return backBufferHeight_; }

	// ウィンドウサイズ変更時のスワップチェーン＆深度バッファ再生成
	void ResizeSwapChain(uint32_t width, uint32_t height);

	// GPUのコマンド完了待機（終了時・リサイズ時の安全同期）
	void WaitForGPU();

	// 終了処理（フェンスハンドル解放含む）
	void Finalize();

private:
	void InitializeDevice();
	void InitializeCommand();
	void InitializeSwapChain(WinApp* winApp);
	void InitializeRenderTargets();
	void InitializeDepthBuffer(WinApp* winApp);
	void InitializeFence();

private:
	Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory_;
	Microsoft::WRL::ComPtr<ID3D12Device> device_;
	Microsoft::WRL::ComPtr<ID3D12CommandQueue> commandQueue_;
	Microsoft::WRL::ComPtr<ID3D12CommandAllocator> commandAllocator_;
	Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> commandList_;
	Microsoft::WRL::ComPtr<IDXGISwapChain4> swapChain_;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtvDescriptorHeap_;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> dsvDescriptorHeap_;
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> srvDescriptorHeap_;
	Microsoft::WRL::ComPtr<ID3D12Resource> swapChainResources_[2];
	Microsoft::WRL::ComPtr<ID3D12Resource> depthStencilResource_;
	Microsoft::WRL::ComPtr<ID3D12Fence> fence_;

	// オフスクリーン Scene 描画用リソース
	Microsoft::WRL::ComPtr<ID3D12Resource> sceneRenderTarget_;
	Microsoft::WRL::ComPtr<ID3D12Resource> sceneDepthResource_;
	D3D12_CPU_DESCRIPTOR_HANDLE sceneRtvHandle_{};
	D3D12_CPU_DESCRIPTOR_HANDLE sceneDsvHandle_{};
	D3D12_GPU_DESCRIPTOR_HANDLE sceneDepthSrvHandleGPU_{};
	D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandleGPU_{};
	uint32_t sceneSrvIndex_ = UINT32_MAX;

	D3D12_CPU_DESCRIPTOR_HANDLE rtvHandles_[2]{};
	UINT descriptorSize_ = 0;
	uint32_t srvIndexCounter_ = 0;

	uint64_t fenceValue_ = 0;
	HANDLE fenceEvent_ = nullptr;

	std::chrono::steady_clock::time_point reference_;

	uint32_t backBufferWidth_ = WinApp::kWindowWidth;
	uint32_t backBufferHeight_ = WinApp::kWindowHeight;

	D3D12_GPU_DESCRIPTOR_HANDLE sceneDisplaySrvHandleGPU_{};
};