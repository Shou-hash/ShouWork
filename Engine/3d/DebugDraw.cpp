#define NOMINMAX
#include "Engine/3d/DebugDraw.h"
#include "Engine/Base/DirectXCommon.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <numbers>

DebugDraw* DebugDraw::GetInstance() {
	static DebugDraw instance;
	return &instance;
}

void DebugDraw::Initialize(
	DirectXCommon* dxCommon,
	IDxcUtils* dxcUtils,
	IDxcCompiler3* dxcCompiler,
	IDxcIncludeHandler* dxcIncludeHandler)
{
	assert(dxCommon && dxcUtils && dxcCompiler && dxcIncludeHandler);
	dxCommon_ = dxCommon;
	vertices_.reserve(4096);

	CreateRootSignature();
	CreatePipeline(dxcUtils, dxcCompiler, dxcIncludeHandler);
	CreateBuffers();

	initialized_ = true;
}

void DebugDraw::Finalize() {
	vertices_.clear();
	mappedVertices_ = nullptr;
	mappedViewProj_ = nullptr;
	vertexResource_.Reset();
	viewProjResource_.Reset();
	pso_.Reset();
	rootSignature_.Reset();
	dxCommon_ = nullptr;
	initialized_ = false;
}

void DebugDraw::Clear() {
	vertices_.clear();
}

void DebugDraw::CreateRootSignature() {
	D3D12_ROOT_PARAMETER param{};
	param.ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	param.ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	param.Descriptor.ShaderRegister = 0;

	D3D12_ROOT_SIGNATURE_DESC desc{};
	desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
	desc.pParameters = &param;
	desc.NumParameters = 1;

	Microsoft::WRL::ComPtr<ID3DBlob> sigBlob;
	Microsoft::WRL::ComPtr<ID3DBlob> errBlob;
	HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &sigBlob, &errBlob);
	assert(SUCCEEDED(hr));

	hr = dxCommon_->GetDevice()->CreateRootSignature(
		0, sigBlob->GetBufferPointer(), sigBlob->GetBufferSize(), IID_PPV_ARGS(&rootSignature_));
	assert(SUCCEEDED(hr));
}

void DebugDraw::CreatePipeline(
	IDxcUtils* dxcUtils, IDxcCompiler3* dxcCompiler, IDxcIncludeHandler* dxcIncludeHandler)
{
	auto vsBlob = CompileShader(L"Engine/Shaders/DebugLine.VS.hlsl", L"vs_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);
	auto psBlob = CompileShader(L"Engine/Shaders/DebugLine.PS.hlsl", L"ps_6_0", dxcUtils, dxcCompiler, dxcIncludeHandler);

	D3D12_INPUT_ELEMENT_DESC inputElements[2]{};
	inputElements[0].SemanticName = "POSITION";
	inputElements[0].SemanticIndex = 0;
	inputElements[0].Format = DXGI_FORMAT_R32G32B32_FLOAT;
	inputElements[0].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;

	inputElements[1].SemanticName = "COLOR";
	inputElements[1].SemanticIndex = 0;
	inputElements[1].Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
	inputElements[1].AlignedByteOffset = D3D12_APPEND_ALIGNED_ELEMENT;

	D3D12_GRAPHICS_PIPELINE_STATE_DESC psoDesc{};
	psoDesc.pRootSignature = rootSignature_.Get();
	psoDesc.VS = { vsBlob->GetBufferPointer(), vsBlob->GetBufferSize() };
	psoDesc.PS = { psBlob->GetBufferPointer(), psBlob->GetBufferSize() };
	psoDesc.InputLayout = { inputElements, _countof(inputElements) };

	D3D12_BLEND_DESC blend{};
	blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
	blend.RenderTarget[0].BlendEnable = TRUE;
	blend.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
	blend.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
	blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
	blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
	blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO;
	blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
	psoDesc.BlendState = blend;

	D3D12_RASTERIZER_DESC raster{};
	raster.CullMode = D3D12_CULL_MODE_NONE;
	raster.FillMode = D3D12_FILL_MODE_SOLID;
	psoDesc.RasterizerState = raster;

	D3D12_DEPTH_STENCIL_DESC depth{};
	depth.DepthEnable = TRUE;
	depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
	depth.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	depth.StencilEnable = FALSE;
	psoDesc.DepthStencilState = depth;

	psoDesc.NumRenderTargets = 1;
	psoDesc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
	psoDesc.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	psoDesc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
	psoDesc.SampleDesc.Count = 1;
	psoDesc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;

	HRESULT hr = dxCommon_->GetDevice()->CreateGraphicsPipelineState(&psoDesc, IID_PPV_ARGS(&pso_));
	assert(SUCCEEDED(hr));
}

void DebugDraw::CreateBuffers() {
	ID3D12Device* device = dxCommon_->GetDevice();

	vertexResource_ = CreateBufferResource(device, sizeof(LineVertex) * kMaxVertices);
	vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedVertices_));
	vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes = static_cast<UINT>(sizeof(LineVertex) * kMaxVertices);
	vertexBufferView_.StrideInBytes = sizeof(LineVertex);

	constexpr size_t kCbSize = (sizeof(Matrix4x4) + 255) & ~size_t(255);
	viewProjResource_ = CreateBufferResource(device, kCbSize);
	viewProjResource_->Map(0, nullptr, reinterpret_cast<void**>(&mappedViewProj_));
	*mappedViewProj_ = MakeIdentity4x4();
}

