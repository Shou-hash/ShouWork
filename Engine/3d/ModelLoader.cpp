#define NOMINMAX
#include "ModelLoader.h"
#include "ModelDraw.h"
#include "Engine/Base/DirectXCommon.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

namespace {
	Quaternion NormalizeQuat(const Quaternion& q) {
		float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
		if (len <= 1e-6f) {
			return { 0.0f, 0.0f, 0.0f, 1.0f };
		}
		float inv = 1.0f / len;
		return { q.x * inv, q.y * inv, q.z * inv, q.w * inv };
	}

	Vector3 LerpVec3(const Vector3& a, const Vector3& b, float t) {
		return {
			a.x + (b.x - a.x) * t,
			a.y + (b.y - a.y) * t,
			a.z + (b.z - a.z) * t
		};
	}

	Quaternion SlerpQuat(const Quaternion& q0, Quaternion q1, float t) {
		float dot = q0.x * q1.x + q0.y * q1.y + q0.z * q1.z + q0.w * q1.w;
		if (dot < 0.0f) {
			q1 = { -q1.x, -q1.y, -q1.z, -q1.w };
			dot = -dot;
		}
		if (dot > 0.9995f) {
			return NormalizeQuat({
				q0.x + (q1.x - q0.x) * t,
				q0.y + (q1.y - q0.y) * t,
				q0.z + (q1.z - q0.z) * t,
				q0.w + (q1.w - q0.w) * t
				});
		}
		dot = std::clamp(dot, -1.0f, 1.0f);
		float theta = std::acos(dot);
		float sinTheta = std::sin(theta);
		float s0 = std::sin((1.0f - t) * theta) / sinTheta;
		float s1 = std::sin(t * theta) / sinTheta;
		return NormalizeQuat({
			q0.x * s0 + q1.x * s1,
			q0.y * s0 + q1.y * s1,
			q0.z * s0 + q1.z * s1,
			q0.w * s0 + q1.w * s1
			});
	}

	// 行ベクトル規約・クォータニオンからの回転+スケール+平行移動行列
	Matrix4x4 MakeAffineMatrixQuat(const Vector3& scale, const Quaternion& qIn, const Vector3& translate) {
		Quaternion q = NormalizeQuat(qIn);
		float x = q.x, y = q.y, z = q.z, w = q.w;

		Matrix4x4 matRotate = MakeIdentity4x4();
		matRotate.m[0][0] = 1.0f - 2.0f * (y * y + z * z);
		matRotate.m[0][1] = 2.0f * (x * y + w * z);
		matRotate.m[0][2] = 2.0f * (x * z - w * y);
		matRotate.m[1][0] = 2.0f * (x * y - w * z);
		matRotate.m[1][1] = 1.0f - 2.0f * (x * x + z * z);
		matRotate.m[1][2] = 2.0f * (y * z + w * x);
		matRotate.m[2][0] = 2.0f * (x * z + w * y);
		matRotate.m[2][1] = 2.0f * (y * z - w * x);
		matRotate.m[2][2] = 1.0f - 2.0f * (x * x + y * y);

		Matrix4x4 matScale = MakeScaleMatrix(scale);
		Matrix4x4 matTranslate = MakeTranslateMatrix(translate);
		return Multiply(matScale, Multiply(matRotate, matTranslate));
	}

