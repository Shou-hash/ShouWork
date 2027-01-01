#pragma once

// =========================================================
// 1. Windows / Standard Libraries
// =========================================================
#include <Windows.h>
#include <cstdint>
#include <string>
#include <format>
#include <filesystem>
#include <fstream>
#include <chrono>
#include <numbers>
#include <vector>
#include <memory>
#include <cassert>
#include <dbghelp.h>
#include <strsafe.h>
#include <wrl.h>
#include <optional>
#include <map>
#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <cstring>

// ★ nlohmann/json の追加
#include "nlohmann/json.hpp"
using json = nlohmann::json; // (オプション: 毎回 nlohmann:: と書かずに json 型を使えるようにする)

// =========================================================
// 2. DirectX / Audio / DirectInput Libraries
// =========================================================
#include <d3d12.h>
#include <dxgi1_6.h>
#include <dxgidebug.h>
#include <dxcapi.h>
#include <xaudio2.h>

#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

#include "externals/DirectXTex/d3dx12.h"
#include "externals/DirectXTex/DirectXTex.h"

// =========================================================
// 3. 基本的な型・算術ヘッダーの読み込み
// =========================================================
#include "ConvertString.h"
#include "Engine/math/Matrix4x4.h"

// =========================================================
// 4. 各種構造体の定義（Engineライブラリ群より前に配置！）
// =========================================================
struct Vector4 {
	float x, y, z, w;
};

struct Vector2
{
	float x, y;
};

struct Transform
{
	Vector3 scale;
	Vector3 rotate;
	Vector3 translate;
};

