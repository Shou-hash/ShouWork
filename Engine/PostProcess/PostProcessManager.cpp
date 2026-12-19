#define NOMINMAX
#include "Engine/PostProcess/PostProcessManager.h"
#include "Engine/Base/DirectXCommon.h"
#include "Engine/Base/SrvManager.h"
#include "Engine/Base/WinApp.h"
#include <algorithm>
#include <cassert>
#include <cstring>

#ifdef USE_IMGUI
#include "Engine/2d/ImGuiManager.h"
#endif

PostProcessManager* PostProcessManager::GetInstance() {
	static PostProcessManager instance;
	return &instance;
}

void PostProcessManager::Initialize(
	DirectXCommon* dxCommon,
	SrvManager* srvManager,
	IDxcUtils* dxcUtils,
	IDxcCompiler3* dxcCompiler,
	IDxcIncludeHandler* dxcIncludeHandler)
{
	assert(dxCommon && srvManager && dxcUtils && dxcCompiler && dxcIncludeHandler);
	dxCommon_ = dxCommon;
	srvManager_ = srvManager;

	width_ = WinApp::kWindowWidth;
	height_ = WinApp::kWindowHeight;
	bloomWidth_ = std::max(1u, width_ / 2);
	bloomHeight_ = std::max(1u, height_ / 2);

	CreateRootSignature();
	CreatePipelines(dxcUtils, dxcCompiler, dxcIncludeHandler);
	CreateRenderTargets();
	CreateConstantBuffers();
	SyncConstantBuffers();

	initialized_ = true;
}

void PostProcessManager::Finalize() {
	if (!initialized_) { return; }

	if (dxCommon_) {
		dxCommon_->SetSceneDisplaySrvHandle({});
	}

	if (srvManager_) {
		auto freeSrv = [&](uint32_t& idx) {
			if (idx != UINT32_MAX) {
				srvManager_->Free(idx);
				idx = UINT32_MAX;
			}
			};
		freeSrv(bloomExtractSrvIdx_);
		freeSrv(bloomBlurHSrvIdx_);
		freeSrv(bloomBlurVSrvIdx_);
		freeSrv(outputSrvIdx_);
	}

	paramsResource_.Reset();
	blurHResource_.Reset();
	blurVResource_.Reset();
	mappedParams_ = nullptr;
	mappedBlurH_ = nullptr;
	mappedBlurV_ = nullptr;

	bloomExtractTex_.Reset();
	bloomBlurHTex_.Reset();
	bloomBlurVTex_.Reset();
	outputTex_.Reset();
	rtvHeap_.Reset();

	bloomExtractPso_.Reset();
	blurPso_.Reset();
	compositePso_.Reset();
	rootSignature_.Reset();

	dxCommon_ = nullptr;
	srvManager_ = nullptr;
	initialized_ = false;
}

