#pragma once
#include "Engine/Base/Common.h"
#include "Engine/Math/Collision.h"
#include <d3d12.h>
#include <dxcapi.h>
#include <wrl.h>
#include <vector>
#include <cstdint>

class DirectXCommon;

class DebugDraw {
public:
	static DebugDraw* GetInstance();

	void Initialize(
		DirectXCommon* dxCommon,
		IDxcUtils* dxcUtils,
		IDxcCompiler3* dxcCompiler,
		IDxcIncludeHandler* dxcIncludeHandler);

	void Finalize();

	// 毎フレーム開始時（Framework::Update先頭など）で前フレームのラインをクリア
	void Clear();

	// 描画キューへ登録（Update/Drawどちらからでも呼び出し可能）
	void DrawLine(const Vector3& start, const Vector3& end, const Vector4& color = { 1.0f, 1.0f, 1.0f, 1.0f });
	void DrawGrid(float halfExtent = 10.0f, float step = 1.0f, const Vector4& color = { 0.35f, 0.35f, 0.35f, 0.85f });
	void DrawAxis(const Vector3& origin = { 0.0f, 0.0f, 0.0f }, float length = 2.0f);
	void DrawBox(const Vector3& min, const Vector3& max, const Vector4& color = { 0.2f, 1.0f, 0.4f, 1.0f });
	void DrawAABB(const Collision::AABB& aabb, const Vector4& color = { 0.2f, 1.0f, 0.4f, 1.0f });
	void DrawSphere(const Vector3& center, float radius, const Vector4& color = { 0.2f, 0.9f, 1.0f, 1.0f }, uint32_t segments = 20);
	void DrawRay(const Vector3& origin, const Vector3& direction, float length, const Vector4& color = { 1.0f, 0.85f, 0.1f, 1.0f });

	// 登録済みラインを一括描画（restoreRootSignature を渡すと描画後に自動で戻す）
	void Render(
		ID3D12GraphicsCommandList* commandList,
		const Matrix4x4& viewMatrix,
		const Matrix4x4& projectionMatrix,
		ID3D12RootSignature* restoreRootSignature = nullptr);

	void SetEnabled(bool enabled) { enabled_ = enabled; }
	bool IsEnabled() const { return enabled_; }

private:
	struct LineVertex {
		Vector3 position;
		Vector4 color;
	};

	DebugDraw() = default;
	~DebugDraw() = default;
	DebugDraw(const DebugDraw&) = delete;
	DebugDraw& operator=(const DebugDraw&) = delete;

	void CreateRootSignature();
	void CreatePipeline(IDxcUtils* dxcUtils, IDxcCompiler3* dxcCompiler, IDxcIncludeHandler* dxcIncludeHandler);
	void CreateBuffers();

private:
	static constexpr uint32_t kMaxLines = 16384;
	static constexpr uint32_t kMaxVertices = kMaxLines * 2;

	DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12RootSignature> rootSignature_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pso_;

	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
	LineVertex* mappedVertices_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> viewProjResource_;
	Matrix4x4* mappedViewProj_ = nullptr;

	std::vector<LineVertex> vertices_;
	bool enabled_ = true;
	bool initialized_ = false;
};