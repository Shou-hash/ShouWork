---
tags: [class, struct, header]
file: Engine/base/Common.h
---

# Common.h の構造体

← [[00_Index]] | 関連: [[ファイル一覧と依存関係]] [[LightManager]] [[ModelLoader]] [[RootSignatureとCBV対応表]]

## 構造体
```mermaid
classDiagram
  class Vector4 { float x,y,z,w }
  class Vector2 { float x,y }
  class Transform { Vector3 scale; Vector3 rotate; Vector3 translate }
  class VertexData { Vector4 position; float u,v; Vector3 normal; int32 boneIndices[4]; float boneWeights[4] }
  class Material { Vector4 color; int32 enableLighting; float waterTime; float translucency; float surfaceType; Matrix4x4 uvTransform; float shininess; float glow; float flash; float dissolve }
  class CameraForGPU { Vector3 worldPosition; float padding }
  class TransformationMatrix { Matrix4x4 WVP; Matrix4x4 World; Matrix4x4 WorldInverseTranspose }
  class DirectionalLight { Vector4 color; Vector3 direction; float intensity }
  class PointLight { Vector4 color; Vector3 position; float intensity; float radius; float decay; float padding[2] }
  class SpotLight { Vector4 color; Vector3 position; float intensity; Vector3 direction; float distance; float decay; float cosAngle; float cosFalloffStart; float padding[1] }
  class WellForGPU { Matrix4x4 skeletonSpaceMatrix; Matrix4x4 skeletonSpaceInverseTransposeMatrix }
  class SkinningBuffer { uint32 useSkinning; uint32 padding[3]; WellForGPU bones[256] }
  class MaterialData { string textureFilePath; string embeddedTextureKey; vector~uint8~ embeddedTextureData; uint32 embeddedWidth,Height; string embeddedFormatHint; Vector4 baseColor }
  class MeshData { string name; string materialName; vector~VertexData~ vertices; MaterialData material; bool hasSkinning }
  class ModelData { vertices; material; vector~MeshData~ meshes; Node rootNode; Skeleton skeleton; map skinClusterData; vector~Animation~ animations; bool hasSkinning }
  class Sphere { Vector3 center; float radius; Vector3 rotate }
  VertexData --> Vector4
  MeshData --> VertexData
  MeshData --> MaterialData
  ModelData --> MeshData
  SkinningBuffer --> WellForGPU
```

## GPU に送る構造体のサイズ（算出値）
| 構造体 | サイズ / 備考 | HLSL側 |
|---|---|---|
| `Material` | 16 + 4 + 4 + 4 + 4 + 64 + 4 + 12 = **112B**（`waterTime` + `translucency` + `surfaceType` / `shininess` + `glow` + `flash` + `dissolve` で 16B 境界。`translucency` は葉が裏からの光を通す度合い） | [[Object3d.hlsli]] の `Material` |
| `CameraForGPU` | 12 + 4 = **16B** (`worldPosition` / `padding`) | [[Object3d_PS]] (`b2`) |
| `TransformationMatrix` | 64 × 3 = **192B** (`WVP` / `World` / `WorldInverseTranspose`) | [[Object3d_VS]] (`b0`) |
| `DirectionalLight` | 16 + 12 + 4 = **32B** | [[Object3d_PS]] (`b1`) |
| `PointLight` | 16 + 12 + 4 + 4 + 4 + 8 = **48B** (`padding[2]` で 16B 境界) | [[Object3d_PS]] (`b3`) |
| `SpotLight` | 16 + 12 + 4 + 12 + 4 + 4 + 4 + 4 + 4 = **64B** | [[Object3d_PS]] (`b4`) |
| `VertexData` | 16 + 8 + 12 + 16 + 16 = **68B**（`boneIndices[4]` / `boneWeights[4]` 既定値 0） | InputLayout ([[BlendManager]]) |
| `WellForGPU` | 64 × 2 = **128B** | [[Object3d_VS]] (`b1`) |
| `SkinningBuffer` | 4 + 12 + 128 × 256 (`kMaxBones`) = **32,784B**（CBV 256B 境界切上 `kSkinningBufferSize` = **33,024B**） | [[Object3d_VS]] (`b1`) |

