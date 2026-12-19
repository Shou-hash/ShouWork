#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Engine/2d/Sprite.h"
#include <algorithm>
#include <cstring>

void Sprite::StaticInitialize(ID3D12Device* device, ID3D12RootSignature* rootSignature) {
	assert(device != nullptr);
	sDevice_ = device;
	sRootSignature_ = rootSignature;

	// 既存 RootSignature の slot 1 用ダミー平行光源
	sDefaultLightResource_ = CreateBufferResource(device, sizeof(DirectionalLight));
	DirectionalLight* lightData = nullptr;
	sDefaultLightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData));
	if (lightData) {
		lightData->color = { 1.0f, 1.0f, 1.0f, 1.0f };
		lightData->direction = { 0.0f, -1.0f, 0.0f };
		lightData->intensity = 1.0f;
	}

	// 既存 RootSignature の slot 7 用ダミー SkinningBuffer (useSkinning = 0)
	sDefaultSkinningResource_ = CreateBufferResource(device, kSkinningBufferSize);
	SkinningBuffer* skinningData = nullptr;
	sDefaultSkinningResource_->Map(0, nullptr, reinterpret_cast<void**>(&skinningData));
	if (skinningData) {
		std::memset(skinningData, 0, sizeof(SkinningBuffer));
		Matrix4x4 id = MakeIdentity4x4();
		for (uint32_t i = 0; i < kMaxBones; ++i) {
			skinningData->bones[i].skeletonSpaceMatrix = id;
			skinningData->bones[i].skeletonSpaceInverseTransposeMatrix = id;
		}
	}
}

void Sprite::StaticFinalize() {
	sDefaultSkinningResource_.Reset();
	sDefaultLightResource_.Reset();
	sRootSignature_ = nullptr;
	sDevice_ = nullptr;
}

void Sprite::PreDraw(ID3D12GraphicsCommandList* commandList) {
	if (!commandList) {
		return;
	}
	if (sRootSignature_) {
		commandList->SetGraphicsRootSignature(sRootSignature_);
	}
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

std::unique_ptr<Sprite> Sprite::Create(
	D3D12_GPU_DESCRIPTOR_HANDLE textureHandle,
	const Vector2& position,
	const Vector2& size) {
	auto sprite = std::make_unique<Sprite>();
	sprite->Initialize(textureHandle, position, size);
	return sprite;
}

std::unique_ptr<Sprite> Sprite::Create(
	const std::string& textureFilePath,
	const Vector2& position,
	const Vector2& size) {
	auto sprite = std::make_unique<Sprite>();
	sprite->Initialize(textureFilePath, position, size);
	return sprite;
}

void Sprite::Initialize(
	D3D12_GPU_DESCRIPTOR_HANDLE textureHandle,
	const Vector2& position,
	const Vector2& size) {
	assert(sDevice_ != nullptr && "Call Sprite::StaticInitialize() before Sprite::Initialize().");

	textureHandle_ = textureHandle;
	position_ = position;
	size_ = size;

	// 頂点バッファ作成（非インデックス 6頂点）
	constexpr UINT kVertexCount = 6;
	vertexResource_ = CreateBufferResource(sDevice_, sizeof(VertexData) * kVertexCount);
	vertexBufferView_.BufferLocation = vertexResource_->GetGPUVirtualAddress();
	vertexBufferView_.SizeInBytes = sizeof(VertexData) * kVertexCount;
	vertexBufferView_.StrideInBytes = sizeof(VertexData);
	vertexResource_->Map(0, nullptr, reinterpret_cast<void**>(&vertexData_));

	// マテリアル定数バッファ作成
	materialResource_ = CreateBufferResource(sDevice_, sizeof(Material));
	materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
	materialData_->color = color_;
	materialData_->enableLighting = enableLighting_;
	materialData_->uvTransform = MakeIdentity4x4();
	materialData_->shininess = 40.0f;

	// WVP定数バッファ作成
	wvpResource_ = CreateBufferResource(sDevice_, sizeof(TransformationMatrix));
	wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData_));
	wvpData_->WVP = MakeIdentity4x4();
	wvpData_->World = MakeIdentity4x4();
	wvpData_->WorldInverseTranspose = MakeIdentity4x4();

	isDirty_ = true;
	Update();
}

void Sprite::Initialize(
	const std::string& textureFilePath,
	const Vector2& position,
	const Vector2& size) {
	D3D12_GPU_DESCRIPTOR_HANDLE handle = TextureManager::GetInstance()->LoadTextureAndCreateSRV(textureFilePath);
	Initialize(handle, position, size);
}

void Sprite::SetTexture(const std::string& filePath) {
	textureHandle_ = TextureManager::GetInstance()->LoadTextureAndCreateSRV(filePath);
}

