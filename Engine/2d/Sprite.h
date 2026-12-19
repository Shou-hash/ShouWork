#pragma once
#include "Engine/Base/Common.h"

class Sprite {
public:
	// 全 Sprite 共通リソースの初期化・解放（rootSignature はエンジン共通のものを渡す）
	static void StaticInitialize(ID3D12Device* device, ID3D12RootSignature* rootSignature);
	static void StaticFinalize();

	// 連続描画用の前処理（省略しても Draw() 単体で描画可能）
	static void PreDraw(ID3D12GraphicsCommandList* commandList);

	// 生成ヘルパー
	static std::unique_ptr<Sprite> Create(
		D3D12_GPU_DESCRIPTOR_HANDLE textureHandle,
		const Vector2& position = { 0.0f, 0.0f },
		const Vector2& size = { 100.0f, 100.0f });

	static std::unique_ptr<Sprite> Create(
		const std::string& textureFilePath,
		const Vector2& position = { 0.0f, 0.0f },
		const Vector2& size = { 100.0f, 100.0f });

public:
	Sprite() = default;
	~Sprite() = default;

	void Initialize(
		D3D12_GPU_DESCRIPTOR_HANDLE textureHandle,
		const Vector2& position = { 0.0f, 0.0f },
		const Vector2& size = { 100.0f, 100.0f });

	void Initialize(
		const std::string& textureFilePath,
		const Vector2& position = { 0.0f, 0.0f },
		const Vector2& size = { 100.0f, 100.0f });

	void Update();
	void Draw(ID3D12GraphicsCommandList* commandList);

	// Transform / 表示設定
	const Vector2& GetPosition() const { return position_; }
	void SetPosition(const Vector2& position) { position_ = position; isDirty_ = true; }

	float GetDepth() const { return depth_; }
	void SetDepth(float depth) { depth_ = depth; isDirty_ = true; }

	float GetRotation() const { return rotation_; }
	void SetRotation(float rotationRad) { rotation_ = rotationRad; isDirty_ = true; }

	const Vector2& GetSize() const { return size_; }
	void SetSize(const Vector2& size) { size_ = size; isDirty_ = true; }

	const Vector2& GetAnchorPoint() const { return anchorPoint_; }
	void SetAnchorPoint(const Vector2& anchorPoint) { anchorPoint_ = anchorPoint; isDirty_ = true; }

	bool IsFlipX() const { return isFlipX_; }
	void SetFlipX(bool flipX) { isFlipX_ = flipX; isDirty_ = true; }

	bool IsFlipY() const { return isFlipY_; }
	void SetFlipY(bool flipY) { isFlipY_ = flipY; isDirty_ = true; }

	// Material / Blend 設定
	const Vector4& GetColor() const { return color_; }
	void SetColor(const Vector4& color) { color_ = color; isDirty_ = true; }

	int32_t GetEnableLighting() const { return enableLighting_; }
	void SetEnableLighting(int32_t mode) { enableLighting_ = mode; isDirty_ = true; }

	BlendMode GetBlendMode() const { return blendMode_; }
	void SetBlendMode(BlendMode blendMode) { blendMode_ = blendMode; }

	bool IsVisible() const { return isVisible_; }
	void SetVisible(bool visible) { isVisible_ = visible; }

	// Texture / UV 設定
	D3D12_GPU_DESCRIPTOR_HANDLE GetTextureHandle() const { return textureHandle_; }
	void SetTextureHandle(D3D12_GPU_DESCRIPTOR_HANDLE handle) { textureHandle_ = handle; }
	void SetTexture(const std::string& filePath);

	void SetTextureRect(const Vector2& leftTop, const Vector2& cutSize, const Vector2& textureFullSize);
	void ResetTextureRect();

	void SetUVTransform(const Vector2& scale, float rotateRad, const Vector2& translate);

private:
	inline static ID3D12Device* sDevice_ = nullptr;
	inline static ID3D12RootSignature* sRootSignature_ = nullptr;
	inline static Microsoft::WRL::ComPtr<ID3D12Resource> sDefaultLightResource_;
	inline static Microsoft::WRL::ComPtr<ID3D12Resource> sDefaultSkinningResource_;

	// 頂点バッファ（4隅の2三角形 = 6頂点）
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource_;
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView_{};
	VertexData* vertexData_ = nullptr;

	// 定数バッファ
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource_;
	Material* materialData_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource_;
	TransformationMatrix* wvpData_ = nullptr;

	// 描画パラメータ
	D3D12_GPU_DESCRIPTOR_HANDLE textureHandle_{};
	Vector2 position_ = { 0.0f, 0.0f };
	float depth_ = 0.0f;
	float rotation_ = 0.0f;
	Vector2 size_ = { 100.0f, 100.0f };
	Vector2 anchorPoint_ = { 0.0f, 0.0f };
	bool isFlipX_ = false;
	bool isFlipY_ = false;

	Vector4 color_ = { 1.0f, 1.0f, 1.0f, 1.0f };
	int32_t enableLighting_ = 0;
	BlendMode blendMode_ = kBlendModeNormal;
	bool isVisible_ = true;

	// UV切り抜き & UV変換
	bool useTextureRect_ = false;
	Vector2 textureLeftTop_ = { 0.0f, 0.0f };
	Vector2 textureCutSize_ = { 100.0f, 100.0f };
	Vector2 textureSize_ = { 512.0f, 512.0f };
	Vector3 uvScale_ = { 1.0f, 1.0f, 1.0f };
	Vector3 uvRotate_ = { 0.0f, 0.0f, 0.0f };
	Vector3 uvTranslate_ = { 0.0f, 0.0f, 0.0f };

	bool isDirty_ = true;
};