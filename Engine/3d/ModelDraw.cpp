#include "ModelDraw.h"
#include "ModelLoader.h"
#include "Engine/3d/DebugCamera.h"
#include "Engine/3d/LightManger.h"
#include "Engine/Base/BlendManager.h"
#include "Engine/math/Matrix4x4.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

namespace {
	Matrix4x4 MakeInverseTranspose(const Matrix4x4& m) {
		double a[4][8]{};
		for (int i = 0; i < 4; ++i) {
			for (int j = 0; j < 4; ++j) {
				a[i][j] = static_cast<double>(m.m[i][j]);
			}
			a[i][4 + i] = 1.0;
		}
		for (int i = 0; i < 4; ++i) {
			int pivotRow = i;
			double maxVal = std::abs(a[i][i]);
			for (int r = i + 1; r < 4; ++r) {
				double v = std::abs(a[r][i]);
				if (v > maxVal) {
					maxVal = v;
					pivotRow = r;
				}
			}
			if (maxVal < 1e-12) {
				return MakeIdentity4x4();
			}
			if (pivotRow != i) {
				for (int j = 0; j < 8; ++j) {
					std::swap(a[i][j], a[pivotRow][j]);
				}
			}
			double pivot = a[i][i];
			for (int j = 0; j < 8; ++j) {
				a[i][j] /= pivot;
			}
			for (int k = 0; k < 4; ++k) {
				if (k == i) continue;
				double factor = a[k][i];
				for (int j = 0; j < 8; ++j) {
					a[k][j] -= factor * a[i][j];
				}
			}
		}
		// 逆行列を転置して返す
		Matrix4x4 result{};
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				result.m[r][c] = static_cast<float>(a[c][4 + r]);
			}
		}
		return result;
	}

	void EnsureDefaultSkinningBuffer(
		ID3D12GraphicsCommandList* commandList,
		Microsoft::WRL::ComPtr<ID3D12Resource>& outResource,
		SkinningBuffer*& outData)
	{
		if (outResource || !commandList) {
			return;
		}
		Microsoft::WRL::ComPtr<ID3D12Device> device;
		if (FAILED(commandList->GetDevice(IID_PPV_ARGS(&device))) || !device) {
			return;
		}
		outResource = CreateBufferResource(device.Get(), kSkinningBufferSize);
		outResource->Map(0, nullptr, reinterpret_cast<void**>(&outData));
		if (outData) {
			std::memset(outData, 0, sizeof(SkinningBuffer));
			Matrix4x4 id = MakeIdentity4x4();
			for (uint32_t i = 0; i < kMaxBones; ++i) {
				outData->bones[i].skeletonSpaceMatrix = id;
				outData->bones[i].skeletonSpaceInverseTransposeMatrix = id;
			}
		}
	}
}

ID3D12GraphicsCommandList* ModelDraw::sCommandList_ = nullptr;
ID3D12Resource* ModelDraw::sDirectionalLightResource_ = nullptr;
Microsoft::WRL::ComPtr<ID3D12Resource> ModelDraw::sCameraResource_ = nullptr;
CameraForGPU* ModelDraw::sCameraData_ = nullptr;
Microsoft::WRL::ComPtr<ID3D12Resource> ModelDraw::sDefaultSkinningResource_ = nullptr;
SkinningBuffer* ModelDraw::sDefaultSkinningData_ = nullptr;

void ModelDraw::Initialize(ID3D12GraphicsCommandList* commandList, ID3D12Resource* directionalLightResource) {
	sCommandList_ = commandList;
	sDirectionalLightResource_ = directionalLightResource;
	if (directionalLightResource) {
		LightManger::GetInstance()->SetExternalDirectionalLightResource(directionalLightResource);
	}
	EnsureDefaultSkinningBuffer(commandList, sDefaultSkinningResource_, sDefaultSkinningData_);
}

void ModelDraw::Finalize() {
	sDefaultSkinningResource_.Reset();
	sDefaultSkinningData_ = nullptr;
	sCameraResource_.Reset();
	sCameraData_ = nullptr;
	sDirectionalLightResource_ = nullptr;
	sCommandList_ = nullptr;
}

void ModelDraw::SetCommandList(ID3D12GraphicsCommandList* commandList) {
	sCommandList_ = commandList;
	EnsureDefaultSkinningBuffer(commandList, sDefaultSkinningResource_, sDefaultSkinningData_);
}

void ModelDraw::SetDirectionalLightResource(ID3D12Resource* lightResource) {
	sDirectionalLightResource_ = lightResource;
	LightManger::GetInstance()->SetExternalDirectionalLightResource(lightResource);
}

void ModelDraw::SetCameraPosition(const Vector3& cameraPos) {
	LightManger::GetInstance()->SetCameraPosition(cameraPos);
}