struct VertexData {
	Vector4 position;
	float u, v;
	Vector3 normal;
	int32_t boneIndices[4] = { 0, 0, 0, 0 };
	float boneWeights[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
};

struct Sphere {
	Vector3 center;
	float radius;
	Vector3 rotate;
};

struct Material
{
	Vector4 color;
	int32_t enableLighting;
	float waterTime;      // ★ padding[3] を変更（サイズは同じ）
	float translucency;   // 葉のように裏からの光を通す度合い (0〜1)
	float surfaceType;    // 0: 地形・建物（砂漠化で砂に覆われる） / 1: キャラクター
	Matrix4x4 uvTransform;
	float shininess;
	float glow;           // キャラクターの赤・橙の部分を光らせる強さ
	float flash;          // 攻撃を受けた瞬間に白く光る度合い (0〜1)
	float dissolve;       // 燃え尽きるように消える度合い (0〜1)
};

struct CameraForGPU
{
	Vector3 worldPosition;
	float padding;
};

struct TransformationMatrix
{
	Matrix4x4 WVP;
	Matrix4x4 World;
	Matrix4x4 WorldInverseTranspose;
};

struct DirectionalLight
{
	Vector4 color;
	Vector3 direction;
	float intensity;
};

struct PointLight
{
	Vector4 color; //!< ライトの色
	Vector3 position; //!< ライトの位置
	float intensity; //!< 輝度
	float radius; //!< ライトの届く最大距離
	float decay; //!< 減衰率
	float padding[2];
};

struct SpotLight
{
	Vector4 color;          //!< ライトの色 (offset 0)
	Vector3 position;       //!< ライトの位置 (offset 16)
	float intensity;        //!< 輝度 (offset 28)
	Vector3 direction;      //!< スポットライトの方向 (offset 32)
	float distance;         //!< ライトの届く最大距離 (offset 44)
	float decay;            //!< 減衰率 (offset 48)
	float cosAngle;         //!< スポットライトの余弦（外角） (offset 52)
	float cosFalloffStart;  //!< Falloff開始角度の余弦（内角） (offset 56)
	float padding[1];       //!< 16バイト境界パディング (offset 60 / 計64バイト)
};

// === スキニング / アニメーション用構造体 ===
constexpr uint32_t kMaxBones = 256;

struct Quaternion {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	float w = 1.0f;
};

struct QuaternionTransform {
	Vector3 scale = { 1.0f, 1.0f, 1.0f };
	Quaternion rotate = { 0.0f, 0.0f, 0.0f, 1.0f };
	Vector3 translate = { 0.0f, 0.0f, 0.0f };
};

struct Node {
	QuaternionTransform transform;
	Matrix4x4 localMatrix{};
	std::string name;
	std::vector<Node> children;
};

struct Joint {
	QuaternionTransform transform;
	Matrix4x4 localMatrix{};
	Matrix4x4 skeletonSpaceMatrix{};
	Matrix4x4 inverseBindPoseMatrix{};
	std::string name;
	std::vector<int32_t> children;
	int32_t index = -1;
	std::optional<int32_t> parent;
};

struct Skeleton {
	int32_t root = -1;
	std::map<std::string, int32_t> jointMap;
	std::vector<Joint> joints;
};

template <typename tValue>
struct Keyframe {
	float time = 0.0f;
	tValue value{};
};
using KeyframeVector3 = Keyframe<Vector3>;
using KeyframeQuaternion = Keyframe<Quaternion>;

template <typename tValue>
struct AnimationCurve {
	std::vector<Keyframe<tValue>> keyframes;
};

struct NodeAnimation {
	AnimationCurve<Vector3> translate;
	AnimationCurve<Quaternion> rotate;
	AnimationCurve<Vector3> scale;
};

struct Animation {
	std::string name;
	float duration = 0.0f;
	std::map<std::string, NodeAnimation> nodeAnimations;
};

struct VertexWeightData {
	float weight = 0.0f;
	uint32_t vertexIndex = 0;
};

struct JointWeightData {
	Matrix4x4 inverseBindPoseMatrix{};
	std::vector<VertexWeightData> vertexWeights;
};

struct WellForGPU {
	Matrix4x4 skeletonSpaceMatrix{};
	Matrix4x4 skeletonSpaceInverseTransposeMatrix{};
};

struct SkinningBuffer {
	uint32_t useSkinning = 0;
	uint32_t padding[3] = { 0, 0, 0 };
	WellForGPU bones[kMaxBones]{};
};

// D3D12 CBV の 256 バイト境界に切り上げ
constexpr size_t kSkinningBufferSize = (sizeof(SkinningBuffer) + 255) & ~size_t(255);

struct MaterialData {
	std::string textureFilePath;
	// .glb / .gltf 埋め込みテクスチャ用
	std::string embeddedTextureKey;
	std::vector<uint8_t> embeddedTextureData;
	uint32_t embeddedWidth = 0;     // 非圧縮RGBA時の幅 (0 = PNG/JPG等の圧縮データ)
	uint32_t embeddedHeight = 0;    // 非圧縮RGBA時の高さ
	std::string embeddedFormatHint; // 例: "png", "jpg", "dds", "tga"
	Vector4 baseColor = { 1.0f, 1.0f, 1.0f, 1.0f };
};

struct MeshData {
	std::string name;
	std::string materialName;
	std::vector<VertexData> vertices;
	MaterialData material;
	bool hasSkinning = false;
};

struct ModelData {
	std::vector<VertexData> vertices;
	MaterialData material;
	std::vector<MeshData> meshes;
	Node rootNode;
	Skeleton skeleton;
	std::map<std::string, JointWeightData> skinClusterData;
	std::vector<Animation> animations;
	bool hasSkinning = false;
};

// Vector3 や Transform の相互変換（マクロで定義）
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Vector2, x, y)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Vector3, x, y, z)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(Vector4, x, y, z, w)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE(struct Transform, scale, rotate, translate)


// =========================================================
// 5. 上記の構造体を使用する Engine ライブラリ群のインクルード
// =========================================================
#include "Engine/Base/WinApp.h"
#include "Engine/Base/DirectXCommon.h"
#include "Engine/Base/ResourceObject.h"
#include "Engine/Audio/Sound.h"
#include "Engine/3d/DebugCamera.h"
#include "Engine/input/DirectInput.h"
#include "Engine/3d/ModelLoader.h"
#include "Engine/2d/TextureManager.h"
#include "Engine/3d/LightManger.h"
#include "Engine/3d/ModelDraw.h"
#include "Engine/Base/BlendManager.h"
#include "Engine/Input/Input.h"
#include "Engine/Base/Particle.h"
#include "Engine/2d/ContentBrowserPanel.h"
#include "Engine/Base/Time.h"
#include "Engine/PostProcess/PostProcessManager.h"

// =========================================================
// 6. Pragma comments & 関数プロトタイプ宣言
// =========================================================
#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "dxguid.lib")
#pragma comment(lib, "Dbghelp.lib")
#pragma comment(lib, "dxcompiler.lib")
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "dinput8.lib")

Microsoft::WRL::ComPtr<ID3D12Resource> UploadTextureData(
	ID3D12Resource* texture,
	const DirectX::ScratchImage& mipImages,
	ID3D12Device* device,
	ID3D12GraphicsCommandList* commandList
);

// DXGIファクトリー (実体はmain.cpp)
extern Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory;