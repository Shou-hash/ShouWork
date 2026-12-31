#include "Engine/Base/DirectXCommon.h"
#include "Engine/Base/WinApp.h"
#include "Engine/Base/SrvManager.h"
#include "Engine/2d/DebugConsole.h"

#include <assimp/Importer.hpp>
#include <assimp/scene.h>
#include <assimp/postprocess.h>
#include <algorithm>
#include <cmath>
#include <functional>

// =========================================================
// 1. ユーティリティ関数の実装
// =========================================================
Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> CreateDescriptorHeap(
	ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE heapType, UINT numDescriptors, bool shadervisible)
{
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> descriptorHeap;

	D3D12_DESCRIPTOR_HEAP_DESC descriptorHeapDesc{};
	descriptorHeapDesc.Type = heapType;
	descriptorHeapDesc.NumDescriptors = numDescriptors;
	descriptorHeapDesc.Flags = shadervisible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
	HRESULT hr = device->CreateDescriptorHeap(&descriptorHeapDesc, IID_PPV_ARGS(&descriptorHeap));
	assert(SUCCEEDED(hr));
	return descriptorHeap;
}

void Log(std::ostream& os, const std::string& message)
{
	os << message << std::endl;
	OutputDebugStringA(message.c_str());
	if (auto* console = DebugConsole::GetInstance()) {
		console->AddLogAutoLevel(message, false);
	}
}

void Log(const std::string& message)
{
	OutputDebugStringA(message.c_str());
	if (auto* console = DebugConsole::GetInstance()) {
		console->AddLogAutoLevel(message, false);
	}
}

Microsoft::WRL::ComPtr<IDxcBlob> CompileShader(
	const std::wstring& filePath,
	const wchar_t* profile,
	IDxcUtils* dxcUtils,
	IDxcCompiler3* dxcCompiler,
	IDxcIncludeHandler* includeHandler)
{
	Log(ConvertString(std::format(L"Begin CompileShader, path:{}, profile:{}\n", filePath, profile)));

	Microsoft::WRL::ComPtr<IDxcBlobEncoding> shaderSource;
	HRESULT hr = dxcUtils->LoadFile(filePath.c_str(), nullptr, &shaderSource);
	if (FAILED(hr)) {
		Log(ConvertString(std::format(L"Failed LoadFile, path:{}, hr:0x{:08X}\n", filePath, static_cast<uint32_t>(hr))));
		assert(SUCCEEDED(hr));
	}

	Microsoft::WRL::ComPtr<IDxcBlob> shaderSourceBlob;
	shaderSourceBlob = shaderSource;

	DxcBuffer shaderSourceBuffer;
	shaderSourceBuffer.Ptr = shaderSourceBlob->GetBufferPointer();
	shaderSourceBuffer.Size = shaderSourceBlob->GetBufferSize();
	shaderSourceBuffer.Encoding = DXC_CP_UTF8;

	LPCWSTR arguments[] = {
		filePath.c_str(),
		L"-E", L"main",
		L"-T", profile,
		L"-Zi", L"-Qembed_debug",
		L"-Od",
		L"-Zpr",
	};

	Microsoft::WRL::ComPtr<IDxcResult> shaderResult;
	hr = dxcCompiler->Compile(&shaderSourceBuffer, arguments, _countof(arguments),
		includeHandler, IID_PPV_ARGS(&shaderResult));
	assert(SUCCEEDED(hr));

	Microsoft::WRL::ComPtr<IDxcBlobUtf8> shaderError;
	shaderResult->GetOutput(DXC_OUT_ERRORS, IID_PPV_ARGS(&shaderError), nullptr);
	if (shaderError != nullptr && shaderError->GetStringLength() != 0) {
		Log(shaderError->GetStringPointer());
		assert(false);
	}

	Microsoft::WRL::ComPtr<IDxcBlob> shaderBlob;
	hr = shaderResult->GetOutput(DXC_OUT_OBJECT, IID_PPV_ARGS(&shaderBlob), nullptr);
	assert(SUCCEEDED(hr));

	Log(ConvertString(std::format(L"Compile Succeeded, path:{}, profile:{}\n", filePath, profile)));

	shaderSource.Reset();
	shaderResult.Reset();

	return shaderBlob;
}

Microsoft::WRL::ComPtr<ID3D12Resource> CreateBufferResource(ID3D12Device* device, size_t sizeInBytes)
{
	D3D12_HEAP_PROPERTIES uploadHeapProperties{};
	uploadHeapProperties.Type = D3D12_HEAP_TYPE_UPLOAD;

	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
	resourceDesc.Width = sizeInBytes;
	resourceDesc.Height = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.MipLevels = 1;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;
	HRESULT hr = device->CreateCommittedResource(
		&uploadHeapProperties,
		D3D12_HEAP_FLAG_NONE,
		&resourceDesc,
		D3D12_RESOURCE_STATE_GENERIC_READ,
		nullptr,
		IID_PPV_ARGS(&resource)
	);
	assert(SUCCEEDED(hr));
	
	return resource;
}

DirectX::ScratchImage LoadTexture(const std::string& filePath)
{
	DirectX::ScratchImage image{};
	std::wstring filePathW = ConvertString(filePath);
	HRESULT hr = DirectX::LoadFromWICFile(
		filePathW.c_str(), DirectX::WIC_FLAGS_FORCE_SRGB, nullptr, image);
	assert(SUCCEEDED(hr));

	DirectX::ScratchImage mipImages{};
	hr = DirectX::GenerateMipMaps(
		image.GetImages(), image.GetImageCount(), image.GetMetadata(), DirectX::TEX_FILTER_SRGB, 0, mipImages);
	assert(SUCCEEDED(hr));

	return mipImages;
}