	Matrix4x4 TransposeMatrix4x4(const Matrix4x4& m) {
		Matrix4x4 result{};
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				result.m[r][c] = m.m[c][r];
			}
		}
		return result;
	}

	// 部分ピボット選択付き Gauss-Jordan 逆行列（90度回転ボーン等でのゼロ除算スキップを回避）
	Matrix4x4 InverseMatrix4x4(const Matrix4x4& m) {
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
		Matrix4x4 result{};
		for (int i = 0; i < 4; ++i) {
			for (int j = 0; j < 4; ++j) {
				result.m[i][j] = static_cast<float>(a[i][4 + j]);
			}
		}
		return result;
	}

	Vector3 CalculateCurveValue(const std::vector<KeyframeVector3>& keyframes, float time) {
		assert(!keyframes.empty());
		if (keyframes.size() == 1 || time <= keyframes.front().time) {
			return keyframes.front().value;
		}
		for (size_t i = 0; i + 1 < keyframes.size(); ++i) {
			if (keyframes[i].time <= time && time <= keyframes[i + 1].time) {
				float dt = std::max(keyframes[i + 1].time - keyframes[i].time, 1e-6f);
				float t = (time - keyframes[i].time) / dt;
				return LerpVec3(keyframes[i].value, keyframes[i + 1].value, t);
			}
		}
		return keyframes.back().value;
	}

	Quaternion CalculateCurveValue(const std::vector<KeyframeQuaternion>& keyframes, float time) {
		assert(!keyframes.empty());
		if (keyframes.size() == 1 || time <= keyframes.front().time) {
			return keyframes.front().value;
		}
		for (size_t i = 0; i + 1 < keyframes.size(); ++i) {
			if (keyframes[i].time <= time && time <= keyframes[i + 1].time) {
				float dt = std::max(keyframes[i + 1].time - keyframes[i].time, 1e-6f);
				float t = (time - keyframes[i].time) / dt;
				return SlerpQuat(keyframes[i].value, keyframes[i + 1].value, t);
			}
		}
		return keyframes.back().value;
	}

	void ApplyAnimationToSkeleton(Skeleton& skeleton, const Animation& animation, float time) {
		for (Joint& joint : skeleton.joints) {
			auto it = animation.nodeAnimations.find(joint.name);
			if (it == animation.nodeAnimations.end()) {
				continue;
			}
			const NodeAnimation& rootNodeAnim = it->second;
			if (!rootNodeAnim.translate.keyframes.empty()) {
				joint.transform.translate = CalculateCurveValue(rootNodeAnim.translate.keyframes, time);
			}
			if (!rootNodeAnim.rotate.keyframes.empty()) {
				joint.transform.rotate = CalculateCurveValue(rootNodeAnim.rotate.keyframes, time);
			}
			if (!rootNodeAnim.scale.keyframes.empty()) {
				joint.transform.scale = CalculateCurveValue(rootNodeAnim.scale.keyframes, time);
			}
		}
	}

	void UpdateSkeletonHierarchy(Skeleton& skeleton) {
		for (Joint& joint : skeleton.joints) {
			joint.localMatrix = MakeAffineMatrixQuat(joint.transform.scale, joint.transform.rotate, joint.transform.translate);
			if (joint.parent.has_value()) {
				joint.skeletonSpaceMatrix = Multiply(joint.localMatrix, skeleton.joints[*joint.parent].skeletonSpaceMatrix);
			}
			else {
				joint.skeletonSpaceMatrix = joint.localMatrix;
			}
		}
	}
}

ID3D12Device* ModelLoader::sDevice_ = nullptr;
ID3D12GraphicsCommandList* ModelLoader::sCommandList_ = nullptr;
D3D12_GPU_DESCRIPTOR_HANDLE ModelLoader::sDefaultTextureSrvHandleGPU_{};
std::unordered_map<std::string, std::shared_ptr<Model>> ModelLoader::sModelMap_{};

std::shared_ptr<Model> Model::CreateFromOBJ(const std::string& modelName, bool smoothing) {
	return ModelLoader::CreateFromOBJ(modelName, smoothing);
}

std::shared_ptr<Model> Model::CreateFromFile(const std::string& filePath, const std::string& modelName) {
	return ModelLoader::CreateFromFile(filePath, modelName);
}

void Model::UpdateSkinningBuffer() {
	if (!skinningData) {
		return;
	}
	skinningData->useSkinning = hasSkinning ? 1u : 0u;
	if (!hasSkinning) {
		return;
	}
	const size_t count = std::min<size_t>(skeleton.joints.size(), kMaxBones);
	for (size_t i = 0; i < count; ++i) {
		const Joint& joint = skeleton.joints[i];
		Matrix4x4 mat = Multiply(joint.inverseBindPoseMatrix, joint.skeletonSpaceMatrix);
		skinningData->bones[i].skeletonSpaceMatrix = mat;
		skinningData->bones[i].skeletonSpaceInverseTransposeMatrix = TransposeMatrix4x4(InverseMatrix4x4(mat));
	}
}

void Model::UpdateAnimation(float deltaTime) {
	if (!hasSkinning || animations.empty()) {
		return;
	}
	if (currentAnimationIndex >= animations.size()) {
		currentAnimationIndex = 0;
	}
	const Animation& anim = animations[currentAnimationIndex];
	if (isPlayingAnimation && anim.duration > 0.0f) {
		animationTime += deltaTime;
		if (loopAnimation) {
			animationTime = std::fmod(animationTime, anim.duration);
			if (animationTime < 0.0f) {
				animationTime += anim.duration;
			}
		}
		else {
			animationTime = std::clamp(animationTime, 0.0f, anim.duration);
		}
	}

	ApplyAnimationToSkeleton(skeleton, anim, animationTime);
	UpdateSkeletonHierarchy(skeleton);
	UpdateSkinningBuffer();
}

