#pragma once
#include "Engine/Base/Common.h"
#include "Engine/3d/ModelLoader.h"
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class Input;
class StageCollision;

enum class PlayerAnimState : size_t {
	Idle = 0,
	MoveFloat,
	Jump,
	Skill1_PlantSeeds,
	Skill2_VineGrapple,
	TreeClingIdle,
	Victory,
	Defeat,
	Count
};

// カメラ側に求める視点の種類
enum class PlayerViewHint {
	ThirdPerson,     // 通常の三人称
	TreeFirstPerson, // 木に掴まっている間の一人称
	PlantSeeds,      // Skill1: 種を植えて森が芽吹く様子を回り込んで見せる
	Grapple,         // Skill2: 枝を伸ばして木へ飛ぶ間の追いかける視点
	DashSide         // 木からの突進中（着地まで）の横視点
};

// 技の進み具合。演出（粒・光・カメラ）はこれを見て出す
enum class PlayerSkillPhase {
	None,
	PlantSeeds, // Skill1: 種を植える
	ExtendVine, // Skill2: 枝を木へ伸ばす
	PullToTree, // Skill2: 木へ飛ぶ
	Cling,      // Skill2: 木に掴まって狙う
	Dash,       // Skill2突進: 直進
	DashFall    // Skill2突進: 直進後の落下
};

class Player {
public:
	void Initialize(const std::string& playerDir = "Resources/Characters_v2/Player/");

	// input == nullptr のときは操作を受け付けず、アニメーション補間のみ継続する
	void Update(
		float deltaTime,
		Input* input,
		float cameraYaw,
		const Vector3& cameraForward,
		const std::vector<Vector3>& treeTargets);

	void Draw(
		const Matrix4x4& viewMatrix,
		const Matrix4x4& projectionMatrix,
		const Vector3& cameraPosition);

	void DrawImGui();

	// 外部トリガー用API
	void TriggerSkill1PlantSeeds();
	void TriggerSkill2VineGrapple(const std::vector<Vector3>& treeTargets);
	void TriggerTreeClingTest();
	void TriggerVictory();
	void TriggerDefeat();
	void ResetToIdle(); // HP も全回復する

	// 敵との戦い
	float GetHp() const { return hp_; }
	static constexpr float kMaxHp = 100.0f;
	bool IsDefeated() const { return hp_ <= 0.0f; }
	// 突進中で、体当たりの判定があるとき true
	bool IsDashing() const { return grapplePhase_ == GrapplePhase::CameraDash && grapplePhaseTime_ < dashDurationNow_; }
	bool IsInvincible() const { return invincibleTime_ > 0.0f || protectTime_ > 0.0f || IsDashing() || IsDefeated(); }
	// 演出の間の無敵。点滅はせず、風や敵の体にも押されない。毎フレーム呼んでいる間続く
	void Protect(float duration) { if (duration > protectTime_) { protectTime_ = duration; } }
	bool IsProtected() const { return protectTime_ > 0.0f; }
	bool IsGrounded() const { return isGrounded_; }
	bool IsOverWater() const { return isFloorWater_; } // 真下の床が水面
	// 攻撃を受ける。無敵中なら何も起きず false を返す
	bool TakeDamage(float damage, const Vector3& knockbackVelocity);
	// 突進が敵に当たったときの跳ね返り
	void BounceBack(const Vector3& velocity);
	// 風や敵の体に押される（壁や床との当たり判定は保つ）
	void Push(const Vector3& delta);

	// Skill1 発動タイミング（種植え完了瞬間）のコールバック
	void SetOnPlantSeedsCallback(std::function<void(const Vector3&)> cb) {
		onPlantSeedsCallback_ = std::move(cb);
	}

	// 水面に触れたときのコールバック（位置, 移動速度, 強さ 0〜1.6）
	void SetOnWaterContactCallback(std::function<void(const Vector3&, const Vector3&, float)> cb) {
		onWaterContactCallback_ = std::move(cb);
	}

	// 建物との当たり判定を設定し、今いる場所の床へ足を合わせる（nullptr なら高さ一定の平面として動く）
	void SetStageCollision(const StageCollision* stage);
	// 木の幹の当たり判定。掴まるときに足を幹の表面へ合わせる
	void SetTreeCollision(const StageCollision* trees) { trees_ = trees; }
	// 宮殿の大きさ（既定の縮尺の何倍か）と基準の高さ。移動・跳躍・段差・Skill2 の届く距離と高さが追従する
	void SetStageScale(float scale, float baseY);

	// Transform 取得・設定
	struct Transform& GetTransform() { return transform_; }
	const struct Transform& GetTransform() const { return transform_; }
	void SetTransform(const struct Transform& t);
	Vector3 GetPosition() const { return transform_.translate; }
	float GetFacingYaw() const { return facingYaw_; }
	PlayerAnimState GetState() const { return state_; }
	const char* GetStateName() const;