Microsoft::WRL::ComPtr<ID3D12Resource> CreateTextureResource(ID3D12Device* device, const DirectX::TexMetadata& metadata) {
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = UINT(metadata.width);
	resourceDesc.Height = UINT(metadata.height);
	resourceDesc.MipLevels = UINT16(metadata.mipLevels);
	resourceDesc.DepthOrArraySize = UINT16(metadata.arraySize);
	resourceDesc.Format = metadata.format;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION(metadata.dimension);

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;
	HRESULT hr = device->CreateCommittedResource(
		&heapProperties,
		D3D12_HEAP_FLAG_NONE,
		&resourceDesc,
		D3D12_RESOURCE_STATE_COPY_DEST,
		nullptr,
		IID_PPV_ARGS(&resource));
	assert(SUCCEEDED(hr));

	return resource;
}

Microsoft::WRL::ComPtr<ID3D12Resource> CreateDepthStenciTextureResource(ID3D12Device* device, int32_t width, int32_t height)
{
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	resourceDesc.Width = width;
	resourceDesc.Height = height;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.MipLevels = 1;
	resourceDesc.Format = DXGI_FORMAT_D32_FLOAT;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN;
	resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	Microsoft::WRL::ComPtr<ID3D12Resource> resource;
	HRESULT hr = device->CreateCommittedResource(
		&heapProperties,
		D3D12_HEAP_FLAG_NONE,
		&resourceDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE,
		nullptr,
		IID_PPV_ARGS(&resource)
	);
	assert(SUCCEEDED(hr));
	return resource;
}

D3D12_CPU_DESCRIPTOR_HANDLE GetCPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, uint32_t descriptorSize, uint32_t Index)
{
	D3D12_CPU_DESCRIPTOR_HANDLE handleCPU = descriptorHeap->GetCPUDescriptorHandleForHeapStart();
	handleCPU.ptr += descriptorSize * Index;
	return handleCPU;
}

D3D12_GPU_DESCRIPTOR_HANDLE GetGPUDescriptorHandle(ID3D12DescriptorHeap* descriptorHeap, uint32_t descriptorSize, uint32_t Index)
{
	D3D12_GPU_DESCRIPTOR_HANDLE handleGPU = descriptorHeap->GetGPUDescriptorHandleForHeapStart();
	handleGPU.ptr += descriptorSize * Index;
	return handleGPU;
}

namespace {
	Quaternion NormalizeQuat(const Quaternion& q) {
		float len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
		if (len <= 1e-6f) {
			return { 0.0f, 0.0f, 0.0f, 1.0f };
		}
		float inv = 1.0f / len;
		return { q.x * inv, q.y * inv, q.z * inv, q.w * inv };
	}

	// Assimp列ベクトル・右手系行列 -> 本エンジン行ベクトル・左手系(X反転)行列: S * M^T * S
	Matrix4x4 ConvertAiMatrixToLH(const aiMatrix4x4& src) {
		aiMatrix4x4 t = src;
		t.Transpose();

		Matrix4x4 result{};
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				float v = t[r][c];
				// 左からS、右からSを掛けるため (r==0) と (c==0) のいずれか一方のみ該当する要素の符号を反転
				if ((r == 0) != (c == 0)) {
					v = -v;
				}
				result.m[r][c] = v;
			}
		}
		return result;
	}

	Node ReadNode(const aiNode* node) {
		Node result;
		result.name = node->mName.C_Str();
		result.localMatrix = ConvertAiMatrixToLH(node->mTransformation);

		aiVector3D aiScale, aiTranslate;
		aiQuaternion aiRotate;
		node->mTransformation.Decompose(aiScale, aiRotate, aiTranslate);

		result.transform.scale = { aiScale.x, aiScale.y, aiScale.z };
		// X反転鏡映下でのクォータニオン変換: (x, -y, -z, w)
		result.transform.rotate = NormalizeQuat({ aiRotate.x, -aiRotate.y, -aiRotate.z, aiRotate.w });
		result.transform.translate = { -aiTranslate.x, aiTranslate.y, aiTranslate.z };

		result.children.resize(node->mNumChildren);
		for (uint32_t i = 0; i < node->mNumChildren; ++i) {
			result.children[i] = ReadNode(node->mChildren[i]);
		}
		return result;
	}

	int32_t BuildSkeletonJoint(const Node& node, std::optional<int32_t> parent, Skeleton& outSkeleton) {
		Joint joint;
		joint.name = node.name;
		joint.transform = node.transform;
		joint.localMatrix = node.localMatrix;
		joint.skeletonSpaceMatrix = MakeIdentity4x4();
		joint.inverseBindPoseMatrix = MakeIdentity4x4();
		joint.index = static_cast<int32_t>(outSkeleton.joints.size());
		joint.parent = parent;

		outSkeleton.joints.push_back(joint);
		outSkeleton.jointMap[joint.name] = joint.index;

		// push_back後の再確保を避けるためインデックス経由でchildrenを追加
		for (const Node& child : node.children) {
			int32_t childIndex = BuildSkeletonJoint(child, joint.index, outSkeleton);
			outSkeleton.joints[joint.index].children.push_back(childIndex);
		}
		return joint.index;
	}

	Skeleton CreateSkeletonFromNode(const Node& rootNode) {
		Skeleton skeleton;
		skeleton.root = BuildSkeletonJoint(rootNode, std::nullopt, skeleton);
		return skeleton;
	}
}

