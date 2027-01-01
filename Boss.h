#pragma once
#include "Engine/Base/Common.h"
#include "Engine/3d/ModelLoader.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class GameCameraController;
class PalaceStage;
class Player;

enum class BossForm : size_t {
	Normal,   // 覚醒前: 全身
	Awakened, // 覚醒後: 膨れ上がった上半身だけが水面に浮かぶ
	Count
};

enum class BossAction : size_t {
	Hidden,         // 倒れた後。何も描かない
	Appear,         // 登場（Awaken_Sink を逆向きに再生して運河から浮かび上がる）
	Idle,
	Turn,           // プレイヤーの方へ振り向く
	AttackOneHand,
	AttackTwoHands,
	AttackPalmShot, // 手のひらからエネルギー弾を撃つ
	SkillDesert,    // 森を砂漠に変える
	SkillSandstorm,
	Jump,           // 覚醒前だけ
	HitHead,
	HitChest,
	AwakenSink,     // 覚醒前: 運河へ沈む
	AwakenRise,     // 覚醒後: 上半身が浮かび上がる
	Victory,
	Death,
	Count
};

// 運河に立つボス。位置と向きは宮殿モデルの座標で持ち、宮殿の配置を変えると一緒に動く
class Boss {
public:
	struct UpdateContext {
		Player& player;
		const PalaceStage& palace;
		GameCameraController& camera;
		bool isFighting = false; // false の間は自分から行動せず、プレイヤーへのダメージもない
		bool isPaused = false;   // プレイヤーの技と演出の間 true。動き・弾・衝撃波をその瞬間で止める（体当たりは受ける）
	};

	void Initialize(const std::string& bossDir = "Resources/Characters_v2/Boss/");
	void Finalize();
	void Update(float deltaTime, const UpdateContext& context);
	void Draw(const Matrix4x4& viewMatrix, const Matrix4x4& projectionMatrix, const Vector3& cameraPosition);
	void DrawImGui();

	// 覚醒前・HP全快に戻し、登場からやり直す
	void Restart();
	// 指定した動作を始める。今の形態に無い動作なら false を返す
	bool StartAction(BossAction action);
	// 砂漠を終わらせ、center から森を戻す
	void RestoreForest(const Vector3& center);

	// 体の当たり判定と線分の交差（カメラの遮蔽用）
	bool RaycastBody(const Vector3& from, const Vector3& to, float& outT) const;

	// カメラに収める範囲
	struct Framing {
		Vector3 center;  // 体の中心
		float radius;    // 全身が入る半径
		float halfHeight; // 水面から頭の上までの高さの半分
		float yaw;       // 向いている方向（ワールド）
	};
	Framing GetFraming() const;
	// プレイヤーが狙う重要な部位（頭・胸）。狙えないときは空
	struct WeakPoint {
		Vector3 position;
		float radius;
		bool isHead;
	};
	std::vector<WeakPoint> GetWeakPoints() const;

	// 演出用: 動作の進む速さ（1: 通常 / 小さいほどゆっくり）
	void SetActionSpeed(float speed) { actionSpeed_ = speed; }
	float GetActionTime() const { return actionTime_; }
	uint32_t GetActionSerial() const { return actionSerial_; } // 新しい動作を始めるたびに増える
	uint32_t GetHitSerial() const { return hitSerial_; }       // プレイヤーの攻撃が当たるたびに増える

	BossForm GetForm() const { return form_; }
	BossAction GetAction() const { return action_; }
	float GetHp() const { return hp_; }
	static constexpr float kMaxHp = 100.0f;

private:
	struct FormData {
		std::shared_ptr<Model> model;
		std::array<const Animation*, static_cast<size_t>(BossAction::Count)> clips{};
		int32_t root = -1, head = -1, chest = -1, hips = -1;
		int32_t palm[2] = { -1, -1 }; // 0: 左, 1: 右
		int32_t foot[2] = { -1, -1 };
		int32_t upperArm[2] = { -1, -1 };
		int32_t forearm[2] = { -1, -1 };
		int32_t thigh[2] = { -1, -1 };
		int32_t shin[2] = { -1, -1 };
	};
	struct HitSphere {
		Vector3 center;
		float radius;
		bool isHead;
	};
	// 体に沿った当たり判定。a と b を結ぶ、太さ radius の丸い棒
	struct HitCapsule {
		Vector3 a;
		Vector3 b;
		float radius;
		bool isHead;
	};
	struct Projectile {
		Vector3 position;
		Vector3 velocity;
		float age;
		uint32_t orbEffect;
		uint32_t trailEffect;
	};
	struct DamageWave { // 水面を走る衝撃波。輪が通るときに水面近くにいると当たる
		Vector3 center;
		float radius;
		float speed;
		float maxRadius;
		float damage;
		bool hasHit;
	};

	void LoadForm(BossForm form, const std::string& path);
	void ChangeForm(BossForm form);
	void BeginAction(BossAction action, float blendDuration);
	void FinishAction(const UpdateContext& context);

	// 行動
	void ChooseNextAction(const UpdateContext& context);
	void UpdateAction(float dt, const UpdateContext& context);
	void UpdateIdle(float dt, const UpdateContext& context);
	void TurnToward(float targetYaw, float maxSpeed, float dt);
	void MoveWithinCanal(const Vector3& position);
	bool Passed(float time) const { return previousActionTime_ < time && actionTime_ >= time && actionTime_ > 0.0f; }

