#define NOMINMAX
#include "ModelLoader.h"
#include "ModelDraw.h"
#include "Engine/Base/DirectXCommon.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <unordered_map>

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

	// --- 連結成分・空間クラスタ分割ヘルパー ---
	struct Int3Key {
		int64_t x, y, z;
		bool operator==(const Int3Key& o) const {
			return x == o.x && y == o.y && z == o.z;
		}
	};

	struct Int3KeyHash {
		size_t operator()(const Int3Key& k) const {
			size_t h = std::hash<int64_t>{}(k.x);
			h ^= std::hash<int64_t>{}(k.y) + 0x9e3779b9 + (h << 6) + (h >> 2);
			h ^= std::hash<int64_t>{}(k.z) + 0x9e3779b9 + (h << 6) + (h >> 2);
			return h;
		}
	};

	struct DisjointSet {
		std::vector<size_t> parent;
		explicit DisjointSet(size_t n) : parent(n) {
			for (size_t i = 0; i < n; ++i) {
				parent[i] = i;
			}
		}
		size_t Find(size_t x) {
			while (parent[x] != x) {
				parent[x] = parent[parent[x]];
				x = parent[x];
			}
			return x;
		}
		void Unite(size_t a, size_t b) {
			a = Find(a);
			b = Find(b);
			if (a != b) {
				parent[b] = a;
			}
		}
	};

	struct TriCluster {
		std::vector<size_t> triIndices;
		Vector3 minP = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max() };
		Vector3 maxP = { -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max() };
	};

	void ExpandAABB(Vector3& minP, Vector3& maxP, const Vector4& p) {
		minP.x = std::min(minP.x, p.x);
		minP.y = std::min(minP.y, p.y);
		minP.z = std::min(minP.z, p.z);
		maxP.x = std::max(maxP.x, p.x);
		maxP.y = std::max(maxP.y, p.y);
		maxP.z = std::max(maxP.z, p.z);
	}

	std::vector<TriCluster> BuildSpatialClusters(const std::vector<VertexData>& vertices, size_t maxClusters) {
		const size_t triCount = vertices.size() / 3;
		if (triCount == 0) {
			return {};
		}

		Vector3 globalMin = { std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max() };
		Vector3 globalMax = { -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), -std::numeric_limits<float>::max() };
		for (size_t i = 0; i < triCount * 3; ++i) {
			ExpandAABB(globalMin, globalMax, vertices[i].position);
		}
		const float spanX = globalMax.x - globalMin.x;
		const float spanY = globalMax.y - globalMin.y;
		const float spanZ = globalMax.z - globalMin.z;
		const float globalSpan = std::max({ spanX, spanY, spanZ, 1.0f });

		const float weldStep = std::max(globalSpan * 0.0001f, 0.01f);
		DisjointSet dsu(triCount);
		std::unordered_map<Int3Key, size_t, Int3KeyHash> vertexOwner;
		vertexOwner.reserve(triCount);

		for (size_t t = 0; t < triCount; ++t) {
			for (size_t k = 0; k < 3; ++k) {
				const Vector4& p = vertices[t * 3 + k].position;
				Int3Key key{
					static_cast<int64_t>(std::llround(p.x / weldStep)),
					static_cast<int64_t>(std::llround(p.y / weldStep)),
					static_cast<int64_t>(std::llround(p.z / weldStep))
				};
				auto it = vertexOwner.find(key);
				if (it != vertexOwner.end()) {
					dsu.Unite(t, it->second);
				}
				else {
					vertexOwner.emplace(key, t);
				}
			}
		}

		std::unordered_map<size_t, size_t> rootToIsland;
		std::vector<TriCluster> islands;
		for (size_t t = 0; t < triCount; ++t) {
			const size_t root = dsu.Find(t);
			auto it = rootToIsland.find(root);
			size_t idx = 0;
			if (it == rootToIsland.end()) {
				idx = islands.size();
				rootToIsland.emplace(root, idx);
				islands.emplace_back();
			}
			else {
				idx = it->second;
			}
			auto& island = islands[idx];
			island.triIndices.push_back(t);
			ExpandAABB(island.minP, island.maxP, vertices[t * 3 + 0].position);
			ExpandAABB(island.minP, island.maxP, vertices[t * 3 + 1].position);
			ExpandAABB(island.minP, island.maxP, vertices[t * 3 + 2].position);
		}

		if (maxClusters == 0 || islands.size() <= maxClusters) {
			return islands;
		}

		float cellSize = std::max(globalSpan / 28.0f, 1.0f);
		std::unordered_map<Int3Key, size_t, Int3KeyHash> bucketMap;
		std::vector<size_t> islandBucket(islands.size(), 0);
		size_t bucketCount = 0;

		for (int iter = 0; iter < 32; ++iter) {
			bucketMap.clear();
			bucketCount = 0;
			for (size_t i = 0; i < islands.size(); ++i) {
				const auto& isl = islands[i];
				const float cx = (isl.minP.x + isl.maxP.x) * 0.5f;
				const float cy = (isl.minP.y + isl.maxP.y) * 0.5f;
				const float cz = (isl.minP.z + isl.maxP.z) * 0.5f;
				Int3Key key{
					static_cast<int64_t>(std::floor(cx / cellSize)),
					static_cast<int64_t>(std::floor(cy / cellSize)),
					static_cast<int64_t>(std::floor(cz / cellSize))
				};
				auto it = bucketMap.find(key);
				if (it == bucketMap.end()) {
					islandBucket[i] = bucketCount;
					bucketMap.emplace(key, bucketCount);
					++bucketCount;
				}
				else {
					islandBucket[i] = it->second;
				}
			}
			if (bucketCount <= maxClusters) {
				break;
			}
			cellSize *= 1.18f;
		}

		std::vector<TriCluster> merged(bucketCount);
		for (size_t i = 0; i < islands.size(); ++i) {
			auto& dst = merged[islandBucket[i]];
			const auto& src = islands[i];
			dst.triIndices.insert(dst.triIndices.end(), src.triIndices.begin(), src.triIndices.end());
			dst.minP.x = std::min(dst.minP.x, src.minP.x);
			dst.minP.y = std::min(dst.minP.y, src.minP.y);
			dst.minP.z = std::min(dst.minP.z, src.minP.z);
			dst.maxP.x = std::max(dst.maxP.x, src.maxP.x);
			dst.maxP.y = std::max(dst.maxP.y, src.maxP.y);
			dst.maxP.z = std::max(dst.maxP.z, src.maxP.z);
		}
		return merged;
	}

	Vector3 ComputePivot(const Vector3& minP, const Vector3& maxP, ClusterPivotMode mode) {
		const float cx = (minP.x + maxP.x) * 0.5f;
		const float cy = (minP.y + maxP.y) * 0.5f;
		const float cz = (minP.z + maxP.z) * 0.5f;
		switch (mode) {
		case ClusterPivotMode::Bottom: return { cx, minP.y, cz };
		case ClusterPivotMode::Center: return { cx, cy, cz };
		case ClusterPivotMode::Top:    return { cx, maxP.y, cz };
		}
		return { cx, minP.y, cz };
	}

	void InitializeSkinningBuffer(ID3D12Device* device, const std::shared_ptr<Model>& model) {
		model->skinningResource = CreateBufferResource(device, kSkinningBufferSize);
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
	}

	// 頂点を GPU 専用メモリへ転送する。CPU 側メモリのまま描画すると、毎フレーム全頂点を転送することになり重い
	Microsoft::WRL::ComPtr<ID3D12Resource> CopyToGpuMemory(
		ID3D12Device* device,
		ID3D12GraphicsCommandList* commandList,
		ID3D12Resource* source)
	{
		const D3D12_RESOURCE_DESC desc = source->GetDesc();
		D3D12_HEAP_PROPERTIES heapProperties{};
		heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;
		Microsoft::WRL::ComPtr<ID3D12Resource> resource;
		HRESULT hr = device->CreateCommittedResource(
			&heapProperties, D3D12_HEAP_FLAG_NONE, &desc,
			D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&resource));
		assert(SUCCEEDED(hr));
		if (FAILED(hr)) { return nullptr; }

		commandList->CopyBufferRegion(resource.Get(), 0, source, 0, desc.Width);
		D3D12_RESOURCE_BARRIER barrier{};
		barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
		barrier.Transition.pResource = resource.Get();
		barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
		barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
		barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER;
		commandList->ResourceBarrier(1, &barrier);
		return resource;
	}

	RenderMeshInstance CreateRenderInstance(
		ID3D12Device* device,
		ID3D12GraphicsCommandList* commandList,
		const std::vector<VertexData>& vertices,
		const MaterialData& material,
		D3D12_GPU_DESCRIPTOR_HANDLE srvHandle,
		const std::string& name,
		const std::string& materialName)
	{
		RenderMeshInstance inst;
		inst.vertexCount = static_cast<UINT>(vertices.size());
		inst.name = name;
		inst.materialName = materialName;

		inst.vertexResource = CreateBufferResource(device, sizeof(VertexData) * inst.vertexCount);
		inst.vertexBufferView.BufferLocation = inst.vertexResource->GetGPUVirtualAddress();
		inst.vertexBufferView.SizeInBytes = static_cast<UINT>(sizeof(VertexData) * inst.vertexCount);
		inst.vertexBufferView.StrideInBytes = sizeof(VertexData);
		VertexData* vData = nullptr;
		inst.vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&vData));
		std::memcpy(vData, vertices.data(), sizeof(VertexData) * inst.vertexCount);
		if (commandList) {
			inst.vertexGpuResource = CopyToGpuMemory(device, commandList, inst.vertexResource.Get());
			if (inst.vertexGpuResource) {
				inst.vertexBufferView.BufferLocation = inst.vertexGpuResource->GetGPUVirtualAddress();
			}
		}

		inst.materialResource = CreateBufferResource(device, sizeof(Material));
		inst.materialResource->Map(0, nullptr, reinterpret_cast<void**>(&inst.materialData));
		if (inst.materialData) {
			inst.materialData->color = material.baseColor;
			inst.materialData->enableLighting = LightManger::GetInstance()->GetDefaultLightingMode();
			inst.materialData->uvTransform = MakeIdentity4x4();
			inst.materialData->shininess = LightManger::GetInstance()->GetDefaultShininess();
		}

		inst.wvpResource = CreateBufferResource(device, sizeof(TransformationMatrix));
		inst.wvpResource->Map(0, nullptr, reinterpret_cast<void**>(&inst.wvpData));
		if (inst.wvpData) {
			inst.wvpData->WVP = MakeIdentity4x4();
			inst.wvpData->World = MakeIdentity4x4();
			inst.wvpData->WorldInverseTranspose = MakeIdentity4x4();
		}

		inst.defaultSrvGpuHandle = srvHandle;
		return inst;
	}
}