ModelData LoadModelFile(const std::string& directoryPath, const std::string& fileName)
{
	ModelData modelData;

	Assimp::Importer importer;
	std::filesystem::path fullPath = directoryPath.empty()
		? std::filesystem::path(fileName)
		: (std::filesystem::path(directoryPath) / fileName);
	std::string filePath = fullPath.generic_string();
	std::filesystem::path baseDir = fullPath.parent_path();

	const aiScene* scene = importer.ReadFile(
		filePath.c_str(),
		aiProcess_FlipWindingOrder | aiProcess_FlipUVs | aiProcess_Triangulate | aiProcess_GenNormals | aiProcess_LimitBoneWeights
	);

	if (!scene || !scene->HasMeshes()) {
		Log("Error: Failed to load model file with Assimp: " + filePath + " (" + importer.GetErrorString() + ")\n");
		assert(false && "Assimp failed to load model file.");
		return modelData;
	}

	// 1. ノード階層 & スケルトン構築
	if (scene->mRootNode) {
		modelData.rootNode = ReadNode(scene->mRootNode);
		modelData.skeleton = CreateSkeletonFromNode(modelData.rootNode);
	}

	auto extractMaterial = [&](uint32_t materialIndex) -> MaterialData {
		MaterialData matData{};
		if (materialIndex >= scene->mNumMaterials) {
			return matData;
		}
		aiMaterial* material = scene->mMaterials[materialIndex];

		// ベースカラー取得 (glTF PBR優先 -> Diffuseへフォールバック)
		aiColor4D color(1.0f, 1.0f, 1.0f, 1.0f);
		if (material->Get(AI_MATKEY_BASE_COLOR, color) == AI_SUCCESS ||
			material->Get(AI_MATKEY_COLOR_DIFFUSE, color) == AI_SUCCESS) {
			matData.baseColor = { color.r, color.g, color.b, color.a };
		}

		// テクスチャ取得 (glTF BASE_COLOR優先 -> DIFFUSEへフォールバック)
		aiString textureFilePath;
		bool hasTexture = false;
		if (material->GetTextureCount(aiTextureType_BASE_COLOR) > 0 &&
			material->GetTexture(aiTextureType_BASE_COLOR, 0, &textureFilePath) == AI_SUCCESS) {
			hasTexture = true;
		}
		else if (material->GetTextureCount(aiTextureType_DIFFUSE) > 0 &&
			material->GetTexture(aiTextureType_DIFFUSE, 0, &textureFilePath) == AI_SUCCESS) {
			hasTexture = true;
		}

		if (hasTexture) {
			const aiTexture* embeddedTex = scene->GetEmbeddedTexture(textureFilePath.C_Str());
			if (embeddedTex) {
				matData.embeddedTextureKey = filePath + "#" + textureFilePath.C_Str();
				if (embeddedTex->mHeight == 0) {
					const auto* bytes = reinterpret_cast<const uint8_t*>(embeddedTex->pcData);
					matData.embeddedTextureData.assign(bytes, bytes + embeddedTex->mWidth);
					matData.embeddedFormatHint = embeddedTex->achFormatHint;
				}
				else {
					matData.embeddedWidth = embeddedTex->mWidth;
					matData.embeddedHeight = embeddedTex->mHeight;
					const size_t pixelCount = static_cast<size_t>(embeddedTex->mWidth) * embeddedTex->mHeight;
					matData.embeddedTextureData.resize(pixelCount * 4);
					for (size_t i = 0; i < pixelCount; ++i) {
						const aiTexel& t = embeddedTex->pcData[i];
						matData.embeddedTextureData[i * 4 + 0] = t.r;
						matData.embeddedTextureData[i * 4 + 1] = t.g;
						matData.embeddedTextureData[i * 4 + 2] = t.b;
						matData.embeddedTextureData[i * 4 + 3] = t.a;
					}
				}
			}
			else {
				std::filesystem::path rawPath(textureFilePath.C_Str());
				std::filesystem::path resolvedPath = (baseDir / rawPath).lexically_normal();

				std::error_code ec;
				if (!std::filesystem::exists(resolvedPath, ec) || ec) {
					std::filesystem::path fallbackPath = (baseDir / rawPath.filename()).lexically_normal();
					if (std::filesystem::exists(fallbackPath, ec) && !ec) {
						resolvedPath = fallbackPath;
					}
					else {
						std::filesystem::path texDirPath = (baseDir / "textures" / rawPath.filename()).lexically_normal();
						if (std::filesystem::exists(texDirPath, ec) && !ec) {
							resolvedPath = texDirPath;
						}
					}
				}
				matData.textureFilePath = resolvedPath.generic_string();
			}
		}

		return matData;
		};

	auto appendMesh = [&](aiMesh* mesh, const aiMatrix4x4& globalTransform) {
		MeshData meshData;
		const bool hasBones = mesh->HasBones();
		meshData.hasSkinning = hasBones;
		if (hasBones) {
			modelData.hasSkinning = true;
		}

		// ボーンウェイト収集（スキニングメッシュはメッシュローカル空間のまま保持し、ジョイント行列で変形）
		struct Influence { int32_t jointIndex; float weight; };
		std::vector<std::vector<Influence>> vertexInfluences;
		if (hasBones) {
			vertexInfluences.resize(mesh->mNumVertices);
			for (uint32_t boneIndex = 0; boneIndex < mesh->mNumBones; ++boneIndex) {
				const aiBone* bone = mesh->mBones[boneIndex];
				std::string jointName = bone->mName.C_Str();
				Matrix4x4 inverseBindPose = ConvertAiMatrixToLH(bone->mOffsetMatrix);

				JointWeightData& jointWeightData = modelData.skinClusterData[jointName];
				jointWeightData.inverseBindPoseMatrix = inverseBindPose;

				auto it = modelData.skeleton.jointMap.find(jointName);
				if (it == modelData.skeleton.jointMap.end()) {
					continue;
				}
				int32_t jointIndex = it->second;
				if (jointIndex < static_cast<int32_t>(modelData.skeleton.joints.size())) {
					modelData.skeleton.joints[jointIndex].inverseBindPoseMatrix = inverseBindPose;
				}

				if (jointIndex >= static_cast<int32_t>(kMaxBones)) {
					Log("Warning: Joint index exceeds kMaxBones(256): " + jointName + "\n");
					continue;
				}

				for (uint32_t wIdx = 0; wIdx < bone->mNumWeights; ++wIdx) {
					const aiVertexWeight& vw = bone->mWeights[wIdx];
					if (vw.mWeight > 0.0f && vw.mVertexId < mesh->mNumVertices) {
						jointWeightData.vertexWeights.push_back({ vw.mWeight, vw.mVertexId });
						vertexInfluences[vw.mVertexId].push_back({ jointIndex, vw.mWeight });
					}
				}
			}

			// 頂点ごとにウェイト降順ソートして上位4本に絞り正規化
			for (auto& list : vertexInfluences) {
				std::sort(list.begin(), list.end(), [](const Influence& a, const Influence& b) {
					return a.weight > b.weight;
					});
				if (list.size() > 4) {
					list.resize(4);
				}
				float sum = 0.0f;
				for (const auto& inf : list) {
					sum += inf.weight;
				}
				if (sum > 1e-6f) {
					for (auto& inf : list) {
						inf.weight /= sum;
					}
				}
			}
		}

		const aiMatrix4x4 effectiveTransform = hasBones ? aiMatrix4x4() : globalTransform;
		const float det = effectiveTransform.Determinant();
		const bool isMirrored = (det < 0.0f);
		aiMatrix3x3 normalMatrix(effectiveTransform);
		if (std::abs(det) > 1e-6f) {
			normalMatrix.Inverse().Transpose();
		}

		for (uint32_t faceIndex = 0; faceIndex < mesh->mNumFaces; ++faceIndex) {
			const aiFace& face = mesh->mFaces[faceIndex];
			if (face.mNumIndices != 3) { continue; }

			for (uint32_t i = 0; i < 3; ++i) {
				const uint32_t element = isMirrored ? (2 - i) : i;
				const uint32_t vertexIndex = face.mIndices[element];

				const aiVector3D pos = effectiveTransform * mesh->mVertices[vertexIndex];
				VertexData vertex{};
				// 右手系(OBJ/glTF) -> 左手系(DirectX) のため X 成分を反転
				vertex.position = { -pos.x, pos.y, pos.z, 1.0f };

				if (mesh->HasNormals()) {
					aiVector3D n = normalMatrix * mesh->mNormals[vertexIndex];
					if (n.SquareLength() > 1e-12f) {
						n.Normalize();
					}
					vertex.normal = { -n.x, n.y, n.z };
				}
				else {
					vertex.normal = { 0.0f, 0.0f, -1.0f };
				}

				if (mesh->HasTextureCoords(0)) {
					const aiVector3D& texcoord = mesh->mTextureCoords[0][vertexIndex];
					vertex.u = texcoord.x;
					vertex.v = texcoord.y;
				}
				else {
					vertex.u = 0.0f;
					vertex.v = 0.0f;
				}

				if (hasBones && vertexIndex < vertexInfluences.size()) {
					const auto& list = vertexInfluences[vertexIndex];
					for (size_t k = 0; k < list.size() && k < 4; ++k) {
						vertex.boneIndices[k] = list[k].jointIndex;
						vertex.boneWeights[k] = list[k].weight;
					}
				}

				meshData.vertices.push_back(vertex);
				modelData.vertices.push_back(vertex);
			}
		}

		meshData.name = mesh->mName.C_Str();
		meshData.material = extractMaterial(mesh->mMaterialIndex);

		if (mesh->mMaterialIndex < scene->mNumMaterials) {
			aiString matName;
			if (scene->mMaterials[mesh->mMaterialIndex]->Get(AI_MATKEY_NAME, matName) == AI_SUCCESS) {
				meshData.materialName = matName.C_Str();
			}
		}

		if (modelData.material.textureFilePath.empty() && modelData.material.embeddedTextureData.empty()) {
			modelData.material = meshData.material;
		}

		if (!meshData.vertices.empty()) {
			modelData.meshes.push_back(std::move(meshData));
		}
		};

	// 2. ノード階層を再帰走査してメッシュを構築
	std::function<void(const aiNode*, const aiMatrix4x4&)> processNode =
		[&](const aiNode* node, const aiMatrix4x4& parentTransform) {
		aiMatrix4x4 globalTransform = parentTransform * node->mTransformation;
		for (uint32_t i = 0; i < node->mNumMeshes; ++i) {
			appendMesh(scene->mMeshes[node->mMeshes[i]], globalTransform);
		}
		for (uint32_t i = 0; i < node->mNumChildren; ++i) {
			processNode(node->mChildren[i], globalTransform);
		}
		};

	if (scene->mRootNode) {
		processNode(scene->mRootNode, aiMatrix4x4());
	}

	if (modelData.meshes.empty()) {
		aiMatrix4x4 identityMat;
		for (uint32_t meshIndex = 0; meshIndex < scene->mNumMeshes; ++meshIndex) {
			appendMesh(scene->mMeshes[meshIndex], identityMat);
		}
	}

	// 3. アニメーション解析
	for (uint32_t animIdx = 0; animIdx < scene->mNumAnimations; ++animIdx) {
		const aiAnimation* aiAnim = scene->mAnimations[animIdx];
		Animation anim;
		anim.name = (aiAnim->mName.length > 0) ? aiAnim->mName.C_Str() : ("Anim_" + std::to_string(animIdx));
		const double ticksPerSecond = (aiAnim->mTicksPerSecond != 0.0) ? aiAnim->mTicksPerSecond : 25.0;
		anim.duration = static_cast<float>(aiAnim->mDuration / ticksPerSecond);

		for (uint32_t chIdx = 0; chIdx < aiAnim->mNumChannels; ++chIdx) {
			const aiNodeAnim* nodeAnim = aiAnim->mChannels[chIdx];
			NodeAnimation& dst = anim.nodeAnimations[nodeAnim->mNodeName.C_Str()];

			dst.translate.keyframes.reserve(nodeAnim->mNumPositionKeys);
			for (uint32_t k = 0; k < nodeAnim->mNumPositionKeys; ++k) {
				const aiVectorKey& key = nodeAnim->mPositionKeys[k];
				dst.translate.keyframes.push_back({
					static_cast<float>(key.mTime / ticksPerSecond),
					{ -key.mValue.x, key.mValue.y, key.mValue.z }
					});
			}

			dst.rotate.keyframes.reserve(nodeAnim->mNumRotationKeys);
			for (uint32_t k = 0; k < nodeAnim->mNumRotationKeys; ++k) {
				const aiQuatKey& key = nodeAnim->mRotationKeys[k];
				dst.rotate.keyframes.push_back({
					static_cast<float>(key.mTime / ticksPerSecond),
					NormalizeQuat({ key.mValue.x, -key.mValue.y, -key.mValue.z, key.mValue.w })
					});
			}

			dst.scale.keyframes.reserve(nodeAnim->mNumScalingKeys);
			for (uint32_t k = 0; k < nodeAnim->mNumScalingKeys; ++k) {
				const aiVectorKey& key = nodeAnim->mScalingKeys[k];
				dst.scale.keyframes.push_back({
					static_cast<float>(key.mTime / ticksPerSecond),
					{ key.mValue.x, key.mValue.y, key.mValue.z }
					});
			}
		}

		modelData.animations.push_back(std::move(anim));
	}

	return modelData;
}

