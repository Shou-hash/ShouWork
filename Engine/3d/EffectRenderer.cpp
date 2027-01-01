#define NOMINMAX
#include "Engine/3d/EffectRenderer.h"
#include "Engine/3d/SceneEnvironment.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <iterator>

static_assert(sizeof(EffectData) == 64, "Effect.hlsli の EffectData と大きさを揃える");

namespace {
	struct EffectTypeInfo {
		uint32_t particleCount;
		float life;        // 最後の粒が消えるまでの秒数
		bool isContinuous; // true: duration の間ずっと粒を出す
	};
	constexpr EffectTypeInfo kTypeInfos[] = {
		{ 620, 2.0f, false },  // WaterColumn
		{ 150, 1.0f, false },  // Sparks
		{ 70, 2.0f, false },   // Cotton
		{ 130, 0.75f, true },  // Gather
		{ 1500, 1.3f, true },  // SandWind
		{ 34, 2.2f, false },   // Dust
		{ 220, 1.7f, true },   // Aura
		{ 90, 0.55f, true },   // Trail
		{ 130, 1.1f, true },   // Bubbles
		{ 260, 1.9f, true },   // Embers
		{ 420, 4.0f, true },   // Leaves
		{ 1, 0.0f, true },     // Orb
		{ 96, 0.0f, false },   // WaterWall（最大半径に達したら消す）
		{ 1, 0.38f, false },   // Flash
		{ 260, 2.0f, true },   // LifeMotes
		{ 320, 3.0f, false },  // Sprouts
		{ 110, 0.6f, true },   // LeafSpiral
		{ 130, 1.7f, false },  // LeafBurst
		{ 1, 0.55f, false },   // WindRing
		{ 160, 0.0f, true },   // Vine（蔓の節 120 + 葉 40）
	};
	static_assert(std::size(kTypeInfos) == static_cast<size_t>(EffectType::Count));

	const EffectTypeInfo& GetInfo(EffectType type) { return kTypeInfos[static_cast<size_t>(type)]; }

	bool IsFinished(const EffectData& data) {
		if (data.type == EffectType::WaterWall) {
			return data.age * data.direction.x >= data.direction.y;
		}
		const EffectTypeInfo& info = GetInfo(data.type);
		return data.age >= info.life + (info.isContinuous ? data.duration : 0.0f);
	}
}

EffectRenderer* EffectRenderer::GetInstance() {
	static EffectRenderer instance;
	return &instance;
}

void EffectRenderer::Initialize(
	DirectXCommon* dxCommon,
	ID3D12RootSignature* rootSignature,
	IDxcUtils* dxcUtils,
	IDxcCompiler3* dxcCompiler,
	IDxcIncludeHandler* dxcIncludeHandler)
{
	assert(dxCommon && rootSignature);
	dxCommon_ = dxCommon;
	ID3D12Device* device = dxCommon_->GetDevice();

	constantResource_ = CreateBufferResource(device, static_cast<size_t>(kConstantStride) * kMaxEmitters);
	constantResource_->Map(0, nullptr, reinterpret_cast<void**>(&constantData_));

	const auto vs = CompileShader(L"Engine/Shaders/Effect.VS.hlsl", L"vs_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);
	const auto ps = CompileShader(L"Engine/Shaders/Effect.PS.hlsl", L"ps_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);

	D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
	desc.pRootSignature = rootSignature;
	desc.VS = { vs->GetBufferPointer(), vs->GetBufferSize() };
	desc.PS = { ps->GetBufferPointer(), ps->GetBufferSize() };
	desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	desc.SampleDesc.Count = 1;
	desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	desc.RasterizerState.DepthClipEnable = TRUE;
	desc.NumRenderTargets = 1;
	desc.RTVFormats[0] = kSceneColorFormat;
	// 乗算済みα: 光を足す粒と、奥を隠す粒を1つの設定で描く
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

void EffectRenderer::Finalize() {
	emitters_.clear();
	pipelineState_.Reset();
	constantResource_.Reset();
	constantData_ = nullptr;
	dxCommon_ = nullptr;
}

uint32_t EffectRenderer::Emit(const EffectData& data) {
	if (emitters_.size() >= kMaxEmitters) { return 0; }
	Emitter emitter;
	emitter.id = nextId_++;
	emitter.data = data;
	emitter.data.age = 0.0f;
	emitter.data.seed = std::fmod(static_cast<float>(emitter.id) * 13.37f, 97.0f);
	emitters_.push_back(emitter);
	return emitter.id;
}

EffectRenderer::Emitter* EffectRenderer::Find(uint32_t id) {
	if (id == 0) { return nullptr; }
	const auto it = std::find_if(emitters_.begin(), emitters_.end(), [id](const Emitter& e) { return e.id == id; });
	return (it != emitters_.end()) ? &*it : nullptr;
}

void EffectRenderer::Move(uint32_t id, const Vector3& position, const Vector3& direction) {
	if (Emitter* emitter = Find(id)) {
		emitter->data.position = position;
		emitter->data.direction = direction;
	}
}

void EffectRenderer::SetSize(uint32_t id, float size) {
	if (Emitter* emitter = Find(id)) { emitter->data.size = size; }
}

void EffectRenderer::SetStrength(uint32_t id, float strength) {
	if (Emitter* emitter = Find(id)) { emitter->data.strength = strength; }
}

void EffectRenderer::Stop(uint32_t id) {
	if (Emitter* emitter = Find(id)) {
		emitter->data.duration = std::min(emitter->data.duration, emitter->data.age);
	}
}

void EffectRenderer::SetFrozen(bool isFrozen) {
	if (isFrozen == isFrozen_) { return; }
	isFrozen_ = isFrozen;
	for (auto& emitter : emitters_) { emitter.isFrozen = isFrozen; }
}

void EffectRenderer::Update(float dt) {
	for (auto& emitter : emitters_) {
		if (!emitter.isFrozen) { emitter.data.age += dt; }
	}
	std::erase_if(emitters_, [](const Emitter& e) { return IsFinished(e.data); });
}

void EffectRenderer::Draw() {
	if (emitters_.empty() || !constantData_) { return; }
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	dxCommon_->BeginSceneDepthRead();
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetPipelineState(pipelineState_.Get());
	for (size_t i = 0; i < emitters_.size(); ++i) {
		const EffectData& data = emitters_[i].data;
		std::memcpy(constantData_ + i * kConstantStride, &data, sizeof(EffectData));
		commandList->SetGraphicsRootConstantBufferView(2, constantResource_->GetGPUVirtualAddress() + i * kConstantStride);
		commandList->DrawInstanced(6, GetInfo(data.type).particleCount, 0, 0);
	}
	dxCommon_->EndSceneDepthRead();
}