void PostProcessManager::CreateRootSignature() {
	D3D12_DESCRIPTOR_RANGE range0{};
	range0.BaseShaderRegister = 0;
	range0.NumDescriptors = 1;
	range0.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	range0.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	D3D12_DESCRIPTOR_RANGE range1{};
	range1.BaseShaderRegister = 1;
	range1.NumDescriptors = 1;
	range1.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	range1.OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	D3D12_ROOT_PARAMETER params[3]{};
	// [0] CBV b0 (Pixel)
	params[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	params[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	params[0].Descriptor.ShaderRegister = 0;

	// [1] SRV t0 (Pixel)
	params[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	params[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	params[1].DescriptorTable.pDescriptorRanges = &range0;
	params[1].DescriptorTable.NumDescriptorRanges = 1;

	// [2] SRV t1 (Pixel)
	params[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	params[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	params[2].DescriptorTable.pDescriptorRanges = &range1;
	params[2].DescriptorTable.NumDescriptorRanges = 1;

	D3D12_STATIC_SAMPLER_DESC sampler{};
	sampler.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	sampler.AddressU = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
	sampler.AddressV = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
	sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
	sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
	sampler.MaxLOD = D3D12_FLOAT32_MAX;
	sampler.ShaderRegister = 0;
	sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	D3D12_ROOT_SIGNATURE_DESC desc{};
	desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_NONE;
	desc.pParameters = params;
	desc.NumParameters = _countof(params);
	desc.pStaticSamplers = &sampler;
	desc.NumStaticSamplers = 1;

	Microsoft::WRL::ComPtr<ID3DBlob> sigBlob;
	Microsoft::WRL::ComPtr<ID3DBlob> errBlob;
	HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
	assert(SUCCEEDED(hr));

	hr = dxCommon_->GetDevice()->CreateRootSignature(
		0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&rootSignature_));
	assert(SUCCEEDED(hr));
}

void PostProcessManager::CreatePipelines(
	IDxcUtils* dxcUtils, IDxcCompiler3* dxcCompiler, IDxcIncludeHandler* dxcIncludeHandler)
{
	auto vsBlob = CompileShader(L"Engine/Shaders/Fullscreen.VS.hlsl", L"vs_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);
	auto extractPsBlob = CompileShader(L"Engine/Shaders/BloomExtract.PS.hlsl", L"ps_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);
	auto blurPsBlob = CompileShader(L"Engine/Shaders/GaussianBlur.PS.hlsl", L"ps_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);
	auto compositePsBlob = CompileShader(L"Engine/Shaders/PostProcess.PS.hlsl", L"ps_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);

	auto makePso = [&](IDxcBlob* psBlob, DXGI_FORMAT rtvFormat, Microsoft::WRL::ComPtr<ID3D12PipelineState>& outPso) {
		D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
		psoDesc.pRootSignature = rootSignature_.Get();
		psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
		psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
		psoDesc.InputLayout = { nullptr, 0 };

		D3D12_BLEND_DESC blend{};
		blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
		blend.RenderTarget[0].BlendEnable = FALSE;
		psoDesc.BlendState = blend;

		D3D12_RASTERIZER_DESC raster{};
		raster.CullMode = D3D12_CULL_MODE_NONE;
		raster.FillMode = D3D12_FILL_MODE_SOLID;
		psoDesc.RasterizerState = raster;

		D3D12_DEPTH_STENCIL_DESC depth{};
		depth.DepthEnable = FALSE;
		depth.StencilEnable = FALSE;
		psoDesc.DepthStencilState = depth;

		psoDesc.NumRenderTargets = 1;
		psoDesc.RTVFormats[0] = rtvFormat;
		psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
		psoDesc.SampleDesc.Count = 1;
		psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

		HRESULT hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&outPso));
		assert(SUCCEEDED(hr));
		};

	makePso(extractPsBlob.Get(), DXGI_FORMAT_R16G16B16A16_FLOAT, bloomExtractPso_);
	makePso(blurPsBlob.Get(), DXGI_FORMAT_R16G16B16A16_FLOAT, blurPso_);
	makePso(compositePsBlob.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, compositePso_);
}

void PostProcessManager::CreateRenderTargets() {
	ID3D12Device* device = dxCommon_->GetDevice();
	rtvHeap_ = CreateDescriptorHeap(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 4, false);
	UINT rtvInc = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);

	auto createRT = [&](
		uint32_t w, uint32_t h, DXGI_FORMAT format, uint32_t rtvSlot,
		Microsoft::WRL::ComPtr<ID3D12Resource>& outTex,
		D3D12_CPU_DESCRIPTOR_HANDLE& outRtv,
		uint32_t& outSrvIdx,
		D3D12_GPU_DESCRIPTOR_HANDLE& outSrvGpu)
		{
			D3D12_RESOURCE_DESC desc{};
			desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
			desc.Width = w;
			desc.Height = h;
			desc.DepthOrArraySize = 1;
			desc.MipLevels = 1;
			desc.Format = format;
			desc.SampleDesc.Count = 1;
			desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

			D3D12_HEAP_PROPERTIES heap{};
			heap.Type = D3D12_HEAP_TYPE_DEFAULT;

			D3D12_CLEAR_VALUE clearVal{};
			clearVal.Format = format;
			clearVal.Color[0] = 0.0f;
			clearVal.Color[1] = 0.0f;
			clearVal.Color[2] = 0.0f;
			clearVal.Color[3] = 1.0f;

			HRESULT hr = device->CreateCommittedResource(
				&heap, D3D12_HEAP_FLAG_NONE, &desc,
				D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
				&clearVal, IID_PPV_ARGS(&outTex));
			assert(SUCCEEDED(hr));

			outRtv = GetCPUDescriptorHandle(rtvHeap_.Get(), rtvInc, rtvSlot);
			D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
			rtvDesc.Format = format;
			rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
			device->CreateRenderTargetView(outTex.Get(), &rtvDesc, outRtv);

			outSrvIdx = srvManager_->Allocate();
			srvManager_->CreateSRVforTexture2D(outSrvIdx, outTex.Get(), format, 1);
			outSrvGpu = srvManager_->GetGPUDescriptorHandle(outSrvIdx);
		};

	createRT(bloomWidth_, bloomHeight_, DXGI_FORMAT_R16G16B16A16_FLOAT, 0, bloomExtractTex_, bloomExtractRtv_, bloomExtractSrvIdx_, bloomExtractSrvGPU_);
	createRT(bloomWidth_, bloomHeight_, DXGI_FORMAT_R16G16B16A16_FLOAT, 1, bloomBlurHTex_, bloomBlurHRtv_, bloomBlurHSrvIdx_, bloomBlurHSrvGPU_);
	createRT(bloomWidth_, bloomHeight_, DXGI_FORMAT_R16G16B16A16_FLOAT, 2, bloomBlurVTex_, bloomBlurVRtv_, bloomBlurVSrvIdx_, bloomBlurVSrvGPU_);
	createRT(width_, height_, DXGI_FORMAT_R8G8B8A8_UNORM, 3, outputTex_, outputRtv_, outputSrvIdx_, outputSrvGPU_);
}

void PostProcessManager::CreateConstantBuffers() {
	ID3D12Device* device = dxCommon_->GetDevice();
	constexpr size_t kParamsSize = (sizeof(PostProcessParams) + 255) & ~size_t(255);
	constexpr size_t kBlurSize = (sizeof(BlurParams) + 255) & ~size_t(255);

	paramsResource_ = CreateBufferResource(device, kParamsSize);
	paramsResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedParams_));

	blurHResource_ = CreateBufferResource(device, kBlurSize);
	blurHResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedBlurH_));

	blurVResource_ = CreateBufferResource(device, kBlurSize);
	blurVResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedBlurV_));
}