ModelData LoadObjFile(const std::string& directoryPath, const std::string& fileName)
{
	return LoadModelFile(directoryPath, fileName);
}

MaterialData LoadMaterialTemplateFile(const std::string& directoryPath, const std::string& fileName)
{
	MaterialData materialData;
	std::string line;
	std::ifstream file(directoryPath + "/" + fileName);

	if (!file.is_open())
	{
		Log("Warning: Failed to open MTL file: " + directoryPath + "/" + fileName + "\n");
		return materialData;
	}

	while (std::getline(file, line))
	{
		std::string identifier;
		std::istringstream s(line);
		s >> identifier;

		if (identifier == "map_Kd")
		{
			std::string textureFileName;
			s >> textureFileName;
			materialData.textureFilePath = directoryPath + "/" + textureFileName;
			break;
		}
	}
	return materialData;
}

Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureData(
	Microsoft::WRL::ComPtr<ID3D12Resource> texture,
	const DirectX::ScratchImage& mipImages,
	ID3D12Device* device,
	ID3D12GraphicsCommandList* commandList)
{
	std::vector<D3D12_SUBRESOURCE_DATA> subresources;
	DirectX::PrepareUpload(device, mipImages.GetImages(), mipImages.GetImageCount(), mipImages.GetMetadata(), subresources);

	uint64_t intermediateSize = GetRequiredIntermediateSize(texture.Get(), 0, UINT(subresources.size()));
	Microsoft::WRL::ComPtr<ID3D12Resource> intermediateResource = CreateBufferResource(device, intermediateSize);

	UpdateSubresources(commandList, texture.Get(), intermediateResource.Get(), 0, 0, UINT(subresources.size()), subresources.data());

	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Flags = D3D12_RESOURCE_BARRIER_FLAG_NONE;
	barrier.Transition.pResource = texture.Get();
	barrier.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_GENERIC_READ;
	commandList->ResourceBarrier(1, &barrier);

	return intermediateResource;
}

