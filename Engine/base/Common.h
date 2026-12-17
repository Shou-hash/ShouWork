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
	float padding[3];
	Matrix4x4 uvTransform;
	float shininess;
	float padding2[3];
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

struct MaterialData {
	std::string textureFilePath;
};

struct MeshData
{
	std::vector<VertexData> vertices;
	MaterialData material;
};

struct ModelData
{
	std::vector<VertexData> vertices;
	MaterialData material;
	std::vector<MeshData> meshes;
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