void ModelDraw::PreDraw() {
	assert(sCommandList_ && "ModelDraw::Initialize が呼び出されていないか、sCommandList_ が nullptr です。");
	sCommandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void ModelDraw::PostDraw() {
	// 描画後の処理（必要に応じて記述）
}

void ModelDraw::Draw(Model* model, const struct Transform& transform, const DebugCamera& camera, D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle) {
	if (!model) { return; }
	assert(sCommandList_ && "ModelDraw::sCommandList_ が設定されていません。");

	// LightManger に現在のカメラワールド座標を転送
	LightManger::GetInstance()->SetCameraPosition(camera.GetTranslation());

	// Transform と Camera から行列を更新計算
	Matrix4x4 worldMatrix = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	Matrix4x4 worldInvTranspose = MakeInverseTranspose(worldMatrix);
	Matrix4x4 viewMatrix = camera.GetViewMatrix();
	Matrix4x4 projectionMatrix = camera.GetProjectionMatrix();
	Matrix4x4 wvpMatrix = Multiply(worldMatrix, Multiply(viewMatrix, projectionMatrix));

	D3D12_GPU_VIRTUAL_ADDRESS skinningCBV = 0;
	if (model->skinningResource) {
		skinningCBV = model->skinningResource->GetGPUVirtualAddress();
	}
	else {
		EnsureDefaultSkinningBuffer(sCommandList_, sDefaultSkinningResource_, sDefaultSkinningData_);
		if (sDefaultSkinningResource_) {
			skinningCBV = sDefaultSkinningResource_->GetGPUVirtualAddress();
		}
	}

	for (auto& inst : model->instances) {
		if (!inst.visible || inst.vertexCount == 0) { continue; }

		BlendManager::GetInstance()->SetPipelineState(sCommandList_, inst.blendMode);

		if (inst.wvpData) {
			inst.wvpData->WVP = wvpMatrix;
			inst.wvpData->World = worldMatrix;
			inst.wvpData->WorldInverseTranspose = worldInvTranspose;
		}

		D3D12_GPU_DESCRIPTOR_HANDLE drawTexHandle = inst.defaultSrvGpuHandle;
		if (overrideTexHandle.ptr != 0) {
			drawTexHandle = overrideTexHandle;
		}

		sCommandList_->SetGraphicsRootConstantBufferView(0, inst.materialResource->GetGPUVirtualAddress());
		sCommandList_->SetGraphicsRootConstantBufferView(2, inst.wvpResource->GetGPUVirtualAddress());
		sCommandList_->SetGraphicsRootDescriptorTable(3, drawTexHandle);
		LightManger::GetInstance()->Bind(sCommandList_);
		if (skinningCBV != 0) {
			sCommandList_->SetGraphicsRootConstantBufferView(7, skinningCBV);
		}

		sCommandList_->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
		sCommandList_->DrawInstanced(inst.vertexCount, 1, 0, 0);
	}
}

void ModelDraw::Draw(Model* model, D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle) {
	if (!model) { return; }
	assert(sCommandList_ && "ModelDraw::sCommandList_ が設定されていません。");

	D3D12_GPU_VIRTUAL_ADDRESS skinningCBV = 0;
	if (model->skinningResource) {
		skinningCBV = model->skinningResource->GetGPUVirtualAddress();
	}
	else {
		EnsureDefaultSkinningBuffer(sCommandList_, sDefaultSkinningResource_, sDefaultSkinningData_);
		if (sDefaultSkinningResource_) {
			skinningCBV = sDefaultSkinningResource_->GetGPUVirtualAddress();
		}
	}

	for (auto& inst : model->instances) {
		if (!inst.visible || inst.vertexCount == 0) { continue; }

		BlendManager::GetInstance()->SetPipelineState(sCommandList_, inst.blendMode);

		D3D12_GPU_DESCRIPTOR_HANDLE drawTexHandle = inst.defaultSrvGpuHandle;
		if (overrideTexHandle.ptr != 0) {
			drawTexHandle = overrideTexHandle;
		}

		sCommandList_->SetGraphicsRootConstantBufferView(0, inst.materialResource->GetGPUVirtualAddress());
		sCommandList_->SetGraphicsRootConstantBufferView(2, inst.wvpResource->GetGPUVirtualAddress());
		sCommandList_->SetGraphicsRootDescriptorTable(3, drawTexHandle);
		LightManger::GetInstance()->Bind(sCommandList_);
		if (skinningCBV != 0) {
			sCommandList_->SetGraphicsRootConstantBufferView(7, skinningCBV);
		}

		sCommandList_->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
		sCommandList_->DrawInstanced(inst.vertexCount, 1, 0, 0);
	}
}