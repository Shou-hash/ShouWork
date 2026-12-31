#pragma once
#include "Engine/Base/Common.h"
#include <array>
#include <cstdint>
#include <d3d12.h>
#include <dxcapi.h>
#include <wrl.h>

class DirectXCommon;
class SrvManager;

// Environment.hlsli の EnvironmentData と同じ並び (register(b5))
struct EnvironmentData {
	static constexpr uint32_t kMaxRipples = 32;
	static constexpr uint32_t kMaxSplashes = 16;

	Matrix4x4 lightViewProj;
	Matrix4x4 viewProj;
	Matrix4x4 invViewProj;

	Vector3 cameraPosition;
	float time;
	Vector3 sunDirection;    // 光の進む向き
	float enabled;           // 0 なら従来のライティングのみ
	Vector3 sunColor;        // 色 x 強さ
	float shadowStrength;
	Vector3 ambientSky;      // 上向きの面が受ける環境光
	float fogDensity;
	Vector3 ambientGround;   // 下向きの面が受ける環境光
	float fogHeightFalloff;
	Vector3 hazeColor;       // 霧そのものの色
	float shaftIntensity;    // 光の筋の強さ
	Vector3 skyZenith;
	float shadowTexelSize;
	Vector3 skyHorizon;
	float waterY;
	Vector3 forestColor;     // 背景の森の影の色
	float shadowNormalBias;

	Vector4 ripples[kMaxRipples];         // xy: XZ位置, z: 経過時間, w: 強さ
	Vector4 splashPosition[kMaxSplashes]; // xyz: 位置, w: 経過時間
	Vector4 splashParam[kMaxSplashes];    // xy: 進行方向の速度(XZ), z: 強さ, w: 乱数の種

	Vector3 leafClearCenter; // この球の中の葉を描かない
	float leafClearRadius;
	Vector3 leafViewTarget;  // カメラからこの点までの視界に入る葉を描かない
	float leafViewRadius;
};

// シーン全体の光と空気: 影・空と森の背景・光の筋を含む霧・水面の波紋と水しぶき
class SceneEnvironment {
public:
	static SceneEnvironment* GetInstance();

	void Initialize(
		DirectXCommon* dxCommon,
		SrvManager* srvManager,
		ID3D12RootSignature* rootSignature,
		IDxcUtils* dxcUtils,
		IDxcCompiler3* dxcCompiler,
		IDxcIncludeHandler* dxcIncludeHandler);
	void Finalize();

	// true の間だけ影・霧・環境光を使う（false のシーンは従来の見た目のまま）
	void SetEnabled(bool enabled);
	bool IsEnabled() const { return data_ && data_->enabled > 0.5f; }

	// 影を計算する範囲（中心と半径）
	void SetShadowBounds(const Vector3& center, float radius);
	void SetWaterLevel(float y);

	void Update(float dt, const DirectionalLight& sun);

	// Object3D のルートシグネチャ設定後に必ず呼ぶ（b5 / t1 / t2 を割り当てる）
	void Bind(ID3D12GraphicsCommandList* commandList);

	// 描画の順番: SetCamera → (必要なときだけ BeginStaticShadowPass → 動かないモデル → EndStaticShadowPass)
	//   → BeginShadowPass → 動くモデル → EndShadowPass → DrawSky → モデル → DrawAtmosphere → DrawSplashes
	void SetCamera(const Matrix4x4& view, const Matrix4x4& projection, const Vector3& cameraPosition);
	// 建物や植物の影は描いた結果を使い回す。光の向きや形が変わったときだけ true を返し、描き直しを求める
	bool BeginStaticShadowPass();
	void EndStaticShadowPass();
	void InvalidateStaticShadow() { isStaticShadowDirty_ = true; }
	// 使い回す影の上に、毎フレーム動くモデルの影を重ねる
	void BeginShadowPass();
	void EndShadowPass();
	void DrawSky();
	void DrawAtmosphere();
	void DrawSplashes();

	// 影の描画用 PSO（切り抜きや木漏れ日の穴がある葉は discard する版を使う）
	ID3D12PipelineState* GetShadowPso(bool alphaCutout) const {
		return alphaCutout ? shadowCutoutPso_.Get() : shadowPso_.Get();
	}

	// 視界を塞ぐ葉を消す範囲（半径 0 なら消さない）。影はそのまま残る
	void SetLeafClearing(const Vector3& center, float radius, const Vector3& viewTarget, float viewRadius);

	// 水面の演出
	void AddRipple(const Vector3& position, float strength);
	void AddSplash(const Vector3& position, const Vector3& velocity, float strength);
	void ClearWaterEffects();

	void DrawImGui();

private:
	SceneEnvironment() = default;
	~SceneEnvironment() = default;
	SceneEnvironment(const SceneEnvironment&) = delete;
	SceneEnvironment& operator=(const SceneEnvironment&) = delete;

	void CreateShadowMaps();
	D3D12_CPU_DESCRIPTOR_HANDLE GetShadowDsv(uint32_t index) const;
	void BeginShadowTarget(uint32_t dsvIndex);
	void CreatePipelines(IDxcUtils* dxcUtils, IDxcCompiler3* dxcCompiler, IDxcIncludeHandler* dxcIncludeHandler);
	void UpdateLightMatrix();
	void DrawFullscreen(ID3D12PipelineState* pso);

	static constexpr uint32_t kShadowMapSize = 4096;

	DirectXCommon* dxCommon_ = nullptr;
	SrvManager* srvManager_ = nullptr;
	ID3D12RootSignature* rootSignature_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> constantResource_;
	EnvironmentData* data_ = nullptr;

	Microsoft::WRL::ComPtr<ID3D12Resource> shadowMap_;       // シェーダーが読む完成版
	Microsoft::WRL::ComPtr<ID3D12Resource> staticShadowMap_; // 動かないモデルだけの影
	Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> shadowDsvHeap_; // [0] shadowMap_ / [1] staticShadowMap_
	bool isStaticShadowDirty_ = true;
	Matrix4x4 staticShadowViewProj_{};
	uint32_t shadowSrvIndex_ = UINT32_MAX;

	Microsoft::WRL::ComPtr<ID3D12PipelineState> shadowPso_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> shadowCutoutPso_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> skyPso_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> atmospherePso_;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> splashPso_;

	Vector3 shadowCenter_ = { 0.0f, 0.0f, 0.0f };
	float shadowRadius_ = 50.0f;
	uint32_t nextRipple_ = 0;
	uint32_t nextSplash_ = 0;
};