// =========================================================
// 2. 【条件1】DirectX12 基盤クラスの実装
// =========================================================
void DirectXCommon::Initialize(WinApp* winApp) {
	InitializeFixFPS();

	InitializeDevice();
	InitializeCommand();
	InitializeSwapChain(winApp);
	InitializeRenderTargets();
	InitializeDepthBuffer(winApp);
	InitializeFence();
}

void DirectXCommon::InitializeDevice() {
#ifdef _DEBUG
	Microsoft::WRL::ComPtr<ID3D12Debug1> debugController;
	if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController)))) {
		debugController->EnableDebugLayer();
		debugController->SetEnableGPUBasedValidation(TRUE);
	}
#endif

	HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&dxgiFactory_));
	assert(SUCCEEDED(hr));

	Microsoft::WRL::ComPtr<IDXGIAdapter4> useAdapter;
	for (UINT i = 0; dxgiFactory_->EnumAdapterByGpuPreference(i,
		DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&useAdapter)) != DXGI_ERROR_NOT_FOUND; ++i) {
		DXGI_ADAPTER_DESC3 adapterDesc{};
		hr = useAdapter->GetDesc3(&adapterDesc);
		assert(SUCCEEDED(hr));

		if (!(adapterDesc.Flags & DXGI_ADAPTER_FLAG3_SOFTWARE)) {
			break;
		}
		useAdapter = nullptr;
	}
	assert(useAdapter != nullptr);

	D3D_FEATURE_LEVEL featureLevels[] = { D3D_FEATURE_LEVEL_12_2, D3D_FEATURE_LEVEL_12_1, D3D_FEATURE_LEVEL_12_0 };
	for (size_t i = 0; i < _countof(featureLevels); ++i) {
		hr = D3D12CreateDevice(useAdapter.Get(), featureLevels[i], IID_PPV_ARGS(&device_));
		if (SUCCEEDED(hr)) break;
	}
	assert(device_ != nullptr);
}