ID3D12Device* ModelLoader::sDevice_ = nullptr;
ID3D12GraphicsCommandList* ModelLoader::sCommandList_ = nullptr;
D3D12_GPU_DESCRIPTOR_HANDLE ModelLoader::sDefaultTextureSrvHandleGPU_{};
std::unordered_map<std::string, std::shared_ptr<Model>> ModelLoader::sModelMap_{};

void Model::SetRenderState(BlendMode blendMode, bool doubleSided, bool alphaCutout) {
	for (auto& inst : instances) {
		inst.blendMode = blendMode;
		inst.doubleSided = doubleSided;
		inst.alphaCutout = alphaCutout;
	}
	for (auto& inst : mergedInstances) {
		inst.blendMode = blendMode;
		inst.doubleSided = doubleSided;
		inst.alphaCutout = alphaCutout;
	}
}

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

	InitializeSkinningBuffer(sDevice_, model);

	for (size_t meshIdx = 0; meshIdx < mData.meshes.size(); ++meshIdx) {
		const MeshData& mesh = mData.meshes[meshIdx];
		if (mesh.vertices.empty()) continue;

		D3D12_GPU_DESCRIPTOR_HANDLE srvHandle = sDefaultTextureSrvHandleGPU_;
		if (!mesh.material.embeddedTextureData.empty()) {
			D3D12_GPU_DESCRIPTOR_HANDLE handle = TextureManager::GetInstance()->LoadTextureFromMemoryAndCreateSRV(
				mesh.material.embeddedTextureKey,
				mesh.material.embeddedTextureData.data(),
				mesh.material.embeddedTextureData.size(),
				mesh.material.embeddedWidth,
				mesh.material.embeddedHeight,
				mesh.material.embeddedFormatHint
			);
			srvHandle = (handle.ptr != 0) ? handle : sDefaultTextureSrvHandleGPU_;
		}
		else {
			srvHandle = LoadTextureAndCreateSRV(mesh.material.textureFilePath);
		}

		std::string instName = !mesh.name.empty() ? mesh.name : ("Mesh_" + std::to_string(meshIdx));
		model->instances.push_back(CreateRenderInstance(sDevice_, sCommandList_, mesh.vertices, mesh.material, srvHandle, instName, mesh.materialName));
	}

	sModelMap_[key] = model;
	return model;
}

