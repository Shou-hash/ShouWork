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

	// 砂漠の広がり方。宮殿の端まで覆い終わる半径で止める
	constexpr float kDesertSpreadSpeed = 15.0f;
	constexpr float kForestReturnSpeed = 18.0f;
	constexpr float kDesertMaxRadius = 90.0f;
	constexpr float kShadowNormalBias = 0.06f;

	constexpr EnvironmentColors kDesertColors = {
		{ 0.34f, 0.27f, 0.22f }, // ambientSky
		{ 0.17f, 0.11f, 0.07f }, // ambientGround
		{ 0.34f, 0.195f, 0.105f }, // hazeColor
		{ 0.56f, 0.50f, 0.46f }, // skyZenith
		{ 0.74f, 0.44f, 0.24f }, // skyHorizon
		{ 0.36f, 0.20f, 0.10f }, // forestColor（砂丘の色）
		0.011f, 0.011f, 0.70f
	};

	float Mix(float a, float b, float t) { return a + (b - a) * t; }
	Vector3 Mix(const Vector3& a, const Vector3& b, float t) {
		return { Mix(a.x, b.x, t), Mix(a.y, b.y, t), Mix(a.z, b.z, t) };
	}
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
	forestColors_ = {
		{ 0.21f, 0.265f, 0.33f },   // ambientSky
		{ 0.075f, 0.090f, 0.080f }, // ambientGround
		{ 0.15f, 0.21f, 0.29f },    // hazeColor
		{ 0.62f, 0.72f, 0.80f },    // skyZenith
		{ 0.30f, 0.39f, 0.46f },    // skyHorizon
		{ 0.035f, 0.060f, 0.058f }, // forestColor
		0.010f, 0.012f, 0.85f
	};
	UpdateColors();
	data_->shadowTexelSize = 1.0f / static_cast<float>(kShadowMapSize);
	SetWorldScale(worldScale_);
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

