#define NOMINMAX
#include "Engine/2d/ScreenEffect.h"
#include <cassert>

ScreenEffect* ScreenEffect::GetInstance() {
	static ScreenEffect instance;
	return &instance;
}

void ScreenEffect::Initialize(
	DirectXCommon* dxCommon,
	ID3D12RootSignature* rootSignature,
	IDxcUtils* dxcUtils,
	IDxcCompiler3* dxcCompiler,
	IDxcIncludeHandler* dxcIncludeHandler)
{
	assert(dxCommon && rootSignature);
	dxCommon_ = dxCommon;
	ID3D12Device* device = dxCommon_->GetDevice();

	constantResource_ = CreateBufferResource(device, (sizeof(ScreenEffectParams) + 255) & ~size_t(255));
	constantResource_->Map(0, nullptr, reinterpret_cast<void**>(&constantData_));

	const auto vs = CompileShader(L"Engine/Shaders/Fullscreen.VS.hlsl", L"vs_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);
	const auto ps = CompileShader(L"Engine/Shaders/ScreenEffect.PS.hlsl", L"ps_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature;
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = kSceneColorFormat;
	desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT; // 深度は使わないが、描画先に付いたままなので形式を合わせる
	// 乗算済みα: 光を足す所と、奥を暗くする所を1つの設定で描く
	auto& blend = desc.BlendState.RenderTarget[0];
	blend.BlendEnable = TRUE;
	blend.SrcBlend = D3D12_BLEND_ONE;
	blend.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.BlendOp = D3D12_BLEND_OP_ADD;
	blend.SrcBlendAlpha = D3D12_BLEND_ZERO;
	blend.DestBlendAlpha = D3D12_BLEND_ONE;
	blend.BlendOpAlpha = D3D12_BLEND_OP_ADD;
	blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;
	const HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&pipelineState_));
	assert(SUCCEEDED(hr));
	(void)hr;
}

void ScreenEffect::Finalize() {
	pipelineState_.Reset();
	constantResource_.Reset();
	constantData_ = nullptr;
	dxCommon_ = nullptr;
}

void ScreenEffect::Draw() {
	const ScreenEffectParams& p = params_;
	const bool isVisible = p.letterbox > 0.0f || p.speedLines > 0.01f || p.lifeGlow > 0.01f || p.impact > 0.01f || p.reticle > 0.01f;
	if (!isVisible || !constantData_) { return; }
	*constantData_ = params_;
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetPipelineState(pipelineState_.Get());
	commandList->SetGraphicsRootConstantBufferView(0, constantResource_->GetGPUVirtualAddress());
	commandList->DrawInstanced(3, 1, 0, 0);
}