void Model::PlayAnimation(size_t index, bool loop, bool resetTime) {
	if (index >= animations.size()) {
		return;
	}
	currentAnimationIndex = index;
	loopAnimation = loop;
	isPlayingAnimation = true;
	if (resetTime) {
		animationTime = 0.0f;
	}
	ApplyAnimationToSkeleton(skeleton, animations[currentAnimationIndex], animationTime);
	UpdateSkeletonHierarchy(skeleton);
	UpdateSkinningBuffer();
}

void Model::StopAnimation() {
	isPlayingAnimation = false;
}

std::string Model::GetAnimationName(size_t index) const {
	if (index >= animations.size()) {
		return "";
	}
	return animations[index].name;
}

void ModelLoader::Initialize(
	ID3D12Device* device,
	ID3D12GraphicsCommandList* commandList,
	D3D12_GPU_DESCRIPTOR_HANDLE defaultTexHandle)
{
	sDevice_ = device;
	sCommandList_ = commandList;
	sDefaultTextureSrvHandleGPU_ = defaultTexHandle;
}

D3D12_GPU_DESCRIPTOR_HANDLE ModelLoader::LoadTextureAndCreateSRV(const std::string& filePath) {
	std::error_code ec;
	if (filePath.empty() || !std::filesystem::exists(filePath, ec) || ec) {
		return sDefaultTextureSrvHandleGPU_;
	}
	D3D12_GPU_DESCRIPTOR_HANDLE handle = TextureManager::GetInstance()->LoadTextureAndCreateSRV(filePath);
	return (handle.ptr != 0) ? handle : sDefaultTextureSrvHandleGPU_;
}

std::shared_ptr<Model> ModelLoader::LoadModel(const std::string& directoryPath, const std::string& filename, const std::string& modelName) {
	assert(sDevice_ && "ModelLoader::Initialize が呼ばれていません。");

	std::filesystem::path fullPath = directoryPath.empty()
		? std::filesystem::path(filename)
		: (std::filesystem::path(directoryPath) / filename);
	std::string key = fullPath.lexically_normal().generic_string();

	auto it = sModelMap_.find(key);
	if (it != sModelMap_.end()) {
		return it->second;
	}

	auto model = std::make_shared<Model>();
	model->name = modelName.empty() ? std::filesystem::path(filename).stem().string() : modelName;

	model->sourcePath = key;

	ModelData mData = LoadModelFile(directoryPath, filename);
	model->skeleton = std::move(mData.skeleton);
	model->animations = std::move(mData.animations);
	model->hasSkinning = mData.hasSkinning;

	// 全モデルに SkinningBuffer を確保（非スキニングモデルは useSkinning = 0）
	model->skinningResource = CreateBufferResource(sDevice_, kSkinningBufferSize);
	model->skinningResource->Map(0, nullptr, reinterpret_cast<void**>(&model->skinningData));
	if (model->skinningData) {
		std::memset(model->skinningData, 0, sizeof(SkinningBuffer));
		Matrix4x4 id = MakeIdentity4x4();
		for (uint32_t i = 0; i < kMaxBones; ++i) {
			model->skinningData->bones[i].skeletonSpaceMatrix = id;
			model->skinningData->bones[i].skeletonSpaceInverseTransposeMatrix = id;
		}
	}

	if (model->hasSkinning) {
		UpdateSkeletonHierarchy(model->skeleton);
	}
	model->UpdateSkinningBuffer();

	for (size_t meshIdx = 0; meshIdx < mData.meshes.size(); ++meshIdx) {
		const MeshData& mesh = mData.meshes[meshIdx];
		RenderMeshInstance inst;
		inst.vertexCount = static_cast<UINT>(mesh.vertices.size());
		if (inst.vertexCount == 0) continue;

		// 1. 頂点バッファ生成
		inst.vertexResource = CreateBufferResource(sDevice_, sizeof(VertexData) * inst.vertexCount);
		inst.vertexBufferView.BufferLocation = inst.vertexResource->GetGPUVirtualAddress();
		inst.vertexBufferView.SizeInBytes = static_cast<UINT>(sizeof(VertexData) * inst.vertexCount);
		inst.vertexBufferView.StrideInBytes = sizeof(VertexData);
		VertexData* vData = nullptr;
		inst.vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&vData));
		std::memcpy(vData, mesh.vertices.data(), sizeof(VertexData) * inst.vertexCount);

		// 2. マテリアルバッファ生成
		inst.materialResource = CreateBufferResource(sDevice_, sizeof(Material));
		inst.materialResource->Map(0, nullptr, reinterpret_cast<void**>(&inst.materialData));
		if (inst.materialData) {
			inst.materialData->color = mesh.material.baseColor;
			inst.materialData->enableLighting = LightManger::GetInstance()->GetDefaultLightingMode();
			inst.materialData->uvTransform = MakeIdentity4x4();
			inst.materialData->shininess = LightManger::GetInstance()->GetDefaultShininess();
		}

		// 3. WVPバッファ生成
		inst.wvpResource = CreateBufferResource(sDevice_, sizeof(TransformationMatrix));
		inst.wvpResource->Map(0, nullptr, reinterpret_cast<void**>(&inst.wvpData));
		if (inst.wvpData) {
			inst.wvpData->WVP = MakeIdentity4x4();
			inst.wvpData->World = MakeIdentity4x4();
			inst.wvpData->WorldInverseTranspose = MakeIdentity4x4();
		}

		// 4. テクスチャ読み込み & SRV割り当て（埋め込み優先 -> 外部ファイル -> デフォルト）
		if (!mesh.material.embeddedTextureData.empty()) {
			D3D12_GPU_DESCRIPTOR_HANDLE handle = TextureManager::GetInstance()->LoadTextureFromMemoryAndCreateSRV(
				mesh.material.embeddedTextureKey,
				mesh.material.embeddedTextureData.data(),
				mesh.material.embeddedTextureData.size(),
				mesh.material.embeddedWidth,
				mesh.material.embeddedHeight,
				mesh.material.embeddedFormatHint
			);
			inst.defaultSrvGpuHandle = (handle.ptr != 0) ? handle : sDefaultTextureSrvHandleGPU_;
		}
		else {
			inst.defaultSrvGpuHandle = LoadTextureAndCreateSRV(mesh.material.textureFilePath);
		}

		model->instances.push_back(inst);
	}

	sModelMap_[key] = model;
	return model;
}

