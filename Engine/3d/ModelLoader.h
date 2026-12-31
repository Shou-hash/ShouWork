#pragma once
#include "Engine/Base/Common.h"
#include "Engine/Base/BlendManager.h"
#include "Engine/2d/TextureManager.h"
#include <d3d12.h>
#include <wrl.h>
#include <string>
#include <vector>
#include <memory>
#include <filesystem>
#include <unordered_map>

class DebugCamera;

enum class ClusterPivotMode {
	Bottom, // minY (幹・低木：地面から上へ伸びる)
	Center, // centerY (葉芯・樹冠：枝の中心から広がる)
	Top,    // maxY (垂れ蔓：上端から下へ垂れる)
};

struct RenderMeshInstance {
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexResource = nullptr;    // CPU から読み書きできる元データ（転送元・当たり判定の作成用）
	Microsoft::WRL::ComPtr<ID3D12Resource> vertexGpuResource = nullptr; // 描画に使う GPU 専用メモリ上のコピー
	D3D12_VERTEX_BUFFER_VIEW vertexBufferView{};
	UINT vertexCount = 0;
	Microsoft::WRL::ComPtr<ID3D12Resource> materialResource = nullptr;
	Material* materialData = nullptr;
	Microsoft::WRL::ComPtr<ID3D12Resource> wvpResource = nullptr;
	TransformationMatrix* wvpData = nullptr;

	struct Transform transform = { {1.0f, 1.0f, 1.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f} };
	Vector3 uvScale = { 1.0f, 1.0f, 1.0f };
	Vector3 uvRotate = { 0.0f, 0.0f, 0.0f };
	Vector3 uvTranslate = { 0.0f, 0.0f, 0.0f };

	float uiUVScale[2] = { 1.0f, 1.0f };
	float uiUVRotate = 0.0f;
	float uiUVTranslate[2] = { 0.0f, 0.0f };

	int textureIndex = 0;
	D3D12_GPU_DESCRIPTOR_HANDLE defaultSrvGpuHandle{};
	bool visible = true;

	BlendMode blendMode = kBlendModeNormal;
	bool doubleSided = false; // true: 両面描画（葉・蔓） / false: 背面カリング
	bool alphaCutout = true;  // true: discard ありPS / false: 不透明PS（登録済み時 Early-Z 有効）

	// 個体識別とピボット拡縮用ローカル補正行列
	std::string name;
	std::string materialName;
	Vector3 pivot = { 0.0f, 0.0f, 0.0f };
	bool useLocalMatrix = false;
	Matrix4x4 localMatrix = MakeIdentity4x4();

	// 毎フレームの行列再計算・逆行列計算を省くキャッシュ
	bool localMatrixDirty = true;
	bool matrixCacheValid = false;
	Matrix4x4 cachedBaseWorld = MakeIdentity4x4();
	Matrix4x4 cachedWorld = MakeIdentity4x4();
	Matrix4x4 cachedWorldInvTranspose = MakeIdentity4x4();
	Matrix4x4 cachedViewProj = MakeIdentity4x4();

	// UV再計算スキップ用キャッシュ
	bool uvCacheValid = false;
	float cachedUvScale[2] = { 1.0f, 1.0f };
	float cachedUvRotate = 0.0f;
	float cachedUvTranslate[2] = { 0.0f, 0.0f };
};

class Model {
public:
	std::string name;
	std::string sourcePath;
	std::vector<RenderMeshInstance> instances;
	// アニメ中・静止状態ともに1ファイル1ドローコールで描画する結合メッシュ
	std::vector<RenderMeshInstance> mergedInstances;
	std::vector<Vector3> foliagePivots;
	bool useMergedDraw = false;
	bool allHidden = false;

	void SetRenderState(BlendMode blendMode, bool doubleSided, bool alphaCutout);

	static std::shared_ptr<Model> CreateFromOBJ(const std::string& modelName, bool smoothing = true);

	static void PreDraw();
	static void PostDraw();

	Skeleton skeleton;
	std::vector<Animation> animations;
	bool hasSkinning = false;
	size_t currentAnimationIndex = 0;
	float animationTime = 0.0f;
	bool isPlayingAnimation = true;
	bool loopAnimation = true;

	Microsoft::WRL::ComPtr<ID3D12Resource> skinningResource;
	SkinningBuffer* skinningData = nullptr;

	static std::shared_ptr<Model> CreateFromFile(const std::string& filePath, const std::string& modelName = "");
	void UpdateAnimation(float deltaTime);
	void UpdateSkinningBuffer();
	void PlayAnimation(size_t index, bool loop = true, bool resetTime = true);
	void StopAnimation();
	size_t GetAnimationCount() const { return animations.size(); }
	std::string GetAnimationName(size_t index) const;

	void Draw(const struct Transform& transform, const DebugCamera& camera, D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle = { 0 });
	void Draw(D3D12_GPU_DESCRIPTOR_HANDLE overrideTexHandle = { 0 });
};

class ModelLoader
{
public:
	static void Initialize(
		ID3D12Device* device,
		ID3D12GraphicsCommandList* commandList,
		D3D12_GPU_DESCRIPTOR_HANDLE defaultTexHandle
	);

	static std::shared_ptr<Model> LoadOBJ(const std::string& directoryPath, const std::string& filename, const std::string& modelName = "");
	static std::shared_ptr<Model> CreateFromOBJ(const std::string& modelName, bool smoothing = true);
	static D3D12_GPU_DESCRIPTOR_HANDLE LoadTextureAndCreateSRV(const std::string& filePath);
	static void Finalize();

	static std::shared_ptr<Model> LoadModel(const std::string& directoryPath, const std::string& filename, const std::string& modelName = "");
	static std::shared_ptr<Model> CreateFromFile(const std::string& filePath, const std::string& modelName = "");

	// 連結成分ごとのピボットを頂点へ焼き込んだ結合メッシュを生成する
	static std::shared_ptr<Model> LoadClusteredModel(
		const std::string& filePath,
		const std::string& modelName = "",
		ClusterPivotMode pivotMode = ClusterPivotMode::Bottom,
		size_t maxClusters = 32
	);

private:
	static ID3D12Device* sDevice_;
	static ID3D12GraphicsCommandList* sCommandList_;
	static D3D12_GPU_DESCRIPTOR_HANDLE sDefaultTextureSrvHandleGPU_;
	static std::unordered_map<std::string, std::shared_ptr<Model>> sModelMap_;
};