void Sprite::SetTextureRect(const Vector2& leftTop, const Vector2& cutSize, const Vector2& textureFullSize) {
	useTextureRect_ = true;
	textureLeftTop_ = leftTop;
	textureCutSize_ = cutSize;
	textureSize_ = textureFullSize;
	isDirty_ = true;
}

void Sprite::ResetTextureRect() {
	useTextureRect_ = false;
	isDirty_ = true;
}

void Sprite::SetUVTransform(const Vector2& scale, float rotateRad, const Vector2& translate) {
	uvScale_ = { scale.x, scale.y, 1.0f };
	uvRotate_ = { 0.0f, 0.0f, rotateRad };
	uvTranslate_ = { translate.x, translate.y, 0.0f };
	isDirty_ = true;
}

void Sprite::Update() {
	if (!isDirty_ || !vertexData_ || !materialData_ || !wvpData_) {
		return;
	}

	// アンカー基準の四隅座標（ピクセル単位）
	const float left = -anchorPoint_.x * size_.x;
	const float right = (1.0f - anchorPoint_.x) * size_.x;
	const float top = -anchorPoint_.y * size_.y;
	const float bottom = (1.0f - anchorPoint_.y) * size_.y;

	// UV計算（左右・上下反転は巻き順を壊さないようUV側を入れ替える）
	float uLeft = 0.0f;
	float uRight = 1.0f;
	float vTop = 0.0f;
	float vBottom = 1.0f;

	if (useTextureRect_ && textureSize_.x > 0.0f && textureSize_.y > 0.0f) {
		uLeft = textureLeftTop_.x / textureSize_.x;
		vTop = textureLeftTop_.y / textureSize_.y;
		uRight = (textureLeftTop_.x + textureCutSize_.x) / textureSize_.x;
		vBottom = (textureLeftTop_.y + textureCutSize_.y) / textureSize_.y;
	}

	if (isFlipX_) {
		std::swap(uLeft, uRight);
	}
	if (isFlipY_) {
		std::swap(vTop, vBottom);
	}

	// 左上原点・時計回り（カリングされない巻き順）
	const Vector3 n = { 0.0f, 0.0f, -1.0f };
	vertexData_[0] = { { left,  top,    0.0f, 1.0f }, uLeft,  vTop,    n }; // LT
	vertexData_[1] = { { right, top,    0.0f, 1.0f }, uRight, vTop,    n }; // RT
	vertexData_[2] = { { left,  bottom, 0.0f, 1.0f }, uLeft,  vBottom, n }; // LB

	vertexData_[3] = { { left,  bottom, 0.0f, 1.0f }, uLeft,  vBottom, n }; // LB
	vertexData_[4] = { { right, top,    0.0f, 1.0f }, uRight, vTop,    n }; // RT
	vertexData_[5] = { { right, bottom, 0.0f, 1.0f }, uRight, vBottom, n }; // RB

	// マテリアル更新
	materialData_->color = color_;
	materialData_->enableLighting = enableLighting_;
	materialData_->uvTransform = MakeUVTransformMatrix(uvScale_, uvRotate_, uvTranslate_);

	// 行列更新（サイズは頂点側へ適用済みなので scale は 1.0f）
	Matrix4x4 worldMatrix = MakeAffineMatrix(
		{ 1.0f, 1.0f, 1.0f },
		{ 0.0f, 0.0f, rotation_ },
		{ position_.x, position_.y, depth_ });

	Matrix4x4 projectionMatrix = MakeOrthographicMatrix(
		0.0f,
		static_cast<float>(WinApp::kWindowWidth),
		0.0f,
		static_cast<float>(WinApp::kWindowHeight),
		0.0f,
		100.0f);

	wvpData_->WVP = Multiply(worldMatrix, projectionMatrix);
	wvpData_->World = worldMatrix;
	wvpData_->WorldInverseTranspose = MakeRotateZMatrix(rotation_);

	isDirty_ = false;
}

void Sprite::Draw(ID3D12GraphicsCommandList* commandList) {
	if (!isVisible_ || !commandList || textureHandle_.ptr == 0) {
		return;
	}
	if (!sDefaultLightResource_ || !sDefaultSkinningResource_) {
		return;
	}

	Update();

	BlendManager::GetInstance()->SetPipelineState(commandList, blendMode_);
	LightManger::GetInstance()->Bind(commandList);
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	commandList->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(1, sDefaultLightResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(2, wvpResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(3, textureHandle_);
	commandList->SetGraphicsRootConstantBufferView(7, sDefaultSkinningResource_->GetGPUVirtualAddress());
	commandList->IASetVertexBuffers(0, 1, &vertexBufferView_);
	commandList->DrawInstanced(6, 1, 0, 0);
}