	// カメラ制御用
	PlayerViewHint GetViewHint() const;
	Vector3 GetFacePosition() const;    // 顔の中心（ワールド座標）
	float GetTreeOutwardYaw() const;    // 掴まっている木から離れる向き
	PlayerSkillPhase GetSkillPhase() const;
	float GetSkillProgress() const;     // 今の段階の進み具合 (0〜1)
	// カメラで見せる技の最中（木に掴まって狙っている間は含まない）。この間はボスが止まる
	bool IsInSkillScene() const;
	float GetSkill1TriggerRatio() const { return skill1TriggerRatio_; }
	Vector3 GetVinePosition() const;    // 伸ばす枝の付け根（ワールド座標）
	Vector3 GetGrappleTarget() const { return grappleTargetPos_; }
	Vector3 GetVelocity() const { return velocity_; }
	Vector3 GetDashDirection() const { return dashDir_; }
	// 狙いが定まっている部位。次の突進はカメラの向きではなくここへ飛ぶ（nullptr なら狙いなし）
	void SetDashTarget(const Vector3* target);
	float GetDashReach() const { return dashSpeed_ * speedScale_ * dashDuration_ * speedScale_ * kDashStretch; }
	// Skill2 の発動から木に掴まり、突進して着地するまで true
	bool IsUsingTreeSkill() const {
		return state_ == PlayerAnimState::Skill2_VineGrapple || state_ == PlayerAnimState::TreeClingIdle;
	}

	// Skill2（枝伸ばし）＆ TreeCling（木掴まり）の調整用パラメータ
	void SetVineBoneName(const std::string& boneName);
	void SetVineLengthScale(float scale) { vineMaxLengthScale_ = scale; }
	void SetGrappleBodyRotOffset(const Vector3& eulerRad) { grappleBodyRotOffset_ = eulerRad; }
	void SetTreeClingBodyRotOffset(const Vector3& eulerRad) { treeClingBodyRotOffset_ = eulerRad; }
	void SetTreeClingSurfaceOffset(const Vector3& offset) { treeClingSurfaceOffset_ = offset; }
	void SetModelYawOffset(float yawRad) { modelYawOffset_ = yawRad; }
	void SetGroundY(float y) { groundY_ = y; }

	std::shared_ptr<Model> GetBaseModel() const { return baseModel_; }

private:
	struct AnimClipEntry {
		bool loaded = false;
		bool loop = true;
		float playbackSpeed = 1.0f;
		Animation clip;
	};

	enum class GrapplePhase {
		None,
		ExtendVine,
		PullToTree,
		CameraDash // 木掴まり中のSkill2: カメラ方向へ突進し、着地まで続く
	};

	void LoadAnimationClip(PlayerAnimState state, const std::string& path, bool loop, float speed = 1.0f);
	void AutoDetectVineBone();
	void TransitionTo(PlayerAnimState nextState, float blendDuration = 0.18f, bool forceRestart = false);

	// 行動ロジック
	void HandleInputAndMovement(float dt, Input* input, float cameraYaw, const std::vector<Vector3>& treeTargets);
	void UpdateSkill1(float dt);
	void UpdateSkill2(float dt);
	void StartCameraDash();
	void UpdateCameraDash(float dt);
	void UpdateTreeCling(float dt, Input* input, float cameraYaw);
	void UpdatePhysicsAndTransform(float dt);

	// ステージとの当たり判定
	float GetFeetY() const { return isGrounded_ ? groundY_ : transform_.translate.y - currentHoverOffset_; }
	void MoveWithCollision(const Vector3& delta, float dt);
	Vector3 JointToWorld(int32_t joint, float alongBone) const;
	void UpdateFloor(float fromFeetY);
	void UpdateWaterContact(float dt);
	void CancelGrapple();

	// スムーズなスケルトン補間・プロシージャルボーン制御
	void EvaluateClipPose(PlayerAnimState state, float time, std::vector<QuaternionTransform>& outPose) const;
	void UpdateSkeletonBlend(float dt);
	void ApplyProceduralBoneOverrides(std::vector<QuaternionTransform>& pose) const;

	// 掴まれる一番良い木を選び、幹の表面の掴まる位置を返す
	bool FindBestTreeTarget(const std::vector<Vector3>& treeTargets, Vector3& outTarget) const;
	// 柵や壁に引っかからずに飛び移れる高さを、低い方から探す
	bool FindClingPoint(const Vector3& tree, const Vector3& direction, Vector3& outPoint) const;
	bool IsGrapplePathClear(const Vector3& end) const;

	std::shared_ptr<Model> baseModel_;
	std::array<AnimClipEntry, static_cast<size_t>(PlayerAnimState::Count)> clips_{};

	// 姿勢・物理
	struct Transform transform_ = {
		{ 1.0f, 1.0f, 1.0f },
		{ 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, -15.0f }
	};
	Vector3 velocity_ = { 0.0f, 0.0f, 0.0f };
	float groundY_ = 0.0f;       // 真下の床の高さ
	float groundVisualY_ = 0.0f; // 段差でガクつかないようにならした表示用の高さ
	bool isGrounded_ = true;
	float hp_ = kMaxHp;
	float invincibleTime_ = 0.0f; // 攻撃を受けた直後の無敵時間
	float protectTime_ = 0.0f;    // 演出の間の無敵時間
	float hitFlash_ = 0.0f;
	float facingYaw_ = 0.0f;
	float modelYawOffset_ = 0.0f; // モデルが後ろ向きに読み込まれる場合は PI (3.14159f) に調整

