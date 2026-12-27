#include "ModelDraw.h"
#include "ModelLoader.h"
#include "Engine/3d/DebugCamera.h"
#include "Engine/3d/LightManger.h"
#include "Engine/3d/SceneEnvironment.h"
#include "Engine/Base/BlendManager.h"
#include "Engine/math/Matrix4x4.h"
#include <cassert>
#include <cmath>
#include <cstring>

namespace {
	// 行ベクトル規約向けの高速3x3余因子逆転置（法線変換専用・4x8ガウス消去法を廃止）
	Matrix4x4 MakeInverseTranspose3x3(const Matrix4x4& m) {
		const double m00 = m.m[0][0], m01 = m.m[0][1], m02 = m.m[0][2];
		const double m10 = m.m[1][0], m11 = m.m[1][1], m12 = m.m[1][2];
		const double m20 = m.m[2][0], m21 = m.m[2][1], m22 = m.m[2][2];

		const double c00 = m11 * m22 - m12 * m21;
		const double c01 = m12 * m20 - m10 * m22;
		const double c02 = m10 * m21 - m11 * m20;

		const double det = m00 * c00 + m01 * c01 + m02 * c02;
		if (std::abs(det) < 1e-24) {
			return MakeIdentity4x4();
		}
		const double invDet = 1.0 / det;

		const double c10 = m21 * m02 - m22 * m01;
		const double c11 = m22 * m00 - m20 * m02;
		const double c12 = m20 * m01 - m21 * m00;

		const double c20 = m01 * m12 - m02 * m11;
		const double c21 = m02 * m10 - m00 * m12;
		const double c22 = m00 * m11 - m01 * m10;

		Matrix4x4 r{};
		r.m[0][0] = static_cast<float>(c00 * invDet);
		r.m[0][1] = static_cast<float>(c01 * invDet);
		r.m[0][2] = static_cast<float>(c02 * invDet);
		r.m[1][0] = static_cast<float>(c10 * invDet);
		r.m[1][1] = static_cast<float>(c11 * invDet);
		r.m[1][2] = static_cast<float>(c12 * invDet);
		r.m[2][0] = static_cast<float>(c20 * invDet);
		r.m[2][1] = static_cast<float>(c21 * invDet);
		r.m[2][2] = static_cast<float>(c22 * invDet);
		r.m[3][3] = 1.0f;
		return r;
	}