void PostProcessManager::SyncConstantBuffers() {
	if (mappedParams_) {
		*mappedParams_ = params_;
	}
	if (mappedBlurH_) {
		mappedBlurH_->texelSizeX = 1.0f / static_cast<float>(bloomWidth_);
		mappedBlurH_->texelSizeY = 1.0f / static_cast<float>(bloomHeight_);
		mappedBlurH_->directionX = 1.0f;
		mappedBlurH_->directionY = 0.0f;
		mappedBlurH_->spread = bloomSpread_;
	}
	if (mappedBlurV_) {
		mappedBlurV_->texelSizeX = 1.0f / static_cast<float>(bloomWidth_);
		mappedBlurV_->texelSizeY = 1.0f / static_cast<float>(bloomHeight_);
		mappedBlurV_->directionX = 0.0f;
		mappedBlurV_->directionY = 1.0f;
		mappedBlurV_->spread = bloomSpread_;
	}
}

void PostProcessManager::TransitionResource(
	ID3D12GraphicsCommandList* commandList,
	ID3D12Resource* resource,
	D3D12_RESOURCE_STATES before,
	D3D12_RESOURCE_STATES after)
{
	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = resource;
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = before;
	barrier.Transition.StateAfter = after;
	commandList->ResourceBarrier(1, &barrier);
}

