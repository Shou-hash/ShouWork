#define NOMINMAX
#include "Engine/3d/SceneEnvironment.h"
#include "Engine/3d/ModelDraw.h"
#include "Engine/Base/SrvManager.h"
#include "Engine/2d/ImGuiManager.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

namespace {
	constexpr float kRippleLife = 3.2f;
	constexpr float kSplashLife = 1.4f;
	constexpr uint32_t kSplashParticles = 320; // Splash.VS.hlsl の kParticles と同じ値
	constexpr float kInactiveAge = 1000.0f;
}

SceneEnvironment* SceneEnvironment::GetInstance() {
	static SceneEnvironment instance;
	return &instance;
}

void SceneEnvironment::Initialize(
	DirectXCommon* dxCommon,
	SrvManager* srvManager,
	ID3D12RootSignature* rootSignature,
	IDxcUtils* dxcUtils,
	IDxcCompiler3* dxcCompiler,
	IDxcIncludeHandler* dxcIncludeHandler)
{
	assert(dxCommon && srvManager && rootSignature);
	dxCommon_ = dxCommon;
	srvManager_ = srvManager;
	rootSignature_ = rootSignature;

	constantResource_ = CreateBufferResource(dxCommon_->GetDevice(), (sizeof(EnvironmentData) + 255) & ~size_t(255));
	constantResource_->Map(0, nullptr, reinterpret_cast<void**>(&data_));
	std::memset(data_, 0, sizeof(EnvironmentData));
	data_->lightViewProj = MakeIdentity4x4();
	data_->viewProj = MakeIdentity4x4();
	data_->invViewProj = MakeIdentity4x4();
	data_->sunDirection = { 0.0f, -1.0f, 0.0f };
	data_->shadowStrength = 1.0f;
	data_->ambientSky = { 0.21f, 0.265f, 0.33f };
	data_->ambientGround = { 0.075f, 0.090f, 0.080f };
	data_->hazeColor = { 0.15f, 0.21f, 0.29f };
	data_->fogDensity = 0.010f;
	data_->fogHeightFalloff = 0.012f;
	data_->shaftIntensity = 0.85f;
	data_->skyZenith = { 0.62f, 0.72f, 0.80f };
	data_->skyHorizon = { 0.30f, 0.39f, 0.46f };
	data_->forestColor = { 0.035f, 0.060f, 0.058f };
	data_->shadowTexelSize = 1.0f / static_cast<float>(kShadowMapSize);
	data_->shadowNormalBias = 0.06f;
	ClearWaterEffects();

	CreateShadowMaps();
	CreatePipelines(dxcUtils, dxcCompiler, dxcIncludeHandler);
}

void SceneEnvironment::Finalize() {
	if (srvManager_ && shadowSrvIndex_ != UINT32_MAX) {
		srvManager_->Free(shadowSrvIndex_);
		shadowSrvIndex_ = UINT32_MAX;
	}
	shadowPso_.Reset();
	shadowCutoutPso_.Reset();
	skyPso_.Reset();
	atmospherePso_.Reset();
	splashPso_.Reset();
	shadowMap_.Reset();
	staticShadowMap_.Reset();
	shadowDsvHeap_.Reset();
	constantResource_.Reset();
	data_ = nullptr;
	dxCommon_ = nullptr;
	srvManager_ = nullptr;
	rootSignature_ = nullptr;
}