void SceneEnvironment::SetWorldScale(float scale) {
	worldScale_ = std::max(scale, 0.05f);
	if (!data_) { return; }
	data_->worldScale = worldScale_;
	data_->shadowNormalBias = kShadowNormalBias * worldScale_;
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
	UpdateBossEffects(dt);
	UpdateColors();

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

void SceneEnvironment::StartDesert(const Vector3& center) {
	if (!data_) { return; }
	data_->desertCenter = center;
	data_->desertRadius = std::max(data_->desertRadius, 0.01f);
	data_->forestRadius = 0.0f;
}

void SceneEnvironment::RestoreForest(const Vector3& center) {
	if (!data_ || !IsDesert()) { return; }
	data_->forestCenter = center;
	data_->forestRadius = 0.01f;
}

bool SceneEnvironment::IsDesertAt(const Vector3& position) const {
	if (!data_) { return false; }
	auto isInside = [&](const Vector3& center, float radius) {
		const float dx = position.x - center.x, dz = position.z - center.z;
		return radius > 0.0f && dx * dx + dz * dz < radius * radius;
		};
	return isInside(data_->desertCenter, data_->desertRadius) && !isInside(data_->forestCenter, data_->forestRadius);
}

void SceneEnvironment::StartSandstorm(const Vector3& center, float duration) {
	SetStormCenter(center);
	stormTimeLeft_ = duration;
}

void SceneEnvironment::SetStormCenter(const Vector3& center) {
	if (data_) { data_->stormCenter = center; }
}

void SceneEnvironment::SetWhirlpool(const Vector3& center, float radius, float strength) {
	if (data_) { data_->whirlpool = { center.x, center.z, radius, strength }; }
}

void SceneEnvironment::SetWaterContact(uint32_t index, const Vector3& center, float radius, float strength) {
	if (!data_ || index >= EnvironmentData::kMaxWaterContacts) { return; }
	data_->waterContacts[index] = { center.x, center.z, radius, strength };
}

void SceneEnvironment::AddShockwave(const Vector3& center, float strength, float speed, float maxRadius, float width) {
	if (shockwaves_.size() >= EnvironmentData::kMaxShockwaves) { shockwaves_.erase(shockwaves_.begin()); }
	shockwaves_.push_back({ center, strength, speed, maxRadius, width, 0.0f, false });
}

void SceneEnvironment::SetBossFrozen(bool isFrozen) {
	if (isFrozen == isBossFrozen_) { return; }
	isBossFrozen_ = isFrozen;
	for (auto& shockwave : shockwaves_) { shockwave.isFrozen = isFrozen; }
}

void SceneEnvironment::StartLifeWave(const Vector3& center, float speed, float maxRadius) {
	if (!data_) { return; }
	data_->lifeCenter = center;
	data_->lifeRadius = 0.01f;
	data_->lifeWidth = 1.6f * worldScale_;
	lifeSpeed_ = speed;
	lifeMaxRadius_ = maxRadius;
	lifeAfterglow_ = 1.0f;
}

void SceneEnvironment::SetWake(const Vector3& start, const Vector3& end, float strength, float width) {
	if (!data_) { return; }
	data_->wakeSegment = { start.x, start.z, end.x, end.z };
	data_->wakeWidth = width;
	wakeTarget_ = strength;
}

void SceneEnvironment::AddLight(const Vector3& position, float range, const Vector3& color, float duration) {
	lights_.push_back({ position, range, color, duration, duration });
}

void SceneEnvironment::ClearBossEffects() {
	shockwaves_.clear();
	lights_.clear();
	stormTimeLeft_ = 0.0f;
	darknessTarget_ = 0.0f;
	lifeAfterglow_ = 0.0f;
	wakeTarget_ = 0.0f;
	if (!data_) { return; }
	data_->desertRadius = 0.0f;
	data_->forestRadius = 0.0f;
	data_->desertAmount = 0.0f;
	data_->stormStrength = 0.0f;
	data_->darkness = 0.0f;
	data_->whirlpool = { 0.0f, 0.0f, 0.0f, 0.0f };
	for (auto& contact : data_->waterContacts) { contact = { 0.0f, 0.0f, 0.0f, 0.0f }; }
	for (auto& light : data_->effectLightPosition) { light = { 0.0f, 0.0f, 0.0f, 0.0f }; }
	for (auto& shockwave : data_->shockwaveParam) { shockwave = { 0.0f, 1.0f, 0.0f, 0.0f }; }
	isStaticShadowDirty_ = true;
}

void SceneEnvironment::UpdateBossEffects(float dt) {
	const float desertMaxRadius = kDesertMaxRadius * worldScale_;
	// 砂漠と森の境目を広げる。葉の影も変わるので、動いている間は影を描き直す
	if (data_->forestRadius > 0.0f) {
		data_->forestRadius += kForestReturnSpeed * worldScale_ * dt;
		isStaticShadowDirty_ = true;
		if (data_->forestRadius >= desertMaxRadius) {
			data_->desertRadius = 0.0f;
			data_->forestRadius = 0.0f;
		}
	}
	else if (data_->desertRadius > 0.0f && data_->desertRadius < desertMaxRadius) {
		data_->desertRadius = std::min(data_->desertRadius + kDesertSpreadSpeed * worldScale_ * dt, desertMaxRadius);
		isStaticShadowDirty_ = true;
	}
	const float spread = std::clamp(data_->desertRadius / (45.0f * worldScale_), 0.0f, 1.0f);
	const float restored = std::clamp(data_->forestRadius / (45.0f * worldScale_), 0.0f, 1.0f);
	data_->desertAmount = spread * (1.0f - restored);

	if (!isBossFrozen_) { stormTimeLeft_ = std::max(stormTimeLeft_ - dt, 0.0f); }
	const float stormTarget = (stormTimeLeft_ > 0.0f) ? 1.0f : 0.0f;
	data_->stormStrength = Mix(data_->stormStrength, stormTarget, 1.0f - std::exp(-1.3f * dt));
	if (stormTarget == 0.0f && data_->stormStrength < 0.01f) { data_->stormStrength = 0.0f; }
	data_->darkness = Mix(data_->darkness, darknessTarget_, 1.0f - std::exp(-2.2f * dt));

	if (lifeAfterglow_ > 0.0f) {
		data_->lifeRadius = std::min(data_->lifeRadius + lifeSpeed_ * dt, lifeMaxRadius_);
		if (data_->lifeRadius >= lifeMaxRadius_) { lifeAfterglow_ = std::max(lifeAfterglow_ - dt / 2.5f, 0.0f); }
	}
	data_->lifeStrength = lifeAfterglow_;
	data_->wakeStrength = Mix(data_->wakeStrength, wakeTarget_, 1.0f - std::exp(-(wakeTarget_ > 0.0f ? 20.0f : 1.8f) * dt));
	if (wakeTarget_ <= 0.0f && data_->wakeStrength < 0.01f) { data_->wakeStrength = 0.0f; }

	for (auto& shockwave : shockwaves_) {
		if (!shockwave.isFrozen) { shockwave.radius += shockwave.speed * dt; }
	}
	std::erase_if(shockwaves_, [](const Shockwave& s) { return s.radius >= s.maxRadius; });
	for (uint32_t i = 0; i < EnvironmentData::kMaxShockwaves; ++i) {
		if (i >= shockwaves_.size()) {
			data_->shockwaveParam[i] = { 0.0f, 1.0f, 0.0f, 0.0f };
			continue;
		}
		const Shockwave& s = shockwaves_[i];
		const float fade = 1.0f - s.radius / s.maxRadius;
		data_->shockwaves[i] = { s.center.x, s.center.y, s.center.z, s.radius };
		data_->shockwaveParam[i] = { s.strength * std::sqrt(fade), s.width, 0.0f, 0.0f };
	}

	for (uint32_t i = 0; i < EnvironmentData::kMaxEffectLights; ++i) {
		if (i >= lights_.size()) {
			data_->effectLightPosition[i] = { 0.0f, 0.0f, 0.0f, 0.0f };
			continue;
		}
		const EffectLight& light = lights_[i];
		const float fade = (light.duration > 0.0f) ? light.timeLeft / light.duration : 1.0f;
		data_->effectLightPosition[i] = { light.position.x, light.position.y, light.position.z, light.range };
		data_->effectLightColor[i] = { light.color.x * fade, light.color.y * fade, light.color.z * fade, 0.0f };
	}
	for (auto& light : lights_) { light.timeLeft -= dt; }
	std::erase_if(lights_, [](const EffectLight& light) { return light.timeLeft <= 0.0f; });
}

void SceneEnvironment::UpdateColors() {
	const EnvironmentColors& a = forestColors_;
	const EnvironmentColors& b = kDesertColors;
	const float t = data_->desertAmount;
	// ボスの力が満ちている間は、赤黒い闇へ沈める
	const float dark = data_->darkness;
	auto shade = [dark](const Vector3& color, float keep) {
		return Vector3{
			color.x * Mix(1.0f, keep * 1.25f, dark),
			color.y * Mix(1.0f, keep * 0.80f, dark),
			color.z * Mix(1.0f, keep * 1.10f, dark) };
		};
	data_->ambientSky = shade(Mix(a.ambientSky, b.ambientSky, t), 0.24f);
	data_->ambientGround = shade(Mix(a.ambientGround, b.ambientGround, t), 0.28f);
	data_->hazeColor = shade(Mix(a.hazeColor, b.hazeColor, t), 0.14f);
	data_->skyZenith = shade(Mix(a.skyZenith, b.skyZenith, t), 0.06f);
	data_->skyHorizon = shade(Mix(a.skyHorizon, b.skyHorizon, t), 0.12f);
	data_->forestColor = shade(Mix(a.forestColor, b.forestColor, t), 0.25f);
	data_->sunColor = shade({
		data_->sunColor.x * Mix(1.0f, 1.10f, t),
		data_->sunColor.y * Mix(1.0f, 0.93f, t),
		data_->sunColor.z * Mix(1.0f, 0.72f, t) }, 0.13f);
	// 砂嵐の中では日差しが弱まる
	const float sunKeep = 1.0f - 0.55f * data_->stormStrength;
	data_->sunColor = { data_->sunColor.x * sunKeep, data_->sunColor.y * sunKeep, data_->sunColor.z * sunKeep };
	// 宮殿が大きいほど遠くまで見通すので、同じ場所が同じ霞み方になるよう薄くする
	data_->fogDensity = Mix(a.fogDensity, b.fogDensity, t) / worldScale_;
	data_->fogHeightFalloff = Mix(a.fogHeightFalloff, b.fogHeightFalloff, t) / worldScale_;
	data_->shaftIntensity = Mix(a.shaftIntensity, b.shaftIntensity, t);
	if (data_->stormStrength > 0.0f) {
		data_->hazeColor = Mix(data_->hazeColor, { 0.30f, 0.175f, 0.09f }, data_->stormStrength * 0.8f);
	}
}

void SceneEnvironment::DrawImGui() {
#ifdef USE_IMGUI
	if (!data_) { return; }
	ImGui::Text("Environment (Shadow / Fog / Sky)");
	ImGui::Separator();
	bool enabled = data_->enabled > 0.5f;
	if (ImGui::Checkbox("Enable Environment", &enabled)) { SetEnabled(enabled); }
	ImGui::SliderFloat("Shadow Strength", &data_->shadowStrength, 0.0f, 1.0f);
	ImGui::ColorEdit3("Ambient Sky", &forestColors_.ambientSky.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Ambient Ground", &forestColors_.ambientGround.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Haze Color", &forestColors_.hazeColor.x, ImGuiColorEditFlags_Float);
	ImGui::SliderFloat("Fog Density", &forestColors_.fogDensity, 0.0f, 0.1f, "%.4f");
	ImGui::SliderFloat("Fog Height Falloff", &forestColors_.fogHeightFalloff, 0.0f, 0.2f, "%.4f");
	ImGui::SliderFloat("Light Shafts", &forestColors_.shaftIntensity, 0.0f, 5.0f);
	ImGui::ColorEdit3("Sky Zenith", &forestColors_.skyZenith.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Sky Horizon", &forestColors_.skyHorizon.x, ImGuiColorEditFlags_Float);
	ImGui::ColorEdit3("Forest Color", &forestColors_.forestColor.x, ImGuiColorEditFlags_Float);
#endif
}