	bool MatrixEqual(const Matrix4x4& a, const Matrix4x4& b) {
		return std::memcmp(&a, &b, sizeof(Matrix4x4)) == 0;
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
ID3D12PipelineState* ModelDraw::sLastPso_ = nullptr;
bool ModelDraw::sShadowPass_ = false;
UINT64 ModelDraw::sLastTexPtr_ = 0;
D3D12_GPU_VIRTUAL_ADDRESS ModelDraw::sLastSkinningCbv_ = 0;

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
	sLastPso_ = nullptr;
	sLastTexPtr_ = 0;
	sLastSkinningCbv_ = 0;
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
	sLastPso_ = nullptr;
	sLastTexPtr_ = 0;
	sLastSkinningCbv_ = 0;
}

void ModelDraw::PostDraw() {
}

void ModelDraw::Draw(Model* model, const struct Transform& transform, const DebugCamera& camera, D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle) {
	Draw(model, transform, camera.GetViewMatrix(), camera.GetProjectionMatrix(), camera.GetTranslation(), overrideTexHandle);
}

void ModelDraw::Draw(
	Model* model,
	const struct Transform& transform,
	const Matrix4x4& viewMatrix,
	const Matrix4x4& projectionMatrix,
	const Vector3& cameraPos,
	D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle)
{
	if (!model || model->allHidden) { return; }
	assert(sCommandList_ && "ModelDraw::sCommandList_ が設定されていません。");

	auto& drawList = (model->useMergedDraw && !model->mergedInstances.empty())
		? model->mergedInstances
		: model->instances;
	if (drawList.empty()) { return; }

	// ライト・スキニングはモデル単位（ループ外）で1回だけバインド
	LightManger::GetInstance()->SetCameraPosition(cameraPos);
	LightManger::GetInstance()->Bind(sCommandList_);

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
	if (skinningCBV != 0 && skinningCBV != sLastSkinningCbv_) {
		sCommandList_->SetGraphicsRootConstantBufferView(7, skinningCBV);
		sLastSkinningCbv_ = skinningCBV;
	}

	const Matrix4x4 baseWorldMatrix = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	const Matrix4x4 viewProjectionMatrix = Multiply(viewMatrix, projectionMatrix);
	bool baseDerivedReady = false;
	Matrix4x4 baseWorldInvTranspose{};
	Matrix4x4 baseWvpMatrix{};

	BlendManager* blendMgr = BlendManager::GetInstance();

	for (auto& inst : drawList) {
		if (!inst.visible || inst.vertexCount == 0) { continue; }
		if (sShadowPass_ && inst.blendMode != kBlendModeNone && !inst.alphaCutout) { continue; } // 水面などの半透明は影を落とさない

		if (inst.wvpData) {
			if (!inst.useLocalMatrix) {
				if (!baseDerivedReady) {
					baseWorldInvTranspose = MakeInverseTranspose3x3(baseWorldMatrix);
					baseWvpMatrix = Multiply(baseWorldMatrix, viewProjectionMatrix);
					baseDerivedReady = true;
				}
				const bool baseChanged = !inst.matrixCacheValid || !MatrixEqual(inst.cachedBaseWorld, baseWorldMatrix);
				const bool vpChanged = !inst.matrixCacheValid || !MatrixEqual(inst.cachedViewProj, viewProjectionMatrix);
				if (baseChanged || vpChanged) {
					inst.wvpData->WVP = baseWvpMatrix;
					if (baseChanged) {
						inst.wvpData->World = baseWorldMatrix;
						inst.wvpData->WorldInverseTranspose = baseWorldInvTranspose;
						inst.cachedBaseWorld = baseWorldMatrix;
					}
					inst.cachedViewProj = viewProjectionMatrix;
					inst.matrixCacheValid = true;
				}
			}
			else {
				const bool baseChanged = !inst.matrixCacheValid || !MatrixEqual(inst.cachedBaseWorld, baseWorldMatrix);
				const bool localChanged = !inst.matrixCacheValid || inst.localMatrixDirty;
				const bool worldDirty = baseChanged || localChanged;
				const bool vpDirty = worldDirty || !MatrixEqual(inst.cachedViewProj, viewProjectionMatrix);

				if (worldDirty) {
					inst.cachedWorld = Multiply(inst.localMatrix, baseWorldMatrix);
					inst.cachedWorldInvTranspose = MakeInverseTranspose3x3(inst.cachedWorld);
					inst.cachedBaseWorld = baseWorldMatrix;
					inst.localMatrixDirty = false;
					inst.wvpData->World = inst.cachedWorld;
					inst.wvpData->WorldInverseTranspose = inst.cachedWorldInvTranspose;
				}
				if (vpDirty) {
					inst.wvpData->WVP = Multiply(inst.cachedWorld, viewProjectionMatrix);
					inst.cachedViewProj = viewProjectionMatrix;
				}
				inst.matrixCacheValid = true;
			}
		}

		// PSO が変わったときだけバインド
		if (ID3D12PipelineState* pso = sShadowPass_
			? SceneEnvironment::GetInstance()->GetShadowPso(inst.alphaCutout || (inst.materialData && inst.materialData->translucency > 0.0f))
			: blendMgr->GetPipelineState(inst.blendMode, inst.doubleSided, inst.alphaCutout)) {
			if (pso != sLastPso_) {
				sCommandList_->SetPipelineState(pso);
				sLastPso_ = pso;
			}
		}

		// テクスチャ SRV が変わったときだけバインド
		D3D12_GPU_DESCRIPTOR_HANDLE drawTexHandle = (overrideTexHandle.ptr != 0) ? overrideTexHandle : inst.defaultSrvGpuHandle;
		if (drawTexHandle.ptr != sLastTexPtr_) {
			sCommandList_->SetGraphicsRootDescriptorTable(3, drawTexHandle);
			sLastTexPtr_ = drawTexHandle.ptr;
		}

		sCommandList_->SetGraphicsRootConstantBufferView(0, inst.materialResource->GetGPUVirtualAddress());
		sCommandList_->SetGraphicsRootConstantBufferView(2, inst.wvpResource->GetGPUVirtualAddress());
		sCommandList_->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
		sCommandList_->DrawInstanced(inst.vertexCount, 1, 0, 0);
	}
}

void ModelDraw::Draw(Model* model, D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle) {
	if (!model || model->allHidden) { return; }
	assert(sCommandList_ && "ModelDraw::sCommandList_ が設定されていません。");

	auto& drawList = (model->useMergedDraw && !model->mergedInstances.empty())
		? model->mergedInstances
		: model->instances;
	if (drawList.empty()) { return; }

	LightManger::GetInstance()->Bind(sCommandList_);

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
	if (skinningCBV != 0 && skinningCBV != sLastSkinningCbv_) {
		sCommandList_->SetGraphicsRootConstantBufferView(7, skinningCBV);
		sLastSkinningCbv_ = skinningCBV;
	}

	BlendManager* blendMgr = BlendManager::GetInstance();

	for (auto& inst : drawList) {
		if (!inst.visible || inst.vertexCount == 0) { continue; }

		if (ID3D12PipelineState* pso = blendMgr->GetPipelineState(inst.blendMode, inst.doubleSided, inst.alphaCutout)) {
			if (pso != sLastPso_) {
				sCommandList_->SetPipelineState(pso);
				sLastPso_ = pso;
			}
		}

		D3D12_GPU_DESCRIPTOR_HANDLE drawTexHandle = (overrideTexHandle.ptr != 0) ? overrideTexHandle : inst.defaultSrvGpuHandle;
		if (drawTexHandle.ptr != sLastTexPtr_) {
			sCommandList_->SetGraphicsRootDescriptorTable(3, drawTexHandle);
			sLastTexPtr_ = drawTexHandle.ptr;
		}

		sCommandList_->SetGraphicsRootConstantBufferView(0, inst.materialResource->GetGPUVirtualAddress());
		sCommandList_->SetGraphicsRootConstantBufferView(2, inst.wvpResource->GetGPUVirtualAddress());
		sCommandList_->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
		sCommandList_->DrawInstanced(inst.vertexCount, 1, 0, 0);
	}
}