void PostProcessManager::RunBloomPasses(
	ID3D12GraphicsCommandList* commandList,
	D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle)
{
	D3D12_VIEWPORT halfVp{ 0.0f, 0.0f, static_cast<float>(bloomWidth_), static_cast<float>(bloomHeight_), 0.0f, 1.0f };
	D3D12_RECT halfScissor{ 0, 0, static_cast<LONG>(bloomWidth_), static_cast<LONG>(bloomHeight_) };
	commandList->RSSetViewports(1, &halfVp);
	commandList->RSSetScissorRects(1, &halfScissor);

	// Pass 1: 高輝度抽出
	TransitionResource(commandList, bloomExtractTex_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	commandList->OMSetRenderTargets(1, &bloomExtractRtv_, FALSE, nullptr);
	commandList->SetPipelineState(bloomExtractPso_.Get());
	commandList->SetGraphicsRootConstantBufferView(0, paramsResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(1, sceneSrvHandle);
	commandList->DrawInstanced(3, 1, 0, 0);
	TransitionResource(commandList, bloomExtractTex_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

	// Pass 2: 水平ガウシアンブラー
	TransitionResource(commandList, bloomBlurHTex_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	commandList->OMSetRenderTargets(1, &bloomBlurHRtv_, FALSE, nullptr);
	commandList->SetPipelineState(blurPso_.Get());
	commandList->SetGraphicsRootConstantBufferView(0, blurHResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(1, bloomExtractSrvGPU_);
	commandList->DrawInstanced(3, 1, 0, 0);
	TransitionResource(commandList, bloomBlurHTex_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

	// Pass 3: 垂直ガウシアンブラー
	TransitionResource(commandList, bloomBlurVTex_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	commandList->OMSetRenderTargets(1, &bloomBlurVRtv_, FALSE, nullptr);
	commandList->SetPipelineState(blurPso_.Get());
	commandList->SetGraphicsRootConstantBufferView(0, blurVResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(1, bloomBlurHSrvGPU_);
	commandList->DrawInstanced(3, 1, 0, 0);
	TransitionResource(commandList, bloomBlurVTex_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void PostProcessManager::ExecuteToOffscreen(
	ID3D12GraphicsCommandList* commandList,
	D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle)
{
	if (!initialized_) { return; }

	SyncConstantBuffers();
	srvManager_->PreDraw();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	if (params_.enablePostProcess != 0 && params_.enableBloom != 0) {
		RunBloomPasses(commandList, sceneSrvHandle);
	}

	// Pass 4: 最終合成 -> outputTex_
	TransitionResource(commandList, outputTex_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
	commandList->OMSetRenderTargets(1, &outputRtv_, FALSE, nullptr);

	D3D12_VIEWPORT fullVp{ 0.0f, 0.0f, static_cast<float>(width_), static_cast<float>(height_), 0.0f, 1.0f };
	D3D12_RECT fullScissor{ 0, 0, static_cast<LONG>(width_), static_cast<LONG>(height_) };
	commandList->RSSetViewports(1, &fullVp);
	commandList->RSSetScissorRects(1, &fullScissor);

	commandList->SetPipelineState(compositePso_.Get());
	commandList->SetGraphicsRootConstantBufferView(0, paramsResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(1, sceneSrvHandle);
	commandList->SetGraphicsRootDescriptorTable(2, bloomBlurVSrvGPU_);
	commandList->DrawInstanced(3, 1, 0, 0);

	TransitionResource(commandList, outputTex_.Get(), D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

void PostProcessManager::ExecuteToCurrentRenderTarget(
	ID3D12GraphicsCommandList* commandList,
	D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle,
	uint32_t targetWidth,
	uint32_t targetHeight)
{
	if (!initialized_) { return; }

	SyncConstantBuffers();
	srvManager_->PreDraw();
	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// Release ビルドでは現在バインド済みのバックバッファを上書きしないよう、
	// Bloom パスは先に済ませてからバックバッファへ出力する構成とする
	// （呼び出し元で PreDraw() の前に RunBloom したい場合は ExecuteToOffscreen を使用）
	D3D12_VIEWPORT vp{ 0.0f, 0.0f, static_cast<float>(targetWidth), static_cast<float>(targetHeight), 0.0f, 1.0f };
	D3D12_RECT scissor{ 0, 0, static_cast<LONG>(targetWidth), static_cast<LONG>(targetHeight) };
	commandList->RSSetViewports(1, &vp);
	commandList->RSSetScissorRects(1, &scissor);

	commandList->SetPipelineState(compositePso_.Get());
	commandList->SetGraphicsRootConstantBufferView(0, paramsResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(1, sceneSrvHandle);
	commandList->SetGraphicsRootDescriptorTable(2, bloomBlurVSrvGPU_);
	commandList->DrawInstanced(3, 1, 0, 0);
}

void PostProcessManager::ApplyPresetDefault() {
	params_ = PostProcessParams{};
	bloomSpread_ = 1.5f;
}

void PostProcessManager::ApplyPresetCyberpunk() {
	params_ = PostProcessParams{};
	params_.bloomThreshold = 0.55f;
	params_.bloomSoftKnee = 0.6f;
	params_.bloomIntensity = 1.35f;
	params_.exposure = 1.15f;
	params_.vignetteIntensity = 0.45f;
	params_.chromaticAberration = 0.008f;
	params_.contrast = 1.15f;
	params_.saturation = 1.35f;
	bloomSpread_ = 2.2f;
}

void PostProcessManager::ApplyPresetCinematic() {
	params_ = PostProcessParams{};
	params_.bloomThreshold = 0.9f;
	params_.bloomIntensity = 0.45f;
	params_.exposure = 0.95f;
	params_.vignetteIntensity = 0.55f;
	params_.vignettePower = 1.4f;
	params_.contrast = 1.12f;
	params_.saturation = 0.88f;
	bloomSpread_ = 1.6f;
}

void PostProcessManager::ApplyPresetRetro() {
	params_ = PostProcessParams{};
	params_.enableBloom = 0;
	params_.vignetteIntensity = 0.65f;
	params_.chromaticAberration = 0.005f;
	params_.sepia = 0.75f;
	params_.contrast = 1.08f;
	bloomSpread_ = 1.2f;
}

void PostProcessManager::PrepareBloom(
	ID3D12GraphicsCommandList* commandList,
	D3D12_GPU_DESCRIPTOR_HANDLE sceneSrvHandle)
{
	if (!initialized_) { return; }
	SyncConstantBuffers();
	if (params_.enablePostProcess != 0 && params_.enableBloom != 0) {
		srvManager_->PreDraw();
		commandList->SetGraphicsRootSignature(rootSignature_.Get());
		commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		RunBloomPasses(commandList, sceneSrvHandle);
	}
}

void PostProcessManager::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Text("Post-Processing Stack");
	ImGui::Separator();

	bool enabled = (params_.enablePostProcess != 0);
	if (ImGui::Checkbox("Enable Post Process", &enabled)) {
		params_.enablePostProcess = enabled ? 1u : 0u;
	}

	if (ImGui::Button("Default")) { ApplyPresetDefault(); }
	ImGui::SameLine();
	if (ImGui::Button("Cyberpunk")) { ApplyPresetCyberpunk(); }
	ImGui::SameLine();
	if (ImGui::Button("Cinematic")) { ApplyPresetCinematic(); }
	ImGui::SameLine();
	if (ImGui::Button("Retro")) { ApplyPresetRetro(); }

	if (!enabled) { return; }

	if (ImGui::CollapsingHeader("Bloom", ImGuiTreeNodeFlags_DefaultOpen)) {
		bool bloomOn = (params_.enableBloom != 0);
		if (ImGui::Checkbox("Enable Bloom", &bloomOn)) {
			params_.enableBloom = bloomOn ? 1u : 0u;
		}
		if (bloomOn) {
			ImGui::SliderFloat("Threshold", &params_.bloomThreshold, 0.0f, 2.0f);
			ImGui::SliderFloat("Soft Knee", &params_.bloomSoftKnee, 0.0f, 1.0f);
			ImGui::SliderFloat("Intensity", &params_.bloomIntensity, 0.0f, 3.0f);
			ImGui::SliderFloat("Blur Spread", &bloomSpread_, 0.5f, 4.0f);
		}
	}

	if (ImGui::CollapsingHeader("Tone Mapping & Exposure", ImGuiTreeNodeFlags_DefaultOpen)) {
		bool tmOn = (params_.enableToneMapping != 0);
		if (ImGui::Checkbox("ACES Filmic Tone Mapping", &tmOn)) {
			params_.enableToneMapping = tmOn ? 1u : 0u;
		}
		ImGui::SliderFloat("Exposure", &params_.exposure, 0.1f, 3.0f);
		ImGui::SliderFloat("Gamma", &params_.gamma, 0.5f, 2.5f);
	}

	if (ImGui::CollapsingHeader("Lens & Screen Effects", ImGuiTreeNodeFlags_DefaultOpen)) {
		bool vigOn = (params_.enableVignette != 0);
		if (ImGui::Checkbox("Enable Vignette", &vigOn)) {
			params_.enableVignette = vigOn ? 1u : 0u;
		}
		if (vigOn) {
			ImGui::SliderFloat("Vignette Intensity", &params_.vignetteIntensity, 0.0f, 1.5f);
			ImGui::SliderFloat("Vignette Power", &params_.vignettePower, 0.5f, 4.0f);
		}
		ImGui::SliderFloat("Chromatic Aberration", &params_.chromaticAberration, 0.0f, 0.05f, "%.4f");
		ImGui::SliderFloat("Radial Blur Strength", &params_.radialBlurStrength, 0.0f, 0.5f);
		if (params_.radialBlurStrength > 0.0f) {
			float center[2] = { params_.radialBlurCenterX, params_.radialBlurCenterY };
			if (ImGui::SliderFloat2("Radial Blur Center", center, 0.0f, 1.0f)) {
				params_.radialBlurCenterX = center[0];
				params_.radialBlurCenterY = center[1];
			}
		}
	}

	if (ImGui::CollapsingHeader("Color Grading", ImGuiTreeNodeFlags_DefaultOpen)) {
		ImGui::SliderFloat("Brightness", &params_.brightness, -0.5f, 0.5f);
		ImGui::SliderFloat("Contrast", &params_.contrast, 0.2f, 2.5f);
		ImGui::SliderFloat("Saturation", &params_.saturation, 0.0f, 2.5f);
		ImGui::SliderFloat("Grayscale", &params_.grayscale, 0.0f, 1.0f);
		ImGui::SliderFloat("Sepia", &params_.sepia, 0.0f, 1.0f);
	}
#endif
}