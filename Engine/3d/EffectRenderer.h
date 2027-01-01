#pragma once
#include "Engine/Base/Common.h"
#include <cstdint>
#include <dxcapi.h>
#include <vector>

class DirectXCommon;

// Effect.hlsli の kType〜 と同じ並び
enum class EffectType : uint32_t {
	WaterColumn, // 水柱（砂漠では砂柱）
	Sparks,      // 弾ける火花
	Cotton,      // 縫い目から飛び出す綿
	Gather,      // 中心へ吸い込まれる光の粒
	SandWind,    // カメラの周りを流れる砂
	Dust,        // 広がる砂煙・水煙
	Aura,        // 周りを渦巻いて昇る光の粒
	Trail,       // 動く物の後ろに残る光の尾（direction に速度を渡す）
	Bubbles,     // 水面の泡
	Embers,      // 体から昇る燃えかす
	Leaves,      // 枯れて舞う葉
	Orb,         // エネルギー弾の本体
	WaterWall,   // 輪になって広がる水の壁（direction.x: 速さ, direction.y: 最大半径）
	Flash,       // 衝撃の閃光
	LifeMotes,   // 地面から昇る花粉の光
	Sprouts,     // 足元から芽吹く草
	LeafSpiral,  // 動く物の周りを巻く若葉（direction の逆へ流れる）
	LeafBurst,   // 弾け飛ぶ若葉
	WindRing,    // direction に垂直な面で広がる風の輪
	Vine,        // position から direction の先まで伸びる蔓（strength: 伸びた割合）
	Count
};

// Effect.hlsli の EffectData と同じ並び
struct EffectData {
	Vector3 position = { 0.0f, 0.0f, 0.0f };
	float age = 0.0f;
	Vector3 direction = { 0.0f, 0.0f, 0.0f };
	float duration = 0.0f; // 粒を出し続ける秒数（一度に弾ける種類では使わない）
	Vector3 color = { 1.0f, 1.0f, 1.0f };
	float size = 1.0f;
	EffectType type = EffectType::Sparks;
	float seed = 0.0f;
	float strength = 1.0f;
	float padding = 0.0f;
};

// 頂点バッファもテクスチャも使わず、粒の動きと見た目をシェーダーの計算だけで描くエフェクト
class EffectRenderer {
public:
	static EffectRenderer* GetInstance();

	void Initialize(
		DirectXCommon* dxCommon,
		ID3D12RootSignature* rootSignature,
		IDxcUtils* dxcUtils,
		IDxcCompiler3* dxcCompiler,
		IDxcIncludeHandler* dxcIncludeHandler);
	void Finalize();

	// 放出を始め、後から動かす・止めるための番号を返す（0 は無効な番号）
	uint32_t Emit(const EffectData& data);
	void Move(uint32_t id, const Vector3& position, const Vector3& direction = { 0.0f, 0.0f, 0.0f });
	void SetSize(uint32_t id, float size);
	void SetStrength(uint32_t id, float strength);
	// 新しい粒を出すのをやめる。出た粒は寿命まで残る
	void Stop(uint32_t id);
	void Clear() { emitters_.clear(); }

	// true の間、その時点で出ていた粒をその場で止める（後から出した粒は動く）
	void SetFrozen(bool isFrozen);
	void Update(float dt);
	// SceneEnvironment の定数と深度を使うため、霧を描いた後に呼ぶ
	void Draw();

private:
	EffectRenderer() = default;
	~EffectRenderer() = default;
	EffectRenderer(const EffectRenderer&) = delete;
	EffectRenderer& operator=(const EffectRenderer&) = delete;

	struct Emitter {
		uint32_t id = 0;
		EffectData data;
		bool isFrozen = false;
	};
	Emitter* Find(uint32_t id);

	static constexpr uint32_t kMaxEmitters = 64;
	static constexpr uint32_t kConstantStride = 256;

	DirectXCommon* dxCommon_ = nullptr;
	Microsoft::WRL::ComPtr<ID3D12PipelineState> pipelineState_;
	Microsoft::WRL::ComPtr<ID3D12Resource> constantResource_;
	uint8_t* constantData_ = nullptr;
	std::vector<Emitter> emitters_;
	uint32_t nextId_ = 1;
	bool isFrozen_ = false;
};