void SceneEnvironment::CreateShadowMaps() {
	ID3D12Device* device = dxCommon_->GetDevice();

	D3D12_RESOURCE_DESC desc{};
	desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	desc.Width = kShadowMapSize;
	desc.Height = kShadowMapSize;
	desc.DepthOrArraySize = 1;
	desc.MipLevels = 1;
	desc.Format = DXGI_FORMAT_R32_TYPELESS;
	desc.SampleDesc.Count = 1;
	desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_HEAP_PROPERTIES heapProps{};
	heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;
	D3D12_CLEAR_VALUE clear{};
	clear.Format = DXGI_FORMAT_D32_FLOAT;
	clear.DepthStencil.Depth = 1.0f;
	HRESULT hr = device->CreateCommittedResource(
		&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clear, IID_PPV_ARGS(&shadowMap_));
	assert(SUCCEEDED(hr));
	hr = device->CreateCommittedResource(
		&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
		D3D12_RESOURCE_STATE_COPY_SOURCE, &clear, IID_PPV_ARGS(&staticShadowMap_));
	assert(SUCCEEDED(hr));
	isStaticShadowDirty_ = true;

	D3D12_DESCRIPTOR_HEAP_DESC heapDesc{};
	heapDesc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
	heapDesc.NumDescriptors = 2;
	hr = device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&shadowDsvHeap_));
	assert(SUCCEEDED(hr));

	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
	dsvDesc.Format = DXGI_FORMAT_D32_FLOAT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	device->CreateDepthStencilView(shadowMap_.Get(), &dsvDesc, GetShadowDsv(0));
	device->CreateDepthStencilView(staticShadowMap_.Get(), &dsvDesc, GetShadowDsv(1));

	shadowSrvIndex_ = srvManager_->Allocate();
	srvManager_->CreateSRVforTexture2D(shadowSrvIndex_, shadowMap_.Get(), DXGI_FORMAT_R32_FLOAT, 1);
}

void SceneEnvironment::CreatePipelines(IDxcUtils* dxcUtils, IDxcCompiler3* dxcCompiler, IDxcIncludeHandler* dxcIncludeHandler) {
	ID3D12Device* device = dxCommon_->GetDevice();
	auto compile = [&](const wchar_t* path, const wchar_t* profile) {
		return CompileShader(path, profile, dxcUtils, dxcCompiler, dxcIncludeHandler);
		};
	const auto shadowVs = compile(L"Engine/Shaders/Shadow.VS.hlsl", L"vs_6_0");
	const auto shadowPs = compile(L"Engine/Shaders/Shadow.PS.hlsl", L"ps_6_0");
	const auto fullscreenVs = compile(L"Engine/Shaders/Fullscreen.VS.hlsl", L"vs_6_0");
	const auto skyPs = compile(L"Engine/Shaders/Sky.PS.hlsl", L"ps_6_0");
	const auto atmospherePs = compile(L"Engine/Shaders/Atmosphere.PS.hlsl", L"ps_6_0");
	const auto splashVs = compile(L"Engine/Shaders/Splash.VS.hlsl", L"vs_6_0");
	const auto splashPs = compile(L"Engine/Shaders/Splash.PS.hlsl", L"ps_6_0");
	auto bytecode = [](IDxcBlob* blob) {
		return D3D12_SHADER_BYTECODE{ blob->GetBufferPointer(), blob->GetBufferSize() };
		};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC base{};
	base.pRootSignature = rootSignature_;
	base.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	base.SampleDesc.Count = 1;
	base.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	base.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
	base.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; // 建物は片面だけのモデルなので、裏からの光も遮るよう両面で描く

	// 影: 深度のみ
	{
		D3D12_INPUT_ELEMENT_DESC elements[5] = {
			{ "POSITION", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,       0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "INDEX",    0, DXGI_FORMAT_R32G32B32A32_SINT,  0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			{ "WEIGHT",   0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};
		D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = base;
		desc.InputLayout = { elements, _countof(elements) };
		desc.VS = bytecode(shadowVs.Get());
		desc.RasterizerState.DepthBias = 2000;
		desc.RasterizerState.SlopeScaledDepthBias = 2.0f;
		desc.RasterizerState.DepthClipEnable = TRUE;
		desc.DepthStencilState.DepthEnable = TRUE;
		desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
		desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
		desc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
		HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&shadowPso_));
		assert(SUCCEEDED(hr));
		desc.PS = bytecode(shadowPs.Get());
		hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&shadowCutoutPso_));
		assert(SUCCEEDED(hr));
	}

	base.NumRenderTargets = 1;
	base.RTVFormats[0] = kSceneColorFormat;
	auto& blend = base.BlendState.RenderTarget[0];
	// Scene の α は 1.0 のまま保つ
	blend.RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN | D3D12_COLOR_WRITE_ENABLE_BLUE;

	// 空と森の背景: 深度を使わず最初に塗る
	{
		D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = base;
		desc.VS = bytecode(fullscreenVs.Get());
		desc.PS = bytecode(skyPs.Get());
		desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
		HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&skyPso_));
		assert(SUCCEEDED(hr));
	}

	// 霧と光の筋: 色を足しつつ奥を薄める（乗算済みα）
	{
		D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = base;
		desc.VS = bytecode(fullscreenVs.Get());
		desc.PS = bytecode(atmospherePs.Get());
		auto& rt = desc.BlendState.RenderTarget[0];
		rt.BlendEnable = TRUE;
		rt.SrcBlend = D3D12_BLEND_ONE;
		rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		rt.BlendOp = D3D12_BLEND_OP_ADD;
		rt.SrcBlendAlpha = D3D12_BLEND_ZERO;
		rt.DestBlendAlpha = D3D12_BLEND_ONE;
		rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
		HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&atmospherePso_));
		assert(SUCCEEDED(hr));
	}

	// 水しぶき: 深度テストのみ行う半透明
	{
		D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = base;
		desc.VS = bytecode(splashVs.Get());
		desc.PS = bytecode(splashPs.Get());
		desc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
		desc.DepthStencilState.DepthEnable = TRUE;
		desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
		desc.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
		auto& rt = desc.BlendState.RenderTarget[0];
		rt.BlendEnable = TRUE;
		rt.SrcBlend = D3D12_BLEND_SRC_ALPHA;
		rt.DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
		rt.BlendOp = D3D12_BLEND_OP_ADD;
		rt.SrcBlendAlpha = D3D12_BLEND_ZERO;
		rt.DestBlendAlpha = D3D12_BLEND_ONE;
		rt.BlendOpAlpha = D3D12_BLEND_OP_ADD;
		HRESULT hr = device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&splashPso_));
		assert(SUCCEEDED(hr));
	}
}