std::shared_ptr<Model> ModelLoader::LoadClusteredModel(
	const std::string& filePath,
	const std::string& modelName,
	ClusterPivotMode pivotMode,
	size_t maxClusters)
{
	(void)maxClusters; // 頂点埋め込み方式では上限統合を廃止し、1塊=1ピボットで完全分離する
	assert(sDevice_ && "ModelLoader::Initialize が呼ばれていません。");

	std::filesystem::path p(filePath);
	std::string dirPath = p.parent_path().generic_string();
	std::string fileName = p.filename().string();
	std::string normPath = p.lexically_normal().generic_string();
	std::string key = normPath + "#vspivot#" + std::to_string(static_cast<int>(pivotMode));

	auto it = sModelMap_.find(key);
	if (it != sModelMap_.end()) {
		return it->second;
	}

	auto model = std::make_shared<Model>();
	model->name = modelName.empty() ? p.stem().string() : modelName;
	model->sourcePath = normPath;

	ModelData mData = LoadModelFile(dirPath, fileName);
	model->skeleton = std::move(mData.skeleton);
	model->animations = std::move(mData.animations);
	model->hasSkinning = false;

	InitializeSkinningBuffer(sDevice_, model);

	for (size_t meshIdx = 0; meshIdx < mData.meshes.size(); ++meshIdx) {
		const MeshData& mesh = mData.meshes[meshIdx];
		if (mesh.vertices.empty()) continue;

		D3D12_GPU_DESCRIPTOR_HANDLE srvHandle = sDefaultTextureSrvHandleGPU_;
		if (!mesh.material.embeddedTextureData.empty()) {
			D3D12_GPU_DESCRIPTOR_HANDLE handle = TextureManager::GetInstance()->LoadTextureFromMemoryAndCreateSRV(
				mesh.material.embeddedTextureKey,
				mesh.material.embeddedTextureData.data(),
				mesh.material.embeddedTextureData.size(),
				mesh.material.embeddedWidth,
				mesh.material.embeddedHeight,
				mesh.material.embeddedFormatHint
			);
			srvHandle = (handle.ptr != 0) ? handle : sDefaultTextureSrvHandleGPU_;
		}
		else {
			srvHandle = LoadTextureAndCreateSRV(mesh.material.textureFilePath);
		}

		std::string baseName = !mesh.name.empty() ? mesh.name : model->name;

		// maxClusters = 0 で強制統合なし（全連結成分を個別ピボットとして取得）
		std::vector<TriCluster> islands = BuildSpatialClusters(mesh.vertices, 0);
		std::vector<VertexData> bakedVerts = mesh.vertices;

		for (const auto& island : islands) {
			const Vector3 pivot = ComputePivot(island.minP, island.maxP, pivotMode);
			model->foliagePivots.push_back(pivot);

			for (size_t triIdx : island.triIndices) {
				for (size_t k = 0; k < 3; ++k) {
					VertexData& v = bakedVerts[triIdx * 3 + k];
					v.boneIndices[0] = 0;
					v.boneIndices[1] = 0;
					v.boneIndices[2] = 0;
					v.boneIndices[3] = 0;
					v.boneWeights[0] = pivot.x;
					v.boneWeights[1] = pivot.y;
					v.boneWeights[2] = pivot.z;
					v.boneWeights[3] = 1.0f; // 頂点ピボット有効フラグ
				}
			}
		}

		RenderMeshInstance mergedInst = CreateRenderInstance(
			sDevice_, sCommandList_, bakedVerts, mesh.material, srvHandle, baseName + "_merged", mesh.materialName);
		mergedInst.useLocalMatrix = false;
		mergedInst.visible = true;
		model->mergedInstances.push_back(std::move(mergedInst));
	}

	model->useMergedDraw = true;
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