	// 姿勢
	void UpdateSkeleton(float dt);
	float GetClipTime() const;
	float GetDuration() const;
	void UpdateWorldTransform(const PalaceStage& palace);
	Vector3 JointPosition(int32_t joint, float alongBone = 0.0f) const;
	Vector3 PalmPosition(int side) const;
	Vector3 CanalToWorld(const Vector3& position) const;
	Vector3 OnWater(const Vector3& worldPosition) const;
	std::vector<HitSphere> GetHitSpheres() const;     // カメラを遮る範囲と、頭・胸の位置
	std::vector<HitCapsule> GetHitCapsules() const;   // 突進が当たる範囲（頭・胴・手足の全身）
	bool IsVulnerable() const;

	// 攻撃と演出
	void Slam(const Vector3& center, float radius, float damage, float power, const UpdateContext& context);
	void EmitDamageWave(const Vector3& center, float maxRadius, float speed, float damage, float height);
	void FireProjectiles(const UpdateContext& context);
	void UpdateProjectiles(float dt, const UpdateContext& context);
	void Explode(const Vector3& position, const UpdateContext& context);
	void UpdateDamageWaves(float dt, const UpdateContext& context);
	void UpdateWaterContacts(float dt);
	void UpdatePresentation(float dt, float realDt);
	void UpdatePlayerContact(float dt, const UpdateContext& context);
	void TakeHit(bool isHead, const Vector3& hitPosition, const Vector3& direction, const UpdateContext& context);
	bool DamagePlayer(float damage, const Vector3& from, const UpdateContext& context);
	void KeepEffect(uint32_t id) { actionEffects_.push_back(id); }
	void StopActionEffects();
	void AddShake(const UpdateContext& context, const Vector3& position, float strength) const;
	void DrawHitAreas() const;
	FormData& Current() { return forms_[static_cast<size_t>(form_)]; }
	const FormData& Current() const { return forms_[static_cast<size_t>(form_)]; }
	bool IsAwakened() const { return form_ == BossForm::Awakened; }
	Vector3 EnergyColor() const;

	std::array<FormData, static_cast<size_t>(BossForm::Count)> forms_{};
	BossForm form_ = BossForm::Normal;
	BossAction action_ = BossAction::Hidden;
	float hp_ = kMaxHp;
	bool isAwakenPending_ = false;
	bool isAiEnabled_ = true;
	bool showHitAreas_ = false;

	// 位置と向き（宮殿モデルの座標）。高さは常に水面
	Vector3 position_ = { 0.0f, 0.0f, 150.0f };
	float yaw_ = 0.0f;
	float bodyScale_ = 1.0f; // 1 で宮殿モデルと同じ縮尺（足場の橋と運河の幅に合う大きさ）
	Matrix4x4 canalToWorld_{};
	struct Transform worldTransform_ = { { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f } };
	Matrix4x4 worldMatrix_{};
	float unit_ = 1.0f;      // 宮殿の縮尺が既定(0.05)の何倍か。距離・判定・エフェクトの大きさに掛ける
	float speedUnit_ = 1.0f; // 弾・衝撃波・吹き飛ばしの速さに掛ける（プレイヤーの速さと同じく unit_ の平方根）

	// 動作
	float actionTime_ = 0.0f;
	float previousActionTime_ = 0.0f;
	float actionSpeed_ = 1.0f;
	uint32_t actionSerial_ = 0;
	uint32_t hitSerial_ = 0;
	float idleTimer_ = 0.0f;
	BossAction lastAttack_ = BossAction::Idle;
	float desertCooldown_ = 0.0f;
	float stormCooldown_ = 0.0f;
	float turnStartYaw_ = 0.0f;
	float turnTargetYaw_ = 0.0f;
	Vector3 jumpStart_ = { 0.0f, 0.0f, 0.0f };
	Vector3 jumpTarget_ = { 0.0f, 0.0f, 0.0f };
	float aimYaw_ = 0.0f; // プレイヤーのいる方向（宮殿モデルの座標）
	float aimDistance_ = 0.0f;
	Vector3 playerCanalPosition_ = { 0.0f, 0.0f, 0.0f };
	Vector3 previousPlayerBody_ = { 0.0f, 0.0f, 0.0f }; // 速い突進が体をすり抜けないよう、前の位置からの線で調べる
	bool hasCelebrated_ = false;

	// 姿勢
	std::vector<QuaternionTransform> pose_;
	std::vector<QuaternionTransform> targetPose_;
	std::vector<QuaternionTransform> blendFromPose_;
	float blendElapsed_ = 0.0f;
	float blendDuration_ = 0.0f;

	// 攻撃と演出
	std::vector<Projectile> projectiles_;
	std::vector<DamageWave> damageWaves_;
	std::vector<uint32_t> actionEffects_; // 動作が終わったら止めるエフェクト
	uint32_t chargeEffect_ = 0;
	uint32_t chargeOrbEffect_ = 0;
	float time_ = 0.0f;
	float glow_ = 0.0f;
	float flash_ = 0.0f;
	float dissolve_ = 0.0f;
	float whirlpool_ = 0.0f;
	float blur_ = 0.0f;        // 衝撃で画面の端をにじませる強さ
	float appliedBlur_ = 0.0f; // ポストプロセスの値へ足した分（戻すときに引く）
	float handHeight_[2] = { 0.0f, 0.0f };
	float handSplashWait_[2] = { 0.0f, 0.0f };
	float rippleTimer_ = 0.0f;
};