void SceneEnvironment::SetEnabled(bool enabled) {
	if (data_) { data_->enabled = enabled ? 1.0f : 0.0f; }
	isStaticShadowDirty_ = true;
}

void SceneEnvironment::SetShadowBounds(const Vector3& center, float radius) {
	shadowCenter_ = center;
	shadowRadius_ = std::max(radius, 0.1f);
}

void SceneEnvironment::SetWaterLevel(float y) {
	if (data_) { data_->waterY = y; }
}

void SceneEnvironment::SetLeafClearing(const Vector3& center, float radius, const Vector3& viewTarget, float viewRadius) {
	if (!data_) { return; }
	data_->leafClearCenter = center;
	data_->leafClearRadius = radius;
	data_->leafViewTarget = viewTarget;
	data_->leafViewRadius = viewRadius;
}

void SceneEnvironment::UpdateLightMatrix() {
	const Vector3 z = data_->sunDirection;
	const Vector3 upHint = (std::abs(z.y) > 0.99f) ? Vector3{ 0.0f, 0.0f, 1.0f } : Vector3{ 0.0f, 1.0f, 0.0f };
	auto cross = [](const Vector3& a, const Vector3& b) {
		return Vector3{ a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
		};
	auto dot = [](const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
	Vector3 x = cross(upHint, z);
	const float inv = 1.0f / std::sqrt(dot(x, x));
	x = { x.x * inv, x.y * inv, x.z * inv };
	const Vector3 y = cross(z, x);
	const float r = shadowRadius_;
	const Vector3 eye = { shadowCenter_.x - z.x * r, shadowCenter_.y - z.y * r, shadowCenter_.z - z.z * r };

	Matrix4x4 view{};
	view.m[0][0] = x.x; view.m[0][1] = y.x; view.m[0][2] = z.x;
	view.m[1][0] = x.y; view.m[1][1] = y.y; view.m[1][2] = z.y;
	view.m[2][0] = x.z; view.m[2][1] = y.z; view.m[2][2] = z.z;
	view.m[3][0] = -dot(x, eye); view.m[3][1] = -dot(y, eye); view.m[3][2] = -dot(z, eye); view.m[3][3] = 1.0f;

	Matrix4x4 projection{};
	projection.m[0][0] = 1.0f / r;
	projection.m[1][1] = 1.0f / r;
	projection.m[2][2] = 1.0f / (2.0f * r);
	projection.m[3][3] = 1.0f;
	data_->lightViewProj = Multiply(view, projection);
}

void SceneEnvironment::Update(float dt, const DirectionalLight& sun) {
	if (!data_) { return; }
	data_->time += dt;
	data_->sunDirection = sun.direction;
	data_->sunColor = { sun.color.x * sun.intensity, sun.color.y * sun.intensity, sun.color.z * sun.intensity };
	UpdateLightMatrix();

	for (auto& ripple : data_->ripples) { ripple.z = std::min(ripple.z + dt, kInactiveAge); }
	for (auto& splash : data_->splashPosition) { splash.w = std::min(splash.w + dt, kInactiveAge); }
}

void SceneEnvironment::Bind(ID3D12GraphicsCommandList* commandList) {
	if (!data_) { return; }
	commandList->SetGraphicsRootConstantBufferView(8, constantResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(9, srvManager_->GetGPUDescriptorHandle(shadowSrvIndex_));
	commandList->SetGraphicsRootDescriptorTable(10, dxCommon_->GetSceneDepthSrvHandle());
}

void SceneEnvironment::SetCamera(const Matrix4x4& view, const Matrix4x4& projection, const Vector3& cameraPosition) {
	if (!data_) { return; }
	data_->viewProj = Multiply(view, projection);
	data_->invViewProj = Inverse(data_->viewProj);
	data_->cameraPosition = cameraPosition;
}

bool SceneEnvironment::BeginStaticShadowPass() {
	if (!isStaticShadowDirty_ && std::memcmp(&staticShadowViewProj_, &data_->lightViewProj, sizeof(Matrix4x4)) == 0) {
		return false;
	}
	isStaticShadowDirty_ = false;
	staticShadowViewProj_ = data_->lightViewProj;

	const auto toDepth = CD3DX12_RESOURCE_BARRIER::Transition(
		staticShadowMap_.Get(), D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
	dxCommon_->GetCommandList()->ResourceBarrier(1, &toDepth);
	BeginShadowTarget(1);
	dxCommon_->GetCommandList()->ClearDepthStencilView(GetShadowDsv(1), D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
	return true;
}

void SceneEnvironment::EndStaticShadowPass() {
	ModelDraw::SetShadowPass(false);
	const auto toCopy = CD3DX12_RESOURCE_BARRIER::Transition(
		staticShadowMap_.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_SOURCE);
	dxCommon_->GetCommandList()->ResourceBarrier(1, &toCopy);
}

void SceneEnvironment::BeginShadowPass() {
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	const auto toCopy = CD3DX12_RESOURCE_BARRIER::Transition(
		shadowMap_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
	commandList->ResourceBarrier(1, &toCopy);
	commandList->CopyResource(shadowMap_.Get(), staticShadowMap_.Get());
	const auto toDepth = CD3DX12_RESOURCE_BARRIER::Transition(
		shadowMap_.Get(), D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_DEPTH_WRITE);
	commandList->ResourceBarrier(1, &toDepth);
	BeginShadowTarget(0);
}

D3D12_CPU_DESCRIPTOR_HANDLE SceneEnvironment::GetShadowDsv(uint32_t index) const {
	const UINT dsvSize = dxCommon_->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	return GetCPUDescriptorHandle(shadowDsvHeap_.Get(), dsvSize, index);
}

void SceneEnvironment::BeginShadowTarget(uint32_t dsvIndex) {
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	const D3D12_CPU_DESCRIPTOR_HANDLE dsv = GetShadowDsv(dsvIndex);
	commandList->OMSetRenderTargets(0, nullptr, FALSE, &dsv);
	const D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<float>(kShadowMapSize), static_cast<float>(kShadowMapSize), 0.0f, 1.0f };
	const D3D12_RECT scissor{ 0, 0, static_cast<LONG>(kShadowMapSize), static_cast<LONG>(kShadowMapSize) };
	commandList->RSSetViewports(1, &viewport);
	commandList->RSSetScissorRects(1, &scissor);
	ModelDraw::SetShadowPass(true);
}

void SceneEnvironment::EndShadowPass() {
	ModelDraw::SetShadowPass(false);
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	const auto toSrv = CD3DX12_RESOURCE_BARRIER::Transition(
		shadowMap_.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	commandList->ResourceBarrier(1, &toSrv);
	dxCommon_->BindSceneRenderTarget();
}

void SceneEnvironment::DrawFullscreen(ID3D12PipelineState* pso) {
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetPipelineState(pso);
	commandList->DrawInstanced(3, 1, 0, 0);
}

void SceneEnvironment::DrawSky() {
	DrawFullscreen(skyPso_.Get());
}

void SceneEnvironment::DrawAtmosphere() {
	dxCommon_->BeginSceneDepthRead();
	DrawFullscreen(atmospherePso_.Get());
	dxCommon_->EndSceneDepthRead();
}

void SceneEnvironment::DrawSplashes() {
	const bool anyActive = std::any_of(std::begin(data_->splashPosition), std::end(data_->splashPosition),
		[](const Vector4& s) { return s.w < kSplashLife; });
	if (!anyActive) { return; }
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetPipelineState(splashPso_.Get());
	commandList->DrawInstanced(6, kSplashParticles * EnvironmentData::kMaxSplashes, 0, 0);
}

void SceneEnvironment::AddRipple(const Vector3& position, float strength) {
	if (!data_) { return; }
	data_->ripples[nextRipple_] = { position.x, position.z, 0.0f, strength };
	nextRipple_ = (nextRipple_ + 1) % EnvironmentData::kMaxRipples;
}

void SceneEnvironment::AddSplash(const Vector3& position, const Vector3& velocity, float strength) {
	if (!data_) { return; }
	data_->splashPosition[nextSplash_] = { position.x, position.y, position.z, 0.0f };
	data_->splashParam[nextSplash_] = { velocity.x, velocity.z, strength, std::fmod(data_->time * 7.31f, 97.0f) };
	nextSplash_ = (nextSplash_ + 1) % EnvironmentData::kMaxSplashes;
}

void SceneEnvironment::ClearWaterEffects() {
	if (!data_) { return; }
	for (auto& ripple : data_->ripples) { ripple = { 0.0f, 0.0f, kInactiveAge, 0.0f }; }
	for (auto& splash : data_->splashPosition) { splash = { 0.0f, 0.0f, 0.0f, kInactiveAge }; }
}

void SceneEnvironment::DrawImGui() {
#ifdef USE_IMGUI
	if (!data_) { return; }
	ImGui::Text("Environment (Shadow / Fog / Sky)");
	ImGui::Separator();
	bool enabled = data_->enabled > 0.5f;
	if (ImGui::Checkbox("Enable Environment", &enabled)) { SetEnabled(enabled); }
	ImGui::SliderFloat("Shadow Strength", &data_->shadowStrength, 0.0f, 1.0f);
	ImGui::ColorEdit3("Ambient Sky", &data_->ambientSky.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Ambient Ground", &data_->ambientGround.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Haze Color", &data_->hazeColor.x, ImGuiColorEditFlags_Float);
	ImGui::SliderFloat("Fog Density", &data_->fogDensity, 0.0f, 0.1f, "%.4f");
	ImGui::SliderFloat("Fog Height Falloff", &data_->fogHeightFalloff, 0.0f, 0.2f, "%.4f");
	ImGui::SliderFloat("Light Shafts", &data_->shaftIntensity, 0.0f, 5.0f);
	ImGui::ColorEdit3("Sky Zenith", &data_->skyZenith.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Sky Horizon", &data_->skyHorizon.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Forest Color", &data_->forestColor.x, ImGuiColorEditFlags_Float);
#endif
}