void DirectXCommon::InitializeCommand() {
	D3D12_COMMAND_QUEUE_DESC commandQueueDesc{};
	HRESULT hr = device_->CreateCommandQueue(&commandQueueDesc, IID_PPV_ARGS(&commandQueue_));
	assert(SUCCEEDED(hr));

	hr = device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&commandAllocator_));
	assert(SUCCEEDED(hr));

	hr = device_->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, commandAllocator_.Get(), nullptr, IID_PPV_ARGS(&commandList_));
	assert(SUCCEEDED(hr));
}

void DirectXCommon::InitializeSwapChain(WinApp* winApp) {
	DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
	swapChainDesc.Width = WinApp::kWindowWidth;
	swapChainDesc.Height = WinApp::kWindowHeight;
	swapChainDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
	swapChainDesc.SampleDesc.Count = 1;
	swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
	swapChainDesc.BufferCount = 2;
	swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

	Microsoft::WRL::ComPtr<IDXGISwapChain1> swapChain1;
	HRESULT hr = dxgiFactory_->CreateSwapChainForHwnd(
		commandQueue_.Get(),
		winApp->GetHwnd(),
		&swapChainDesc,
		nullptr,
		nullptr,
		&swapChain1
	);
	assert(SUCCEEDED(hr));
	hr = swapChain1.As(&swapChain_);
	assert(SUCCEEDED(hr));

	// Alt+Enter による予期せぬフルスクリーン化（Multi-Viewportとの競合）を防止
	dxgiFactory_->MakeWindowAssociation(winApp->GetHwnd(), DXGI_MWA_NO_ALT_ENTER);
}

void DirectXCommon::InitializeRenderTargets() {
	descriptorSize_ = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	// SwapChain用(2) + オフスクリーンScene用(1) = 計3個確保
	rtvDescriptorHeap_ = CreateDescriptorHeap(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3, false);
	srvDescriptorHeap_ = CreateDescriptorHeap(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 128, true);

	for (UINT i = 0; i < 2; ++i) {
		HRESULT hr = swapChain_->GetBuffer(i, IID_PPV_ARGS(&swapChainResources_[i]));
		assert(SUCCEEDED(hr));

		D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
		rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;

		rtvHandles_[i] = GetCPUDescriptorHandle(rtvDescriptorHeap_.Get(), device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV), i);
		device_->CreateRenderTargetView(swapChainResources_[i].Get(), &rtvDesc, rtvHandles_[i]);
	}
}

void DirectXCommon::InitializeDepthBuffer(WinApp* winApp) {
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = WinApp::kWindowWidth;
	resourceDesc.Height = WinApp::kWindowHeight;
	resourceDesc.MipLevels = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_CLEAR_VALUE depthClearValue{};
	depthClearValue.DepthStencil.Depth = 1.0f;
	depthClearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;

	HRESULT hr = device_->CreateCommittedResource(
		&heapProperties, D3D12_HEAP_FLAG_NONE, &resourceDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClearValue, IID_PPV_ARGS(&depthStencilResource_));
	assert(SUCCEEDED(hr));

	// メイン用(1) + オフスクリーンScene用(1) = 計2個確保
	dsvDescriptorHeap_ = CreateDescriptorHeap(device_.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 2, false);
	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
	dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	device_->CreateDepthStencilView(depthStencilResource_.Get(), &dsvDesc, dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart());
}

void DirectXCommon::InitializeFence() {
	HRESULT hr = device_->CreateFence(fenceValue_, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_));
	assert(SUCCEEDED(hr));
	fenceEvent_ = CreateEvent(NULL, FALSE, FALSE, NULL);
	assert(fenceEvent_ != nullptr);
}

// 【条件2】描画前処理関数
void DirectXCommon::PreDraw() {
	UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	commandList_->ResourceBarrier(1, &barrier);

	D3D12_CPU_DESCRIPTOR_HANDLE dsvHandle = dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart();
	commandList_->OMSetRenderTargets(1, &rtvHandles_[backBufferIndex], false, &dsvHandle);

	float clearColor[] = { 0.1f, 0.25f, 0.5f, 1.0f };
	commandList_->ClearRenderTargetView(rtvHandles_[backBufferIndex], clearColor, 0, nullptr);
	commandList_->ClearDepthStencilView(dsvHandle, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);

	D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<float>(backBufferWidth_), static_cast<float>(backBufferHeight_), 0.0f, 1.0f };
	D3D12_RECT scissorRect{ 0, 0, static_cast<LONG>(backBufferWidth_), static_cast<LONG>(backBufferHeight_) };

	commandList_->RSSetViewports(1, &viewport);
	commandList_->RSSetScissorRects(1, &scissorRect);

	ID3D12DescriptorHeap* descriptorHeaps[] = { srvDescriptorHeap_.Get() };
	commandList_->SetDescriptorHeaps(1, descriptorHeaps);
	commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