void DebugDraw::DrawLine(const Vector3& start, const Vector3& end, const Vector4& color) {
	if (!enabled_ || vertices_.size() + 2 > kMaxVertices) {
		return;
	}
	vertices_.push_back({ start, color });
	vertices_.push_back({ end, color });
}

void DebugDraw::DrawGrid(float halfExtent, float step, const Vector4& color) {
	if (!enabled_ || step <= 0.0f || halfExtent <= 0.0f) {
		return;
	}
	int count = static_cast<int>(std::floor(halfExtent / step));
	const Vector4 centerLineColor = { 0.55f, 0.55f, 0.55f, color.w };

	for (int i = -count; i <= count; ++i) {
		float pos = static_cast<float>(i) * step;
		const Vector4& col = (i == 0) ? centerLineColor : color;
		DrawLine({ pos, 0.0f, -halfExtent }, { pos, 0.0f, halfExtent }, col);
		DrawLine({ -halfExtent, 0.0f, pos }, { halfExtent, 0.0f, pos }, col);
	}
}

void DebugDraw::DrawAxis(const Vector3& origin, float length) {
	DrawLine(origin, { origin.x + length, origin.y, origin.z }, { 1.0f, 0.2f, 0.2f, 1.0f }); // X: Red
	DrawLine(origin, { origin.x, origin.y + length, origin.z }, { 0.2f, 1.0f, 0.2f, 1.0f }); // Y: Green
	DrawLine(origin, { origin.x, origin.y, origin.z + length }, { 0.2f, 0.5f, 1.0f, 1.0f }); // Z: Blue
}

void DebugDraw::DrawBox(const Vector3& min, const Vector3& max, const Vector4& color) {
	Vector3 v[8] = {
		{ min.x, min.y, min.z },
		{ max.x, min.y, min.z },
		{ max.x, max.y, min.z },
		{ min.x, max.y, min.z },
		{ min.x, min.y, max.z },
		{ max.x, min.y, max.z },
		{ max.x, max.y, max.z },
		{ min.x, max.y, max.z },
	};
	// 手前面
	DrawLine(v[0], v[1], color); DrawLine(v[1], v[2], color);
	DrawLine(v[2], v[3], color); DrawLine(v[3], v[0], color);
	// 奥面
	DrawLine(v[4], v[5], color); DrawLine(v[5], v[6], color);
	DrawLine(v[6], v[7], color); DrawLine(v[7], v[4], color);
	// 柱
	DrawLine(v[0], v[4], color); DrawLine(v[1], v[5], color);
	DrawLine(v[2], v[6], color); DrawLine(v[3], v[7], color);
}

void DebugDraw::DrawAABB(const Collision::AABB& aabb, const Vector4& color) {
	DrawBox(aabb.min, aabb.max, color);
}

void DebugDraw::DrawSphere(const Vector3& center, float radius, const Vector4& color, uint32_t segments) {
	if (!enabled_ || radius <= 0.0f || segments < 4) {
		return;
	}
	const float step = (2.0f * std::numbers::pi_v<float>) / static_cast<float>(segments);
	for (uint32_t i = 0; i < segments; ++i) {
		float a0 = step * static_cast<float>(i);
		float a1 = step * static_cast<float>(i + 1);
		float c0 = std::cos(a0) * radius;
		float s0 = std::sin(a0) * radius;
		float c1 = std::cos(a1) * radius;
		float s1 = std::sin(a1) * radius;

		// XZ 平面
		DrawLine({ center.x + c0, center.y, center.z + s0 }, { center.x + c1, center.y, center.z + s1 }, color);
		// XY 平面
		DrawLine({ center.x + c0, center.y + s0, center.z }, { center.x + c1, center.y + s1, center.z }, color);
		// YZ 平面
		DrawLine({ center.x, center.y + c0, center.z + s0 }, { center.x, center.y + c1, center.z + s1 }, color);
	}
}

void DebugDraw::DrawRay(const Vector3& origin, const Vector3& direction, float length, const Vector4& color) {
	Vector3 end = {
		origin.x + direction.x * length,
		origin.y + direction.y * length,
		origin.z + direction.z * length
	};
	DrawLine(origin, end, color);
}

void DebugDraw::Render(
	ID3D12GraphicsCommandList* commandList,
	const Matrix4x4& viewMatrix,
	const Matrix4x4& projectionMatrix,
	ID3D12RootSignature* restoreRootSignature)
{
	if (!initialized_ || !enabled_ || !commandList || vertices_.empty()) {
		vertices_.clear();
		return;
	}

	const uint32_t vertexCount = static_cast<uint32_t>(std::min<size_t>(vertices_.size(), kMaxVertices));
	std::memcpy(mappedVertices_, vertices_.data(), sizeof(LineVertex) * vertexCount);
	*mappedViewProj_ = Multiply(viewMatrix, projectionMatrix);

	commandList->SetGraphicsRootSignature(rootSignature_.Get());
	commandList->SetPipelineState(pso_.Get());
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
	commandList->SetGraphicsRootConstantBufferView(0, viewProjResource_->GetGPUVirtualAddress());
	commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
	commandList->DrawInstanced(vertexCount, 1, 0, 0);

	if (restoreRootSignature) {
		commandList->SetGraphicsRootSignature(restoreRootSignature);
	}

	vertices_.clear();
}