std::shared_ptr<Model> ModelLoader::LoadOBJ(const std::string& directoryPath, const std::string& filename, const std::string& modelName) {
	return LoadModel(directoryPath, filename, modelName);
}

std::shared_ptr<Model> ModelLoader::CreateFromFile(const std::string& filePath, const std::string& modelName) {
	std::filesystem::path p(filePath);
	std::string dirPath = p.parent_path().generic_string();
	std::string fileName = p.filename().string();
	std::string name = modelName.empty() ? p.stem().string() : modelName;
	return LoadModel(dirPath, fileName, name);
}

std::shared_ptr<Model> ModelLoader::CreateFromOBJ(const std::string& modelName, bool smoothing) {
	(void)smoothing;
	std::error_code ec;

	if (std::filesystem::exists(modelName, ec) && !ec) {
		return CreateFromFile(modelName);
	}

	static const char* kExtensions[] = { ".obj", ".glb", ".gltf" };
	for (const char* ext : kExtensions) {
		std::string dirPath = "Resources/" + modelName;
		std::string fileName = modelName + ext;
		if (std::filesystem::exists(dirPath + "/" + fileName, ec) && !ec) {
			return LoadModel(dirPath, fileName, modelName);
		}
	}
	for (const char* ext : kExtensions) {
		std::string fileName = modelName + ext;
		if (std::filesystem::exists("Resources/" + fileName, ec) && !ec) {
			return LoadModel("Resources", fileName, modelName);
		}
	}

	return LoadModel("Resources", modelName + ".obj", modelName);
}

void ModelLoader::Finalize() {
	sModelMap_.clear();
	sDevice_ = nullptr;
	sCommandList_ = nullptr;
}

// --- Model クラスの描画関数実装 ---
void Model::PreDraw() {
	ModelDraw::PreDraw();
}

void Model::PostDraw() {
	ModelDraw::PostDraw();
}

void Model::Draw(const struct Transform& transform, const DebugCamera& camera, D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle) {
	ModelDraw::Draw(this, transform, camera, overrideTexHandle);
}

void Model::Draw(D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle) {
	ModelDraw::Draw(this, overrideTexHandle);
}