// 【条件2】描画後処理関数
void DirectXCommon::PostDraw() {
	UINT backBufferIndex = swapChain_->GetCurrentBackBufferIndex();

	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = swapChainResources_[backBufferIndex].Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
	commandList_->ResourceBarrier(1, &barrier);

	HRESULT hr = commandList_->Close();
	assert(SUCCEEDED(hr));

	ID3D12CommandList* commandLists[] = { commandList_.Get() };
	commandQueue_->ExecuteCommandLists(1, commandLists);

	swapChain_->Present(1, 0);

	fenceValue_++;
	commandQueue_->Signal(fence_.Get(), fenceValue_);

	if (fence_->GetCompletedValue() < fenceValue_) {
		fence_->SetEventOnCompletion(fenceValue_, fenceEvent_);
		WaitForSingleObject(fenceEvent_, INFINITE);
	}

	UpdateFixFPS(); // 【条件5】60FPS固定制御

	hr = commandAllocator_->Reset();
	assert(SUCCEEDED(hr));
	hr = commandList_->Reset(commandAllocator_.Get(), nullptr);
	assert(SUCCEEDED(hr));
}

// 【条件5】60FPS固定処理の実装
void DirectXCommon::InitializeFixFPS() {
	reference_ = std::chrono::steady_clock::now();
}

void DirectXCommon::UpdateFixFPS() {
	const std::chrono::microseconds kMinTime(uint64_t(1000000.0f / 60.0f));
	// 60Hz のモニターでは垂直同期だけで 1/60 秒になる。わずかに早いだけなら待たず、次の同期を逃さないようにする
	const std::chrono::microseconds kMinCheckTime(uint64_t(1000000.0f / 65.0f));
	std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
	std::chrono::microseconds elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - reference_);

	if (elapsed < kMinCheckTime) {
		while (std::chrono::steady_clock::now() - reference_ < kMinTime) {
			std::this_thread::yield(); // sleep_for は最大で約15ms余分に眠ることがあり、コマ落ちの原因になる
		}
	}
	reference_ = std::chrono::steady_clock::now();
}

void DirectXCommon::InitializeSceneRenderTarget(SrvManager* srvManager) {
	// 1. オフスクリーンカラーテクスチャ作成（HDR）
	D3D12_RESOURCE_DESC texDesc{};
	texDesc.Width = WinApp::kWindowWidth;
	texDesc.Height = WinApp::kWindowHeight;
	texDesc.MipLevels = 1;
	texDesc.DepthOrArraySize = 1;
	texDesc.Format = kSceneColorFormat;
	texDesc.SampleDesc.Count = 1;
	texDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	texDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;

	D3D12_HEAP_PROPERTIES heapProps{};
	heapProps.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_CLEAR_VALUE clearValue{};
	clearValue.Format = kSceneColorFormat;
	clearValue.Color[0] = 0.1f;
	clearValue.Color[1] = 0.25f;
	clearValue.Color[2] = 0.5f;
	clearValue.Color[3] = 1.0f;

	HRESULT hr = device_->CreateCommittedResource(
		&heapProps,
		D3D12_HEAP_FLAG_NONE,
		&texDesc,
		D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
		&clearValue,
		IID_PPV_ARGS(&sceneRenderTarget_));
	assert(SUCCEEDED(hr));

	// RTV作成（インデックス2）
	UINT rtvInc = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	sceneRtvHandle_ = GetCPUDescriptorHandle(rtvDescriptorHeap_.Get(), rtvInc, 2);
	D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
	rtvDesc.Format = kSceneColorFormat;
	rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
	device_->CreateRenderTargetView(sceneRenderTarget_.Get(), &rtvDesc, sceneRtvHandle_);

	// SRV作成（SrvManagerのヒープから確保してImGui::Imageで使えるようにする）
	sceneSrvIndex_ = srvManager->Allocate();
	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc{};
	srvDesc.Format = kSceneColorFormat;
	srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = 1;
	device_->CreateShaderResourceView(sceneRenderTarget_.Get(), &srvDesc, srvManager->GetCPUDescriptorHandle(sceneSrvIndex_));
	sceneSrvHandleGPU_ = srvManager->GetGPUDescriptorHandle(sceneSrvIndex_);

	// 2. オフスクリーン用深度バッファ作成（インデックス1）
	D3D12_RESOURCE_DESC depthDesc{};
	depthDesc.Width = WinApp::kWindowWidth;
	depthDesc.Height = WinApp::kWindowHeight;
	depthDesc.MipLevels = 1;
	depthDesc.DepthOrArraySize = 1;
	depthDesc.Format = DXGI_FORMAT_R24G8_TYPELESS; // DSV と SRV の両方で使う
	depthDesc.SampleDesc.Count = 1;
	depthDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	depthDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_CLEAR_VALUE depthClear{};
	depthClear.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	depthClear.DepthStencil.Depth = 1.0f;

	hr = device_->CreateCommittedResource(
		&heapProps,
		D3D12_HEAP_FLAG_NONE,
		&depthDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE,
		&depthClear,
		IID_PPV_ARGS(&sceneDepthResource_));
	assert(SUCCEEDED(hr));

	UINT dsvInc = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_DSV);
	sceneDsvHandle_ = GetCPUDescriptorHandle(dsvDescriptorHeap_.Get(), dsvInc, 1);
	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
	dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	device_->CreateDepthStencilView(sceneDepthResource_.Get(), &dsvDesc, sceneDsvHandle_);

	const uint32_t depthSrvIndex = srvManager->Allocate();
	srvManager->CreateSRVforTexture2D(depthSrvIndex, sceneDepthResource_.Get(), DXGI_FORMAT_R24_UNORM_X8_TYPELESS, 1);
	sceneDepthSrvHandleGPU_ = srvManager->GetGPUDescriptorHandle(depthSrvIndex);
}