### `SpotLight` のメンバー詳細
| メンバー | 型 | offset | 意味 |
|---|---|---|---|
| `color` | `Vector4` | 0 | ライトの色 |
| `position` | `Vector3` | 16 | ライトのワールド座標 |
| `intensity` | `float` | 28 | 輝度 |
| `direction` | `Vector3` | 32 | スポットライトの照射方向（単位ベクトル） |
| `distance` | `float` | 44 | ライトの届く最大距離 |
| `decay` | `float` | 48 | 距離減衰率 |
| `cosAngle` | `float` | 52 | 照射外角の余弦（この角度で減衰 0） |
| `cosFalloffStart` | `float` | 56 | Falloff 開始角度（内角）の余弦（`cosFalloffStart > cosAngle` を保つ） |
| `padding[1]` | `float[1]` | 60 | 16B 境界パディング |

## スキニング・アニメーション用構造体 (`kMaxBones = 256`)
- **姿勢・階層**: `Quaternion` / `QuaternionTransform` / `Node` / `Joint`（`index`, `parent`, `children`, `skeletonSpaceMatrix`, `inverseBindPoseMatrix`）/ `Skeleton`（`root`, `jointMap`, `joints`）
- **キーフレーム**: `Keyframe<tValue>` (`KeyframeVector3`, `KeyframeQuaternion`) / `AnimationCurve<tValue>` / `NodeAnimation` / `Animation`（`name`, `duration`, `nodeAnimations`）
- **ウェイト**: `VertexWeightData` / `JointWeightData`

## Engine ライブラリ include 群（セクション 5）
- `Engine/Base/WinApp.h` / `Engine/Base/DirectXCommon.h` / `Engine/Base/ResourceObject.h` / `Engine/Base/BlendManager.h` / `Engine/Base/Particle.h` / `Engine/Base/Time.h`
- `Engine/Audio/Sound.h`
- `Engine/3d/DebugCamera.h` / `Engine/3d/ModelLoader.h` / `Engine/3d/LightManger.h` / `Engine/3d/ModelDraw.h`
- `Engine/2d/TextureManager.h` / **`Engine/2d/ContentBrowserPanel.h`**
- `Engine/input/DirectInput.h` / `Engine/Input/Input.h`（大小文字混在）
- `Engine/PostProcess/PostProcessManager.h`

※`Framework.h` / `SceneManager.h` / `BaseScene.h` / `AbstractSceneFactory.h` / `BaseTransition.h` / `SrvManager.h` / `ImGuiManager.h` / `DebugConsole.h` / `Camera.h` / `DebugDraw.h` は未 include。

## その他
- セクション 3 で `ConvertString.h` と `Engine/math/Matrix4x4.h`（小文字 `math`）を読み込み、その後に `Vector4` / `Vector2` を定義。
- `nlohmann/json.hpp` を include し、`using json = nlohmann::json;` を定義。`NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE` で `Vector2` / `Vector3` / `Vector4` / `struct Transform` を JSON 相互変換可能にしている。
- `#define DIRECTINPUT_VERSION 0x0800` 後に `<dinput.h>`、`"externals/DirectXTex/d3dx12.h"` / `"DirectXTex.h"` を読み込み。
- `#pragma comment(lib, ...)`: `xaudio2` / `d3dcompiler` / `dxguid` / `Dbghelp` / `dxcompiler` / `d3d12` / `dxgi` / `dinput8`。
- **`UploadTextureData` の引数型が不一致**（`Common.h` は `ID3D12Resource*`、[[DirectXCommon関数群|DirectXCommon.h/.cpp]] は `Microsoft::WRL::ComPtr<ID3D12Resource>`。C++ では別オーバーロードになるため要整理）。
- `extern Microsoft::WRL::ComPtr<IDXGIFactory7> dxgiFactory;`（コメント上は実体 `main.cpp` だが、**`main.cpp` を含めどこにも定義が無い**。参照も無いためリンクエラーにはなっていない。なお `DirectXCommon` クラス自体はメンバ `dxgiFactory_` を保持）。
- `ImguiCode.h` の include は削除（ImGui は [[ImGuiManager]]`.h` を直接 include する）。
- `DirectXCommon.h` や `LightManger.h` と相互 include 関係（`#pragma once` とセクション順で成立）。