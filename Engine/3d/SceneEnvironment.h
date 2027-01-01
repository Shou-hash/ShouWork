#pragma once
#include "Engine/Base/Common.h"
#include <array>
#include <cstdint>
#include <d3d12.h>
#include <dxcapi.h>
#include <vector>
#include <wrl.h>

class DirectXCommon;
class SrvManager;

// Environment.hlsli の EnvironmentData と同じ並び (register(b5))
struct EnvironmentData {
	static constexpr uint32_t kMaxRipples = 32;
	static constexpr uint32_t kMaxSplashes = 16;
	static constexpr uint32_t kMaxWaterContacts = 4;
	static constexpr uint32_t kMaxEffectLights = 8;
	static constexpr uint32_t kMaxShockwaves = 8;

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

	Vector3 desertCenter;
	float desertRadius;      // この半径まで砂漠が広がっている（0 なら砂漠なし）
	Vector3 forestCenter;
	float forestRadius;      // この半径まで砂漠が森へ戻っている
	Vector3 stormCenter;
	float stormStrength;     // 砂嵐の強さ (0〜1)
	float desertAmount;      // 空・霧など全体の砂漠らしさ (0〜1)
	float darkness;          // ボスの力で辺りが暗くなる度合い (0〜1)
	float worldScale;        // 宮殿が既定の何倍の大きさか。霧や砂漠の模様の細かさを合わせる
	float effectPadding;
	Vector4 whirlpool;       // xy: 中心XZ, z: 半径, w: 強さ
	Vector4 waterContacts[kMaxWaterContacts];      // xy: 中心XZ, z: 半径, w: 強さ
	Vector4 effectLightPosition[kMaxEffectLights]; // xyz: 位置, w: 届く距離
	Vector4 effectLightColor[kMaxEffectLights];    // xyz: 色 x 強さ
	Vector4 shockwaves[kMaxShockwaves];            // xyz: 中心, w: 今の半径
	Vector4 shockwaveParam[kMaxShockwaves];        // x: 強さ, y: 波の幅
	Vector3 lifeCenter;      // Skill1 の命の波: 中心
	float lifeRadius;        // 今の半径
	float lifeStrength;      // 強さ（0 なら波なし）
	float lifeWidth;         // 波の幅
	float wakeStrength;      // 突進の航跡の強さ
	float wakeWidth;
	Vector4 wakeSegment;     // xy: 航跡の始点XZ, zw: 終点XZ
};

// 空と空気の色。森と砂漠の2種類を混ぜて EnvironmentData へ書き込む
struct EnvironmentColors {
	Vector3 ambientSky;
	Vector3 ambientGround;
	Vector3 hazeColor;
	Vector3 skyZenith;
	Vector3 skyHorizon;
	Vector3 forestColor;
	float fogDensity;
	float fogHeightFalloff;
	float shaftIntensity;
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
	// 宮殿の大きさ（既定の何倍か）。霧の濃さ・砂漠の広がる速さと範囲を合わせる
	void SetWorldScale(float scale);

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

	// 砂漠化: center から外へ砂漠が広がる。RestoreForest は center から森が戻る
	void StartDesert(const Vector3& center);
	void RestoreForest(const Vector3& center);
	bool IsDesert() const { return data_ && data_->desertRadius > 0.0f && data_->forestRadius <= 0.0f; }
	bool IsDesertAt(const Vector3& position) const;

	// 砂嵐: 指定した秒数だけ吹き続ける
	void StartSandstorm(const Vector3& center, float duration);
	void StopSandstorm() { stormTimeLeft_ = 0.0f; }
	void SetStormCenter(const Vector3& center);
	float GetStormStrength() const { return data_ ? data_->stormStrength : 0.0f; }

	// ボスの演出
	void SetDarkness(float target) { darknessTarget_ = target; }
	void SetWhirlpool(const Vector3& center, float radius, float strength);
	void SetWaterContact(uint32_t index, const Vector3& center, float radius, float strength);
	void AddShockwave(const Vector3& center, float strength, float speed, float maxRadius, float width);
	// ボスが止まっている間 true。走っている波と砂嵐の残り時間を止める（後から出した波は動く）
	void SetBossFrozen(bool isFrozen);
	// Skill1: 植えた所から命の波が広がり、通った地面と水面が光って花が咲く
	void StartLifeWave(const Vector3& center, float speed, float maxRadius);
	// 突進: 始点から終点まで水面が裂ける。Fade を呼び続けると消える
	void SetWake(const Vector3& start, const Vector3& end, float strength, float width);
	void FadeWake() { wakeTarget_ = 0.0f; }
	// 周りの物・水面・空気を照らす光。duration が 0 なら1フレームだけ光る
	void AddLight(const Vector3& position, float range, const Vector3& color, float duration = 0.0f);
	void ClearBossEffects();
	float GetTime() const { return data_ ? data_->time : 0.0f; }
	float GetWaterLevel() const { return data_ ? data_->waterY : 0.0f; }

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
	void UpdateBossEffects(float dt);
	void UpdateColors();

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
	float worldScale_ = 1.0f;
	uint32_t nextRipple_ = 0;
	uint32_t nextSplash_ = 0;

	struct Shockwave {
		Vector3 center;
		float strength;
		float speed;
		float maxRadius;
		float width;
		float radius;
		bool isFrozen;
	};
	struct EffectLight {
		Vector3 position;
		float range;
		Vector3 color;
		float duration;
		float timeLeft;
	};
	std::vector<Shockwave> shockwaves_;
	std::vector<EffectLight> lights_;
	EnvironmentColors forestColors_{}; // Inspector で調整する通常時の色
	float stormTimeLeft_ = 0.0f;
	bool isBossFrozen_ = false;
	float lifeSpeed_ = 0.0f;
	float lifeMaxRadius_ = 0.0f;
	float lifeAfterglow_ = 0.0f; // 波が消えた後、花が残る度合い
	float wakeTarget_ = 0.0f;
	float darknessTarget_ = 0.0f;
};
