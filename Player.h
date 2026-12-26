#pragma once
#include "Engine/Base/Common.h"
#include "Engine/3d/ModelLoader.h"
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class Input;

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

class Player {
public:
	void Initialize(const std::string& playerDir = "Resources/Characters_v2/Player/");

	// input == nullptr のときは操作を受け付けず、アニメーション補間のみ継続する
	void Update(
		float deltaTime,
		Input* input,
		float cameraYaw,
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
	void ResetToIdle();

	// Skill1 発動タイミング（種植え完了瞬間）のコールバック
	void SetOnPlantSeedsCallback(std::function<void(const Vector3&)> cb) {
		onPlantSeedsCallback_ = std::move(cb);
	}

	// Transform 取得・設定
	struct Transform& GetTransform() { return transform_; }
	const struct Transform& GetTransform() const { return transform_; }
	void SetTransform(const struct Transform& t);
	Vector3 GetPosition() const { return transform_.translate; }
	float GetFacingYaw() const { return facingYaw_; }
	PlayerAnimState GetState() const { return state_; }
	const char* GetStateName() const;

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
		PullToTree
	};

	void LoadAnimationClip(PlayerAnimState state, const std::string& path, bool loop, float speed = 1.0f);
	void AutoDetectVineBone();
	void TransitionTo(PlayerAnimState nextState, float blendDuration = 0.18f, bool forceRestart = false);

	// 行動ロジック
	void HandleInputAndMovement(float dt, Input* input, float cameraYaw, const std::vector<Vector3>& treeTargets);
	void UpdateSkill1(float dt);
	void UpdateSkill2(float dt);
	void UpdateTreeCling(float dt, Input* input, float cameraYaw);
	void UpdatePhysicsAndTransform(float dt);

	// スムーズなスケルトン補間・プロシージャルボーン制御
	void EvaluateClipPose(PlayerAnimState state, float time, std::vector<QuaternionTransform>& outPose) const;
	void UpdateSkeletonBlend(float dt);
	void ApplyProceduralBoneOverrides(std::vector<QuaternionTransform>& pose) const;
	void UploadPoseToSkinningBuffer(const std::vector<QuaternionTransform>& pose);

	bool FindBestTreeTarget(const std::vector<Vector3>& treeTargets, Vector3& outTarget) const;

	std::shared_ptr<Model> baseModel_;
	std::array<AnimClipEntry, static_cast<size_t>(PlayerAnimState::Count)> clips_{};

	// 姿勢・物理
	struct Transform transform_ = {
		{ 1.0f, 1.0f, 1.0f },
		{ 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, -15.0f }
	};
	Vector3 velocity_ = { 0.0f, 0.0f, 0.0f };
	float groundY_ = 0.0f;
	bool isGrounded_ = true;
	float facingYaw_ = 0.0f;
	float modelYawOffset_ = 0.0f; // モデルが後ろ向きに読み込まれる場合は PI (3.14159f) に調整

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
	float grappleMaxRange_ = 65.0f;
	float grappleDefaultDist_ = 18.0f;
	int32_t vineBoneIndex_ = -1;
	int vineLengthAxis_ = 1; // 0:X, 1:Y(Blender標準), 2:Z
	float currentVineLengthScale_ = 1.0f;
	float vineMaxLengthScale_ = 8.0f;
	Vector3 grappleBodyRotOffset_ = { 0.22f, 0.0f, 0.0f }; // 突進時の体傾き(pitch, yaw, roll)

	// TreeCling Idle（足が木に着き、体が斜めの待機姿勢）
	Vector3 treeClingAnchorPos_ = { 0.0f, 0.0f, 0.0f };
	Vector3 treeClingNormal_ = { 0.0f, 0.0f, -1.0f };
	Vector3 treeClingBodyRotOffset_ = { -0.45f, 0.0f, 0.0f }; // 体の傾き(コード・Inspector調整可)
	Vector3 treeClingSurfaceOffset_ = { 0.0f, 0.0f, 0.0f };
};