	// ステージとの当たり判定
	const StageCollision* stage_ = nullptr;
	const StageCollision* trees_ = nullptr;
	// 下の距離・速さの値は宮殿の既定の縮尺での値。長さには stageScale_、速さには speedScale_ を掛けて使う。
	// 重力は変えないので、速さを長さの平方根に比例させると、どの大きさでも同じ段差・同じ距離を越えられる
	float stageScale_ = 1.0f;
	float speedScale_ = 1.0f;
	float stageBaseY_ = 0.0f;
	float bodyRadius_ = 0.28f;
	float bodyHeight_ = 1.05f;
	float stepHeight_ = 0.45f; // これ以下の段差は歩いて上り下りできる
	bool isFloorWater_ = false;

	// 水面の演出
	std::function<void(const Vector3&, const Vector3&, float)> onWaterContactCallback_;
	bool wasTouchingWater_ = true; // 開始直後に水しぶきを出さない
	float waterStepDistance_ = 0.0f;
	float waterIdleTime_ = 0.0f;
	float landingSpeed_ = 0.0f;
	float waterFootSide_ = 1.0f;

	// 精霊浮遊パラメータ
	float moveSpeed_ = 9.0f;
	float moveAccel_ = 14.0f;
	float turnSpeed_ = 12.0f;
	float jumpVelocity_ = 10.5f;
	float gravity_ = 26.0f;
	float floatHoverHeight_ = 0.35f;
	float floatBobAmplitude_ = 0.14f;
	float floatBobFrequency_ = 2.6f;
	float floatPhase_ = 0.0f;
	float currentHoverOffset_ = 0.0f;
	float currentPitch_ = 0.0f;
	float currentRoll_ = 0.0f;

	// ステート & クロスフェード補間
	PlayerAnimState state_ = PlayerAnimState::Idle;
	float stateTime_ = 0.0f;
	float animTime_ = 0.0f;

	bool isBlending_ = false;
	float blendElapsed_ = 0.0f;
	float blendDuration_ = 0.18f;
	std::vector<QuaternionTransform> prevBlendPose_;
	std::vector<QuaternionTransform> currentPose_;
	std::vector<QuaternionTransform> targetPose_;

	// Skill 1 (PlantSeeds)
	bool skill1TriggeredEffect_ = false;
	float skill1TriggerRatio_ = 0.45f;
	std::function<void(const Vector3&)> onPlantSeedsCallback_;

	// Skill 2 (VineGrapple)
	GrapplePhase grapplePhase_ = GrapplePhase::None;
	Vector3 grappleStartPos_ = { 0.0f, 0.0f, 0.0f };
	Vector3 grappleTargetPos_ = { 0.0f, 0.0f, 0.0f };
	Vector3 grappleDir_ = { 0.0f, 0.0f, 1.0f };
	float grapplePhaseTime_ = 0.0f;
	float grappleExtendDuration_ = 0.25f;
	float grapplePullSpeed_ = 38.0f;
	float grappleBlockedTime_ = 0.0f; // 建物に引っかかって進めない時間
	float grappleMaxRange_ = 65.0f;
	int32_t vineBoneIndex_ = -1;
	int vineLengthAxis_ = 1; // 0:X, 1:Y(Blender標準), 2:Z
	float currentVineLengthScale_ = 1.0f;
	float vineMaxLengthScale_ = 8.0f;
	std::vector<Vector3> treeTargets_; // 掴まれる木（植物が育っていないときは空）
	Vector3 cameraForward_ = { 0.0f, 0.0f, 1.0f };
	Vector3 dashDir_ = { 0.0f, 0.0f, 1.0f };
	float playAreaTop_ = 12.0f; // 足元がこれより上へは行けない（屋根に登って外へ出るのを防ぐ）
	float dashSpeed_ = 16.0f;
	float dashDuration_ = 0.85f;   // 直進する時間（この後は重力で落下）
	float dashDurationNow_ = 0.85f; // 今の突進の直進時間。狙った部位が遠ければ延ばす
	static constexpr float kDashStretch = 1.8f; // 狙いが定まっているときに延ばせる倍率
	bool hasDashTarget_ = false;
	Vector3 dashTarget_ = { 0.0f, 0.0f, 0.0f };
	float dashRampTime_ = 0.15f;   // 最高速に達するまでの時間
	Vector3 grappleBodyRotOffset_ = { 0.22f, 0.0f, 0.0f }; // 突進時の体傾き(pitch, yaw, roll)

	// TreeCling Idle（足が木に着き、体が斜めの待機姿勢）
	Vector3 treeClingAnchorPos_ = { 0.0f, 0.0f, 0.0f };
	Vector3 treeClingNormal_ = { 0.0f, 0.0f, -1.0f };
	Vector3 treeClingBodyRotOffset_ = { -0.45f, 0.0f, 0.0f }; // 体の傾き(コード・Inspector調整可)
	Vector3 treeClingSurfaceOffset_ = { 0.0f, 0.0f, 0.0f };
};