void DirectXCommon::BindSceneRenderTarget() {
	commandList_->OMSetRenderTargets(1, &sceneRtvHandle_, false, &sceneDsvHandle_);

	D3D12_VIEWPORT viewport{ 0.0f, 0.0f, static_cast<float>(WinApp::kWindowWidth), static_cast<float>(WinApp::kWindowHeight), 0.0f, 1.0f };
	D3D12_RECT scissorRect{ 0, 0, WinApp::kWindowWidth, WinApp::kWindowHeight };
	commandList_->RSSetViewports(1, &viewport);
	commandList_->RSSetScissorRects(1, &scissorRect);
}

void DirectXCommon::BeginSceneDepthRead() {
	const auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
		sceneDepthResource_.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
	commandList_->ResourceBarrier(1, &barrier);
	commandList_->OMSetRenderTargets(1, &sceneRtvHandle_, false, nullptr);
}

void DirectXCommon::EndSceneDepthRead() {
	const auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(
		sceneDepthResource_.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
	commandList_->ResourceBarrier(1, &barrier);
	BindSceneRenderTarget();
}

void DirectXCommon::PreDrawScene() {
	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = sceneRenderTarget_.Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
	commandList_->ResourceBarrier(1, &barrier);

	BindSceneRenderTarget();

	float clearColor[] = { 0.1f, 0.25f, 0.5f, 1.0f };
	commandList_->ClearRenderTargetView(sceneRtvHandle_, clearColor, 0, nullptr);
	commandList_->ClearDepthStencilView(sceneDsvHandle_, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
	commandList_->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
}

void DirectXCommon::PostDrawScene() {
	D3D12_RESOURCE_BARRIER barrier{};
	barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
	barrier.Transition.pResource = sceneRenderTarget_.Get();
	barrier.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET;
	barrier.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
	commandList_->ResourceBarrier(1, &barrier);
}

void DirectXCommon::WaitForGPU() {
	if (!commandQueue_ || !fence_ || !fenceEvent_) {
		return;
	}
	fenceValue_++;
	commandQueue_->Signal(fence_.Get(), fenceValue_);
	if (fence_->GetCompletedValue() < fenceValue_) {
		fence_->SetEventOnCompletion(fenceValue_, fenceEvent_);
		WaitForSingleObject(fenceEvent_, INFINITE);
	}
}

void DirectXCommon::ResizeSwapChain(uint32_t width, uint32_t height) {
	if (width == 0 || height == 0 || (width == backBufferWidth_ && height == backBufferHeight_)) {
		return;
	}

	WaitForGPU();

	// 既存バックバッファを解放してからリサイズ
	for (UINT i = 0; i < 2; ++i) {
		swapChainResources_[i].Reset();
	}

	HRESULT hr = swapChain_->ResizeBuffers(2, width, height, DXGI_FORMAT_R8G8B8A8_UNORM, 0);
	assert(SUCCEEDED(hr));

	backBufferWidth_ = width;
	backBufferHeight_ = height;

	UINT rtvInc = device_->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
	for (UINT i = 0; i < 2; ++i) {
		hr = swapChain_->GetBuffer(i, IID_PPV_ARGS(&swapChainResources_[i]));
		assert(SUCCEEDED(hr));

		D3D12_RENDER_TARGET_VIEW_DESC rtvDesc{};
		rtvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
		rtvDesc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
		rtvHandles_[i] = GetCPUDescriptorHandle(rtvDescriptorHeap_.Get(), rtvInc, i);
		device_->CreateRenderTargetView(swapChainResources_[i].Get(), &rtvDesc, rtvHandles_[i]);
	}

	// メイン用深度バッファを再生成
	depthStencilResource_.Reset();
	D3D12_RESOURCE_DESC resourceDesc{};
	resourceDesc.Width = width;
	resourceDesc.Height = height;
	resourceDesc.MipLevels = 1;
	resourceDesc.DepthOrArraySize = 1;
	resourceDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	resourceDesc.SampleDesc.Count = 1;
	resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
	resourceDesc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;

	D3D12_HEAP_PROPERTIES heapProperties{};
	heapProperties.Type = D3D12_HEAP_TYPE_DEFAULT;

	D3D12_CLEAR_VALUE depthClearValue{};
	depthClearValue.DepthStencil.Depth = 1.0f;
	depthClearValue.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;

	hr = device_->CreateCommittedResource(
		&heapProperties, D3D12_HEAP_FLAG_NONE, &resourceDesc,
		D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClearValue, IID_PPV_ARGS(&depthStencilResource_));
	assert(SUCCEEDED(hr));

	D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc{};
	dsvDesc.Format = DXGI_FORMAT_D24_UNORM_S8_UINT;
	dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
	device_->CreateDepthStencilView(depthStencilResource_.Get(), &dsvDesc, dsvDescriptorHeap_->GetCPUDescriptorHandleForHeapStart());
}

void DirectXCommon::Finalize() {
	WaitForGPU();
	if (fenceEvent_) {
		CloseHandle(fenceEvent_);
		fenceEvent_ = nullptr;
	}
}