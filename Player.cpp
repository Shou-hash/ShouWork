#define NOMINMAX
#include "Player.h"
#include "StageCollision.h"
#include "Engine/Base/BaseScene.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/3d/SkeletonPose.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <format>
#include <numbers>

namespace {
	constexpr float kPi = std::numbers::pi_v<float>;
	constexpr float kTwoPi = kPi * 2.0f;

	Vector3 VecAdd(const Vector3& a, const Vector3& b) {
		return { a.x + b.x, a.y + b.y, a.z + b.z };
	}

	Vector3 VecSub(const Vector3& a, const Vector3& b) {
		return { a.x - b.x, a.y - b.y, a.z - b.z };
	}

	Vector3 VecMul(const Vector3& v, float s) {
		return { v.x * s, v.y * s, v.z * s };
	}

	float VecLengthSq(const Vector3& v) {
		return v.x * v.x + v.y * v.y + v.z * v.z;
	}

	float VecLength(const Vector3& v) {
		return std::sqrt(VecLengthSq(v));
	}

	Vector3 VecNormalize(const Vector3& v, const Vector3& fallback = { 0.0f, 0.0f, 1.0f }) {
		float lenSq = VecLengthSq(v);
		if (lenSq < 1e-10f) { return fallback; }
		float inv = 1.0f / std::sqrt(lenSq);
		return { v.x * inv, v.y * inv, v.z * inv };
	}

	Vector3 VecLerp(const Vector3& a, const Vector3& b, float t) {
		return {
			a.x + (b.x - a.x) * t,
			a.y + (b.y - a.y) * t,
			a.z + (b.z - a.z) * t
		};
	}

	float LerpFloat(float a, float b, float t) {
		return a + (b - a) * t;
	}

	float WrapAngle(float angle) {
		while (angle > kPi) { angle -= kTwoPi; }
		while (angle < -kPi) { angle += kTwoPi; }
		return angle;
	}

	float LerpAngle(float current, float target, float t) {
		float diff = WrapAngle(target - current);
		return WrapAngle(current + diff * std::clamp(t, 0.0f, 1.0f));
	}

	float SmoothStep01(float t) {
		float x = std::clamp(t, 0.0f, 1.0f);
		return x * x * (3.0f - 2.0f * x);
	}

	std::string ToLowerCopy(std::string s) {
		std::transform(s.begin(), s.end(), s.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return s;
	}
}

void Player::Initialize(const std::string& playerDir) {
	clips_ = {};
	state_ = PlayerAnimState::Idle;
	stateTime_ = 0.0f;
	animTime_ = 0.0f;
	isBlending_ = false;
	velocity_ = { 0.0f, 0.0f, 0.0f };
	groundY_ = transform_.translate.y;
	isGrounded_ = true;
	facingYaw_ = transform_.rotate.y;

	// 1. ベースモデル読み込み（Player_Idle.glb を優先、無ければ Player.glb にフォールバック）
	std::error_code ec;
	const std::string idlePath = playerDir + "Player_Idle.glb";
	const std::string fallbackPath = playerDir + "Player.glb";

	if (std::filesystem::exists(idlePath, ec) && !ec) {
		baseModel_ = Model::CreateFromFile(idlePath, "Player_Base");
	}
	else if (std::filesystem::exists(fallbackPath, ec) && !ec) {
		baseModel_ = Model::CreateFromFile(fallbackPath, "Player_Base");
	}
	else {
		DebugConsole::LogError("Player base model not found in: " + playerDir);
		return;
	}

	if (!baseModel_) {
		return;
	}

	// Idle クリップ登録（ベースモデル自身に既に含まれていればそのまま使用）
	if (!baseModel_->animations.empty()) {
		auto& idleEntry = clips_[static_cast<size_t>(PlayerAnimState::Idle)];
		idleEntry.loaded = true;
		idleEntry.loop = true;
		idleEntry.playbackSpeed = 1.0f;
		idleEntry.clip = baseModel_->animations[0];
	}

	// 2. 各アクションGLBからアニメーションクリップのみ抽出（メッシュ二重常駐を避ける）
	LoadAnimationClip(PlayerAnimState::MoveFloat, playerDir + "Player_Move_Float.glb", true, 1.0f);
	LoadAnimationClip(PlayerAnimState::Jump, playerDir + "Player_Jump.glb", false, 1.0f);
	LoadAnimationClip(PlayerAnimState::Skill1_PlantSeeds, playerDir + "Player_Skill1_PlantSeeds.glb", false, 1.0f);
	LoadAnimationClip(PlayerAnimState::Skill2_VineGrapple, playerDir + "Player_Skill2_VineGrapple.glb", false, 1.0f);
	LoadAnimationClip(PlayerAnimState::TreeClingIdle, playerDir + "Player_TreeCling_Idle.glb", true, 1.0f);
	LoadAnimationClip(PlayerAnimState::Victory, playerDir + "Player_Victory.glb", false, 1.0f);
	LoadAnimationClip(PlayerAnimState::Defeat, playerDir + "Player_Defeat.glb", false, 1.0f);

	// 初期ポーズ配列を確保
	const size_t jointCount = baseModel_->skeleton.joints.size();
	currentPose_.resize(jointCount);
	prevBlendPose_.resize(jointCount);
	targetPose_.resize(jointCount);
	for (size_t i = 0; i < jointCount; ++i) {
		currentPose_[i] = baseModel_->skeleton.joints[i].transform;
	}

	for (auto& inst : baseModel_->instances) {
		if (inst.materialData) { inst.materialData->surfaceType = 1.0f; } // 砂漠化しても砂をかぶらない
	}

	AutoDetectVineBone();
	EvaluateClipPose(PlayerAnimState::Idle, 0.0f, currentPose_);
	SkeletonPose::Apply(*baseModel_, currentPose_);

	DebugConsole::LogInfo("Player initialized with 8 animation states.");
}

void Player::LoadAnimationClip(PlayerAnimState state, const std::string& path, bool loop, float speed) {
	std::error_code ec;
	if (!std::filesystem::exists(path, ec) || ec) {
		DebugConsole::LogWarning("Player animation file not found: " + path);
		return;
	}
	auto tempModel = Model::CreateFromFile(path, "PlayerClipTemp");
	if (!tempModel || tempModel->animations.empty()) {
		DebugConsole::LogWarning("No animation clip inside: " + path);
		return;
	}
	auto& entry = clips_[static_cast<size_t>(state)];
	entry.loaded = true;
	entry.loop = loop;
	entry.playbackSpeed = speed;
	entry.clip = tempModel->animations[0];
}

void Player::AutoDetectVineBone() {
	vineBoneIndex_ = -1;
	if (!baseModel_) { return; }

	static const char* kCandidates[] = {
		"vine", "branch", "tendril", "twig", "shoot", "sprout", "leaf", "head"
	};

	for (const char* key : kCandidates) {
		for (size_t i = 0; i < baseModel_->skeleton.joints.size(); ++i) {
			std::string lower = ToLowerCopy(baseModel_->skeleton.joints[i].name);
			if (lower.find(key) != std::string::npos) {
				vineBoneIndex_ = static_cast<int32_t>(i);
				return;
			}
		}
	}
}

void Player::SetVineBoneName(const std::string& boneName) {
	if (!baseModel_) { return; }
	auto it = baseModel_->skeleton.jointMap.find(boneName);
	if (it != baseModel_->skeleton.jointMap.end()) {
		vineBoneIndex_ = it->second;
	}
}

void Player::SetTransform(const struct Transform& t) {
	transform_ = t;
	facingYaw_ = WrapAngle(t.rotate.y - modelYawOffset_);
	if (isGrounded_) {
		groundY_ = t.translate.y - currentHoverOffset_;
		groundVisualY_ = groundY_;
	}
}

void Player::SetStageCollision(const StageCollision* stage) {
	stage_ = stage;
	if (stage_ && stage_->IsReady()) {
		UpdateFloor(transform_.translate.y);
		groundVisualY_ = groundY_;
		transform_.translate.y = groundY_ + currentHoverOffset_;
		wasTouchingWater_ = true;
	}
}

void Player::SetStageScale(float scale, float baseY) {
	stageScale_ = std::max(scale, 0.05f);
	speedScale_ = std::sqrt(stageScale_);
	stageBaseY_ = baseY;
}

void Player::MoveWithCollision(const Vector3& delta, float dt) {
	if (!stage_ || !stage_->IsReady()) {
		transform_.translate = VecAdd(transform_.translate, delta);
		return;
	}
	const Vector3 feet = { transform_.translate.x, GetFeetY(), transform_.translate.z };
	Vector3 limited = delta;
	limited.y = std::min(limited.y, std::max(stageBaseY_ + playAreaTop_ * stageScale_ - feet.y, 0.0f));
	const Vector3 moved = VecSub(stage_->MoveBody(feet, limited, bodyRadius_, bodyHeight_, stepHeight_ * stageScale_), feet);
	transform_.translate = VecAdd(transform_.translate, moved);

	// 壁に当たった分だけ速度を落とす（押し戻しで加速はさせない）
	if (dt > 1e-5f) {
		const float speed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
		const float movedSpeed = std::sqrt(moved.x * moved.x + moved.z * moved.z) / dt;
		if (movedSpeed < speed * 0.98f && movedSpeed > 1e-4f) {
			velocity_.x = moved.x / dt;
			velocity_.z = moved.z / dt;
		}
		else if (movedSpeed <= 1e-4f) {
			velocity_.x = 0.0f;
			velocity_.z = 0.0f;
		}
	}
	if (delta.y > 0.0f && moved.y < delta.y * 0.5f) {
		velocity_.y = std::min(velocity_.y, 0.0f); // 天井
	}
}

void Player::UpdateFloor(float fromFeetY) {
	if (!stage_ || !stage_->IsReady()) { return; }
	const StageFloor floor = stage_->FindFloor(transform_.translate.x, transform_.translate.z, fromFeetY + stepHeight_ * stageScale_);
	if (floor.hit) {
		groundY_ = floor.y;
		isFloorWater_ = floor.isWater;
	}
}

void Player::UpdateWaterContact(float dt) {
	if (!onWaterContactCallback_) { return; }
	const float heightAboveFloor = transform_.translate.y - groundY_;
	const bool isTouching = isFloorWater_ && heightAboveFloor < 0.4f && state_ != PlayerAnimState::TreeClingIdle;
	Vector3 contactPos = { transform_.translate.x, groundY_, transform_.translate.z };

	if (isTouching && !wasTouchingWater_) {
		// 踏み込み・着水: 落ちた高さに応じて大きくする
		onWaterContactCallback_(contactPos, velocity_, std::clamp(0.7f + landingSpeed_ / speedScale_ * 0.07f, 0.7f, 1.6f));
		waterStepDistance_ = 0.0f;
		waterIdleTime_ = 0.0f;
	}
	else if (isTouching) {
		const float speed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
		waterStepDistance_ += speed * dt;
		waterIdleTime_ += dt;
		if (waterStepDistance_ >= 0.8f) {
			// 1歩ごとに左右の足元へ交互に出す
			constexpr float kFootOffset = 0.12f;
			contactPos.x += std::cos(facingYaw_) * kFootOffset * waterFootSide_;
			contactPos.z -= std::sin(facingYaw_) * kFootOffset * waterFootSide_;
			waterFootSide_ = -waterFootSide_;
			waterStepDistance_ = 0.0f;
			waterIdleTime_ = 0.0f;
			onWaterContactCallback_(contactPos, velocity_, std::clamp(speed / (20.0f * speedScale_), 0.3f, 0.6f));
		}
		else if (waterIdleTime_ >= 1.3f) {
			waterIdleTime_ = 0.0f;
			onWaterContactCallback_(contactPos, { 0.0f, 0.0f, 0.0f }, 0.15f); // 静止中の弱い波紋
		}
	}
	wasTouchingWater_ = isTouching;
}

void Player::CancelGrapple() {
	grapplePhase_ = GrapplePhase::None;
	currentVineLengthScale_ = 1.0f;
	velocity_ = { 0.0f, 0.0f, 0.0f };
	isGrounded_ = false;
	TransitionTo(PlayerAnimState::Jump, 0.2f, true);
}

const char* Player::GetStateName() const {
	switch (state_) {
	case PlayerAnimState::Idle:               return "Idle";
	case PlayerAnimState::MoveFloat:          return "Move_Float";
	case PlayerAnimState::Jump:               return "Jump";
	case PlayerAnimState::Skill1_PlantSeeds:  return "Skill1_PlantSeeds";
	case PlayerAnimState::Skill2_VineGrapple: return "Skill2_VineGrapple";
	case PlayerAnimState::TreeClingIdle:      return "TreeCling_Idle";
	case PlayerAnimState::Victory:            return "Victory";
	case PlayerAnimState::Defeat:             return "Defeat";
	default:                                  return "Unknown";
	}
}

void Player::TransitionTo(PlayerAnimState nextState, float blendDuration, bool forceRestart) {
	if (state_ == nextState && !forceRestart) {
		return;
	}
	// 現在の実描画ポーズ（ブレンド途中でもそのまま）を保存することでガクつきを完全に防止
	prevBlendPose_ = currentPose_;
	state_ = nextState;
	stateTime_ = 0.0f;
	animTime_ = 0.0f;
	blendElapsed_ = 0.0f;
	blendDuration_ = std::max(blendDuration, 0.02f);
	isBlending_ = !prevBlendPose_.empty();
}

void Player::TriggerSkill1PlantSeeds() {
	// 突進中・木に掴まっている間は使用不可
	if (state_ == PlayerAnimState::Skill2_VineGrapple || state_ == PlayerAnimState::TreeClingIdle) { return; }
	skill1TriggeredEffect_ = false;
	TransitionTo(PlayerAnimState::Skill1_PlantSeeds, 0.14f, true);
}

bool Player::FindBestTreeTarget(const std::vector<Vector3>& treeTargets, Vector3& outTarget) const {
	const Vector3 forward = { std::sin(facingYaw_), 0.0f, std::cos(facingYaw_) };
	bool found = false;
	float bestScore = -1e9f;

	for (const Vector3& tree : treeTargets) {
		Vector3 toTree = VecSub(tree, transform_.translate);
		float dist = VecLength(toTree);
		if (dist < 2.0f * stageScale_ || dist > grappleMaxRange_ * stageScale_) { continue; }

		Vector3 dirHoriz = VecNormalize({ toTree.x, 0.0f, toTree.z }, forward);
		float align = dirHoriz.x * forward.x + dirHoriz.z * forward.z;
		if (align < 0.35f) { continue; } // 前方コーン内の木を優先

		float score = align * 100.0f - dist / stageScale_;
		Vector3 point{};
		if (score > bestScore && FindClingPoint(tree, dirHoriz, point)) {
			bestScore = score;
			outTarget = point;
			found = true;
		}
	}
	return found;
}

bool Player::FindClingPoint(const Vector3& tree, const Vector3& direction, Vector3& outPoint) const {
	constexpr float kHeights[] = { 2.0f, 2.6f, 3.2f, 4.0f, 5.0f };
	constexpr float kTrunkRadius = 0.6f; // 幹の表面が見つからないときの、幹の中心からの距離
	constexpr float kFootGap = 0.30f;    // 幹の表面から体の中心まで（体の大きさなので倍率を掛けない）
	const float top = stageBaseY_ + playAreaTop_ * stageScale_;
	const bool hasStage = stage_ && stage_->IsReady();
	bool found = false;

	for (const float height : kHeights) {
		// 少し高い位置の幹に掴まる
		const float y = std::max(tree.y + height * stageScale_, transform_.translate.y + stageScale_);
		if (hasStage && y > top) { break; } // 屋根の上の木には届かない
		Vector3 point = { tree.x - direction.x * kTrunkRadius * stageScale_, y, tree.z - direction.z * kTrunkRadius * stageScale_ };
		if (trees_ && trees_->IsReady()) {
			const float reach = 1.6f * stageScale_;
			const Vector3 from = { tree.x - direction.x * reach, y + bodyHeight_ * 0.3f, tree.z - direction.z * reach };
			float t = 0.0f;
			if (trees_->Raycast(from, { tree.x, from.y, tree.z }, t)) {
				const float distance = reach * (1.0f - t) + kFootGap;
				point.x = tree.x - direction.x * distance;
				point.z = tree.z - direction.z * distance;
			}
		}
		if (!hasStage) {
			outPoint = point;
			return true;
		}
		// 建物の向こう側や、足場の無いステージ外の木は選ばない
		const Vector3 chest = { transform_.translate.x, GetFeetY() + bodyHeight_ * 0.7f, transform_.translate.z };
		float t = 0.0f;
		if (stage_->Raycast(chest, { point.x, point.y + bodyHeight_ * 0.7f, point.z }, t) || !stage_->FindFloor(point.x, point.z, point.y).hit) { continue; }
		if (IsGrapplePathClear(point)) {
			outPoint = point;
			return true;
		}
		if (!found) {
			outPoint = point; // 体がかすめる物があっても、途中で乗り越えて届く
			found = true;
		}
	}
	return found;
}

bool Player::IsGrapplePathClear(const Vector3& end) const {
	const Vector3 start = { transform_.translate.x, GetFeetY(), transform_.translate.z };
	const Vector3 forward = VecNormalize({ end.x - start.x, 0.0f, end.z - start.z });
	const Vector3 right = { forward.z * bodyRadius_, 0.0f, -forward.x * bodyRadius_ };
	for (const float height : { stepHeight_ * stageScale_ + 0.05f, std::max(bodyHeight_, stepHeight_ * stageScale_ + 0.3f) }) {
		for (const float side : { -1.0f, 1.0f }) {
			const Vector3 offset = { right.x * side, height, right.z * side };
			float t = 0.0f;
			if (stage_->Raycast(VecAdd(start, offset), VecAdd(end, offset), t)) { return false; }
		}
	}
	return true;
}

PlayerViewHint Player::GetViewHint() const {
	if (state_ == PlayerAnimState::TreeClingIdle) {
		return PlayerViewHint::TreeFirstPerson;
	}
	if (state_ == PlayerAnimState::Skill2_VineGrapple && grapplePhase_ != GrapplePhase::None) {
		return (grapplePhase_ == GrapplePhase::CameraDash) ? PlayerViewHint::DashSide : PlayerViewHint::Grapple;
	}
	if (state_ == PlayerAnimState::Skill1_PlantSeeds) {
		return PlayerViewHint::PlantSeeds;
	}
	return PlayerViewHint::ThirdPerson;
}

PlayerSkillPhase Player::GetSkillPhase() const {
	switch (state_) {
	case PlayerAnimState::Skill1_PlantSeeds: return PlayerSkillPhase::PlantSeeds;
	case PlayerAnimState::TreeClingIdle:     return PlayerSkillPhase::Cling;
	case PlayerAnimState::Skill2_VineGrapple:
		switch (grapplePhase_) {
		case GrapplePhase::ExtendVine: return PlayerSkillPhase::ExtendVine;
		case GrapplePhase::PullToTree: return PlayerSkillPhase::PullToTree;
		case GrapplePhase::CameraDash: return IsDashing() ? PlayerSkillPhase::Dash : PlayerSkillPhase::DashFall;
		default: break;
		}
		break;
	default: break;
	}
	return PlayerSkillPhase::None;
}

bool Player::IsInSkillScene() const {
	const PlayerSkillPhase phase = GetSkillPhase();
	return phase != PlayerSkillPhase::None && phase != PlayerSkillPhase::Cling;
}

float Player::GetSkillProgress() const {
	switch (GetSkillPhase()) {
	case PlayerSkillPhase::PlantSeeds: {
		const auto& entry = clips_[static_cast<size_t>(PlayerAnimState::Skill1_PlantSeeds)];
		return std::clamp(animTime_ / (entry.loaded ? std::max(entry.clip.duration, 0.05f) : 1.2f), 0.0f, 1.0f);
	}
	case PlayerSkillPhase::ExtendVine:
		return std::clamp(grapplePhaseTime_ / std::max(grappleExtendDuration_, 0.05f), 0.0f, 1.0f);
	case PlayerSkillPhase::PullToTree: {
		const float total = std::max(VecLength(VecSub(grappleTargetPos_, grappleStartPos_)), 0.1f);
		return std::clamp(1.0f - VecLength(VecSub(grappleTargetPos_, transform_.translate)) / total, 0.0f, 1.0f);
	}
	case PlayerSkillPhase::Dash:
		return std::clamp(grapplePhaseTime_ / std::max(dashDurationNow_, 0.05f), 0.0f, 1.0f);
	default:
		return 0.0f;
	}
}

void Player::SetDashTarget(const Vector3* target) {
	hasDashTarget_ = (target != nullptr);
	if (target) { dashTarget_ = *target; }
}

Vector3 Player::GetFacePosition() const {
	int32_t head = -1;
	if (baseModel_) {
		const auto it = baseModel_->skeleton.jointMap.find("head");
		if (it != baseModel_->skeleton.jointMap.end()) { head = it->second; }
	}
	// ボーン原点は首の付け根なので、ボーンのY軸方向へ少し上げて顔の中心にする
	return JointToWorld(head, 0.12f);
}

Vector3 Player::GetVinePosition() const {
	return JointToWorld(vineBoneIndex_, 0.0f);
}

Vector3 Player::JointToWorld(int32_t joint, float alongBone) const {
	Vector3 local = { 0.0f, 0.85f, 0.0f }; // ボーンが無い場合のおおよその顔の高さ
	if (baseModel_ && joint >= 0 && static_cast<size_t>(joint) < baseModel_->skeleton.joints.size()) {
		const Matrix4x4& m = baseModel_->skeleton.joints[joint].skeletonSpaceMatrix;
		local = {
			m.m[3][0] + m.m[1][0] * alongBone,
			m.m[3][1] + m.m[1][1] * alongBone,
			m.m[3][2] + m.m[1][2] * alongBone
		};
	}
	return ::Transform(local, MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate));
}

float Player::GetTreeOutwardYaw() const {
	return std::atan2(treeClingNormal_.x, treeClingNormal_.z);
}

void Player::StartCameraDash() {
	dashDir_ = VecNormalize(cameraForward_, { std::sin(facingYaw_), 0.0f, std::cos(facingYaw_) });
	dashDurationNow_ = dashDuration_ * speedScale_;
	if (hasDashTarget_) {
		// 狙いが定まっていれば、目からではなく体の中心から部位へ真っすぐ飛び、届くまで直進する
		const Vector3 body = VecAdd(transform_.translate, { 0.0f, bodyHeight_ * 0.5f, 0.0f });
		const Vector3 toTarget = VecSub(dashTarget_, body);
		dashDir_ = VecNormalize(toTarget, dashDir_);
		const float needed = VecLength(toTarget) / (dashSpeed_ * speedScale_) + dashRampTime_;
		dashDurationNow_ = std::clamp(needed, dashDurationNow_, dashDuration_ * speedScale_ * kDashStretch);
	}
	facingYaw_ = std::atan2(dashDir_.x, dashDir_.z);
	grapplePhase_ = GrapplePhase::CameraDash;
	grapplePhaseTime_ = 0.0f;
	currentVineLengthScale_ = 1.0f; // 突進では枝を伸ばさない
	velocity_ = { 0.0f, 0.0f, 0.0f };
	isGrounded_ = false;
	TransitionTo(PlayerAnimState::Skill2_VineGrapple, 0.12f, true);
}

void Player::UpdateCameraDash(float dt) {
	const float prevFeetY = GetFeetY();
	const float maxGroundSpeed = moveSpeed_ * speedScale_;
	const bool isThrusting = (grapplePhaseTime_ < dashDurationNow_);
	if (isThrusting) {
		const float ramp = SmoothStep01(grapplePhaseTime_ / std::max(dashRampTime_, 0.01f));
		velocity_ = VecMul(dashDir_, dashSpeed_ * speedScale_ * ramp);
	}
	else {
		// 直進後は通常の移動速度まで減速しながら落下する
		const float horizSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
		if (horizSpeed > maxGroundSpeed) {
			const float scale = LerpFloat(horizSpeed, maxGroundSpeed, 1.0f - std::exp(-3.0f * dt)) / horizSpeed;
			velocity_.x *= scale;
			velocity_.z *= scale;
		}
		if (velocity_.y > 0.0f) {
			velocity_.y *= std::exp(-4.0f * dt); // 上向き突進で飛びすぎないよう抑える
		}
		velocity_.y -= gravity_ * dt;
	}
	const float expected = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
	MoveWithCollision(VecMul(velocity_, dt), dt);
	if (isThrusting && expected > 2.0f) {
		const float actual = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
		if (actual < expected * 0.35f) {
			grapplePhaseTime_ = dashDurationNow_; // 壁に正面から当たったら直進をやめて落下する
		}
	}
	UpdateFloor(std::max(prevFeetY, GetFeetY()));

	const float landY = groundY_ + currentHoverOffset_;
	if (transform_.translate.y <= landY) {
		transform_.translate.y = landY;
		// 地面すれすれの水平突進は、直進が終わるまで着地扱いにしない
		if (!isThrusting || dashDir_.y < -0.1f) {
			const float horizSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
			if (horizSpeed > maxGroundSpeed) {
				velocity_.x *= maxGroundSpeed / horizSpeed;
				velocity_.z *= maxGroundSpeed / horizSpeed;
			}
			velocity_.y = 0.0f;
			isGrounded_ = true;
			groundVisualY_ = groundY_;
			grapplePhase_ = GrapplePhase::None;
			TransitionTo(PlayerAnimState::MoveFloat, 0.25f);
			return;
		}
	}

	const float horiz = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
	const float travelPitch = std::atan2(-velocity_.y, std::max(horiz, 1.0f));
	const float rotBlend = std::min(1.0f, dt * 10.0f);
	transform_.rotate.x = LerpFloat(transform_.rotate.x, travelPitch * 0.4f + grappleBodyRotOffset_.x, rotBlend);
	transform_.rotate.y = WrapAngle(facingYaw_ + modelYawOffset_ + grappleBodyRotOffset_.y);
	transform_.rotate.z = LerpFloat(transform_.rotate.z, grappleBodyRotOffset_.z, rotBlend);
}

void Player::TriggerSkill2VineGrapple(const std::vector<Vector3>& treeTargets) {
	if (treeTargets.empty()) {
		DebugConsole::LogInfo("Skill2 unavailable: no plants have grown yet (use Skill1 first).");
		return;
	}
	// 木に掴まっている間は、枝を使わずカメラの向いている方向へ突進する
	if (state_ == PlayerAnimState::TreeClingIdle) {
		StartCameraDash();
		return;
	}
	if (GetViewHint() == PlayerViewHint::DashSide) { return; } // 突進中の再発動は無効

	Vector3 target{};
	if (!FindBestTreeTarget(treeTargets, target)) {
		DebugConsole::LogInfo("Skill2 unavailable: no reachable tree in front of the player.");
		return;
	}
	grappleStartPos_ = transform_.translate;
	grappleTargetPos_ = target;
	grappleBlockedTime_ = 0.0f;

	Vector3 diff = VecSub(grappleTargetPos_, grappleStartPos_);
	grappleDir_ = VecNormalize(diff, { std::sin(facingYaw_), 0.0f, std::cos(facingYaw_) });
	facingYaw_ = std::atan2(grappleDir_.x, grappleDir_.z);

	// 木の表面側法線（木からプレイヤー側を向く）を記憶して TreeCling 時の足位置に使う
	treeClingNormal_ = VecNormalize({ -grappleDir_.x, 0.0f, -grappleDir_.z }, { 0.0f, 0.0f, -1.0f });

	grapplePhase_ = GrapplePhase::ExtendVine;
	grapplePhaseTime_ = 0.0f;
	currentVineLengthScale_ = 1.0f;
	velocity_ = { 0.0f, 0.0f, 0.0f };
	isGrounded_ = false;

	TransitionTo(PlayerAnimState::Skill2_VineGrapple, 0.12f, true);
}

void Player::TriggerTreeClingTest() {
	treeClingAnchorPos_ = transform_.translate;
	treeClingNormal_ = { -std::sin(facingYaw_), 0.0f, -std::cos(facingYaw_) };
	velocity_ = { 0.0f, 0.0f, 0.0f };
	isGrounded_ = false;
	grapplePhase_ = GrapplePhase::None;
	currentVineLengthScale_ = 1.0f;
	TransitionTo(PlayerAnimState::TreeClingIdle, 0.20f, true);
}

void Player::TriggerVictory() {
	grapplePhase_ = GrapplePhase::None;
	currentVineLengthScale_ = 1.0f;
	velocity_.x = 0.0f;
	velocity_.z = 0.0f;
	TransitionTo(PlayerAnimState::Victory, 0.22f, true);
}

void Player::TriggerDefeat() {
	grapplePhase_ = GrapplePhase::None;
	currentVineLengthScale_ = 1.0f;
	velocity_.x = 0.0f;
	velocity_.z = 0.0f;
	TransitionTo(PlayerAnimState::Defeat, 0.20f, true);
}

bool Player::TakeDamage(float damage, const Vector3& knockbackVelocity) {
	if (IsInvincible()) { return false; }
	constexpr float kInvincibleDuration = 1.2f;
	hp_ = std::max(hp_ - damage, 0.0f);
	invincibleTime_ = kInvincibleDuration;
	hitFlash_ = 1.0f;
	if (IsDefeated()) {
		isGrounded_ = false; // 木の上や空中で倒れたら地面まで落ちる
		TriggerDefeat();
		return true;
	}
	BounceBack(knockbackVelocity);
	return true;
}

void Player::BounceBack(const Vector3& velocity) {
	grapplePhase_ = GrapplePhase::None;
	currentVineLengthScale_ = 1.0f;
	velocity_ = velocity;
	isGrounded_ = false;
	TransitionTo(PlayerAnimState::Jump, 0.10f, true);
}

void Player::Push(const Vector3& delta) {
	MoveWithCollision(delta, 0.0f);
	UpdateFloor(GetFeetY());
}

void Player::ResetToIdle() {
	hp_ = kMaxHp;
	invincibleTime_ = 0.0f;
	grapplePhase_ = GrapplePhase::None;
	currentVineLengthScale_ = 1.0f;
	velocity_ = { 0.0f, 0.0f, 0.0f };
	isGrounded_ = true;
	groundVisualY_ = groundY_;
	transform_.translate.y = groundY_;
	TransitionTo(PlayerAnimState::Idle, 0.22f, true);
}

void Player::Update(
	float deltaTime,
	Input* input,
	float cameraYaw,
	const Vector3& cameraForward,
	const std::vector<Vector3>& treeTargets)
{
	if (!baseModel_) { return; }
	cameraForward_ = cameraForward;
	treeTargets_ = treeTargets;
	landingSpeed_ = std::max(-velocity_.y, 0.0f);

	const float dt = std::clamp(deltaTime, 0.0f, 0.05f);
	stateTime_ += dt;
	floatPhase_ += dt * floatBobFrequency_;
	invincibleTime_ = std::max(invincibleTime_ - dt, 0.0f);
	protectTime_ = std::max(protectTime_ - dt, 0.0f);
	hitFlash_ *= std::exp(-6.0f * dt);
	// 無敵の間は点滅させる
	const float blink = (invincibleTime_ > 0.0f) ? 0.22f * (0.5f + 0.5f * std::sin(stateTime_ * 32.0f)) : 0.0f;
	for (auto& inst : baseModel_->instances) {
		if (inst.materialData) { inst.materialData->flash = std::max(hitFlash_, blink); }
	}

	// 入力がある場合のみ（Camera＝Player追従モード時のみ）操作を反映
	if (input) {
		if (input->TriggerKey(DIK_R)) {
			ResetToIdle();
		}
		else if (IsDefeated()) {
			// 倒れている間は R での復帰だけ受け付ける
		}
		else if (input->TriggerKey(DIK_1)) {
			TriggerSkill1PlantSeeds();
		}
		else if (input->TriggerKey(DIK_2)) {
			TriggerSkill2VineGrapple(treeTargets);
		}
		else if (input->TriggerKey(DIK_3)) {
			TriggerTreeClingTest();
		}
		else if (input->TriggerKey(DIK_4)) {
			TriggerVictory();
		}
		else if (input->TriggerKey(DIK_5)) {
			TriggerDefeat();
		}
	}

	switch (state_) {
	case PlayerAnimState::Skill1_PlantSeeds:
		UpdateSkill1(dt);
		UpdatePhysicsAndTransform(dt);
		break;

	case PlayerAnimState::Skill2_VineGrapple:
		UpdateSkill2(dt);
		break;

	case PlayerAnimState::TreeClingIdle:
		UpdateTreeCling(dt, input, cameraYaw);
		break;

	case PlayerAnimState::Victory:
	case PlayerAnimState::Defeat:
		velocity_.x = LerpFloat(velocity_.x, 0.0f, std::min(1.0f, dt * 10.0f));
		velocity_.z = LerpFloat(velocity_.z, 0.0f, std::min(1.0f, dt * 10.0f));
		UpdatePhysicsAndTransform(dt);
		break;

	case PlayerAnimState::Idle:
	case PlayerAnimState::MoveFloat:
	case PlayerAnimState::Jump:
	default:
		HandleInputAndMovement(dt, input, cameraYaw, treeTargets);
		UpdatePhysicsAndTransform(dt);
		break;
	}

	UpdateWaterContact(dt);
	UpdateSkeletonBlend(dt);
}

void Player::HandleInputAndMovement(
	float dt,
	Input* input,
	float cameraYaw,
	const std::vector<Vector3>& /*treeTargets*/)
{
	Vector3 moveInput = { 0.0f, 0.0f, 0.0f };
	bool jumpTriggered = false;

	if (input) {
		if (input->PushKey(DIK_W)) { moveInput.z += 1.0f; }
		if (input->PushKey(DIK_S)) { moveInput.z -= 1.0f; }
		if (input->PushKey(DIK_D)) { moveInput.x += 1.0f; }
		if (input->PushKey(DIK_A)) { moveInput.x -= 1.0f; }
		jumpTriggered = input->TriggerKey(DIK_SPACE);
	}

	// カメラのYaw基準でワールド移動方向へ変換
	Vector3 targetVelXZ = { 0.0f, 0.0f, 0.0f };
	const float inputLenSq = moveInput.x * moveInput.x + moveInput.z * moveInput.z;
	bool hasMoveInput = (inputLenSq > 1e-4f);

	if (hasMoveInput) {
		float invLen = 1.0f / std::sqrt(inputLenSq);
		moveInput.x *= invLen;
		moveInput.z *= invLen;

		const float sinY = std::sin(cameraYaw);
		const float cosY = std::cos(cameraYaw);
		// Forward = (sinY, 0, cosY), Right = (cosY, 0, -sinY)
		Vector3 worldDir = {
			moveInput.z * sinY + moveInput.x * cosY,
			0.0f,
			moveInput.z * cosY - moveInput.x * sinY
		};
		targetVelXZ = VecMul(worldDir, moveSpeed_ * speedScale_);

		float targetYaw = std::atan2(worldDir.x, worldDir.z);
		float prevYaw = facingYaw_;
		facingYaw_ = LerpAngle(facingYaw_, targetYaw, 1.0f - std::exp(-turnSpeed_ * dt));

		// 旋回時の精霊らしいバンク傾き
		float yawDelta = WrapAngle(facingYaw_ - prevYaw);
		float targetRoll = std::clamp(-yawDelta * 8.0f, -0.22f, 0.22f);
		currentRoll_ = LerpFloat(currentRoll_, targetRoll, std::min(1.0f, dt * 8.0f));
	}
	else {
		currentRoll_ = LerpFloat(currentRoll_, 0.0f, std::min(1.0f, dt * 8.0f));
	}

	// 滑らかな加減速（浮遊感）
	float accelRate = isGrounded_ ? moveAccel_ : (moveAccel_ * 0.55f);
	float blend = 1.0f - std::exp(-accelRate * dt);
	velocity_.x = LerpFloat(velocity_.x, targetVelXZ.x, blend);
	velocity_.z = LerpFloat(velocity_.z, targetVelXZ.z, blend);

	// 移動中の前傾（精霊が空中を滑るような前傾）
	float horizSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
	float targetPitch = (horizSpeed / std::max(moveSpeed_ * speedScale_, 0.1f)) * 0.16f;
	currentPitch_ = LerpFloat(currentPitch_, targetPitch, std::min(1.0f, dt * 8.0f));

	// ジャンプ開始（高さはアニメに無いのでコード側で速度付与）
	if (jumpTriggered && isGrounded_) {
		isGrounded_ = false;
		velocity_.y = jumpVelocity_ * speedScale_;
		TransitionTo(PlayerAnimState::Jump, 0.10f, true);
		return;
	}

	// 地上（浮遊移動 / 待機）のスムーズな遷移
	if (isGrounded_) {
		if (horizSpeed > 0.6f) {
			TransitionTo(PlayerAnimState::MoveFloat, 0.20f);
		}
		else {
			TransitionTo(PlayerAnimState::Idle, 0.24f);
		}
	}
}

void Player::UpdateSkill1(float dt) {
	// 種まき中はその場で減速して静止
	velocity_.x = LerpFloat(velocity_.x, 0.0f, std::min(1.0f, dt * 12.0f));
	velocity_.z = LerpFloat(velocity_.z, 0.0f, std::min(1.0f, dt * 12.0f));
	currentPitch_ = LerpFloat(currentPitch_, 0.0f, std::min(1.0f, dt * 10.0f));
	currentRoll_ = LerpFloat(currentRoll_, 0.0f, std::min(1.0f, dt * 10.0f));

	const auto& entry = clips_[static_cast<size_t>(PlayerAnimState::Skill1_PlantSeeds)];
	float duration = (entry.loaded && entry.clip.duration > 0.05f) ? entry.clip.duration : 1.2f;

	if (!skill1TriggeredEffect_ && animTime_ >= duration * skill1TriggerRatio_) {
		skill1TriggeredEffect_ = true;
		if (onPlantSeedsCallback_) {
			onPlantSeedsCallback_(transform_.translate);
		}
	}

	if (animTime_ >= duration) {
		TransitionTo(PlayerAnimState::Idle, 0.22f);
	}
}

void Player::UpdateSkill2(float dt) {
	grapplePhaseTime_ += dt;

	if (grapplePhase_ == GrapplePhase::CameraDash) {
		UpdateCameraDash(dt);
	}
	else if (grapplePhase_ == GrapplePhase::ExtendVine) {
		// 頭の枝をプレイヤー正面へまっすぐ伸ばすフェーズ
		float t = SmoothStep01(grapplePhaseTime_ / std::max(grappleExtendDuration_, 0.05f));
		currentVineLengthScale_ = LerpFloat(1.0f, vineMaxLengthScale_, t);

		// 伸ばし中は体をターゲット方向へわずかに傾ける
		transform_.rotate.x = LerpFloat(transform_.rotate.x, grappleBodyRotOffset_.x * t, std::min(1.0f, dt * 12.0f));
		transform_.rotate.y = WrapAngle(facingYaw_ + modelYawOffset_ + grappleBodyRotOffset_.y);
		transform_.rotate.z = LerpFloat(transform_.rotate.z, grappleBodyRotOffset_.z * t, std::min(1.0f, dt * 12.0f));

		if (grapplePhaseTime_ >= grappleExtendDuration_) {
			grapplePhase_ = GrapplePhase::PullToTree;
			grapplePhaseTime_ = 0.0f;
		}
	}
	else if (grapplePhase_ == GrapplePhase::PullToTree) {
		// 木に向かって高速移動しながら枝を縮める
		Vector3 toTarget = VecSub(grappleTargetPos_, transform_.translate);
		float dist = VecLength(toTarget);
		float totalDist = std::max(VecLength(VecSub(grappleTargetPos_, grappleStartPos_)), 0.1f);

		float step = grapplePullSpeed_ * speedScale_ * dt;
		if (dist <= step + 0.3f) {
			// 木に到達 → TreeClingIdle へスムーズ移行（位置合わせは UpdateTreeCling の補間に任せる）
			treeClingAnchorPos_ = grappleTargetPos_;
			grapplePhase_ = GrapplePhase::None;
			currentVineLengthScale_ = 1.0f;
			TransitionTo(PlayerAnimState::TreeClingIdle, 0.16f, true);
			return;
		}

		Vector3 dir = VecMul(toTarget, 1.0f / dist);
		MoveWithCollision(VecMul(dir, step), dt);
		UpdateFloor(GetFeetY());
		const float newDist = VecLength(VecSub(grappleTargetPos_, transform_.translate));
		if (dist - newDist < step * 0.3f) {
			// 柵などに引っかかったら、上へ回って乗り越える
			grappleBlockedTime_ += dt;
			MoveWithCollision({ 0.0f, step, 0.0f }, 0.0f);
		}
		else {
			grappleBlockedTime_ = std::max(grappleBlockedTime_ - dt * 0.5f, 0.0f);
		}
		if (grappleBlockedTime_ > 0.35f) {
			CancelGrapple(); // 乗り越えられなければ諦めて落下する
			return;
		}

		// 残り距離に応じて枝の長さを自然に戻す
		float remainRatio = std::clamp(dist / totalDist, 0.0f, 1.0f);
		currentVineLengthScale_ = LerpFloat(1.0f, vineMaxLengthScale_, remainRatio);

		// 進行方向のピッチ＋コード調整用オフセット
		float horiz = std::sqrt(dir.x * dir.x + dir.z * dir.z);
		float travelPitch = std::atan2(-dir.y, std::max(horiz, 1e-4f));
		transform_.rotate.x = LerpFloat(transform_.rotate.x, travelPitch * 0.4f + grappleBodyRotOffset_.x, std::min(1.0f, dt * 14.0f));
		transform_.rotate.y = WrapAngle(facingYaw_ + modelYawOffset_ + grappleBodyRotOffset_.y);
		transform_.rotate.z = LerpFloat(transform_.rotate.z, grappleBodyRotOffset_.z, std::min(1.0f, dt * 14.0f));
	}
}

void Player::UpdateTreeCling(float dt, Input* input, float cameraYaw) {
	// 木に足が着いた位置へ固定し、コード調整可能な角度で体を斜めに保つ
	Vector3 targetPos = VecAdd(treeClingAnchorPos_, treeClingSurfaceOffset_);
	transform_.translate = VecLerp(transform_.translate, targetPos, std::min(1.0f, dt * 14.0f));
	UpdateFloor(GetFeetY());

	// 木側を向く（または離れる向き）+ 調整用角度オフセット
	float clingYaw = std::atan2(-treeClingNormal_.x, -treeClingNormal_.z) + treeClingBodyRotOffset_.y;
	facingYaw_ = LerpAngle(facingYaw_, clingYaw, std::min(1.0f, dt * 12.0f));
	transform_.rotate.x = LerpFloat(transform_.rotate.x, treeClingBodyRotOffset_.x, std::min(1.0f, dt * 12.0f));
	transform_.rotate.y = WrapAngle(facingYaw_ + modelYawOffset_);
	transform_.rotate.z = LerpFloat(transform_.rotate.z, treeClingBodyRotOffset_.z, std::min(1.0f, dt * 12.0f));

	if (!input) { return; }

	// Space で木を蹴ってジャンプ離脱
	if (input->TriggerKey(DIK_SPACE)) {
		isGrounded_ = false;
		velocity_ = VecMul(VecAdd(VecMul(treeClingNormal_, moveSpeed_ * 0.85f), { 0.0f, jumpVelocity_ * 0.9f, 0.0f }), speedScale_);
		facingYaw_ = std::atan2(treeClingNormal_.x, treeClingNormal_.z);
		TransitionTo(PlayerAnimState::Jump, 0.14f, true);
		return;
	}

	// WASD を押し直したら木から離れる（押しっぱなしで到達した瞬間に離れないよう Trigger で判定）
	if (input->TriggerKey(DIK_W) || input->TriggerKey(DIK_S) || input->TriggerKey(DIK_A) || input->TriggerKey(DIK_D)) {
		isGrounded_ = (transform_.translate.y <= groundY_ + 0.05f);
		velocity_ = VecMul(treeClingNormal_, moveSpeed_ * speedScale_ * 0.45f);
		facingYaw_ = cameraYaw;
		TransitionTo(isGrounded_ ? PlayerAnimState::MoveFloat : PlayerAnimState::Jump, 0.18f);
	}
}

void Player::UpdatePhysicsAndTransform(float dt) {
	// 水平移動（建物に沿って滑る）
	const float prevFeetY = GetFeetY();
	MoveWithCollision({ velocity_.x * dt, 0.0f, velocity_.z * dt }, dt);

	// 精霊の空中浮遊オフセット（MoveFloat中は少し高めにふわふわ浮かぶ）
	float targetHover = 0.0f;
	if (state_ == PlayerAnimState::MoveFloat) {
		targetHover = floatHoverHeight_ + std::sin(floatPhase_) * floatBobAmplitude_;
	}
	else if (state_ == PlayerAnimState::Idle) {
		targetHover = (floatHoverHeight_ * 0.4f) + std::sin(floatPhase_ * 0.7f) * (floatBobAmplitude_ * 0.45f);
	}
	if (isFloorWater_) {
		targetHover *= 0.15f; // 水面では足先が水に触れる高さまで下げる
	}

	if (isGrounded_) {
		const float prevGroundY = groundY_;
		UpdateFloor(groundY_);
		if (prevGroundY - groundY_ > stepHeight_ * stageScale_ + 0.05f) {
			// 段差より大きく床が下がった: 踏み外して落下
			isGrounded_ = false;
			velocity_.y = 0.0f;
			if (state_ == PlayerAnimState::Idle || state_ == PlayerAnimState::MoveFloat) {
				TransitionTo(PlayerAnimState::Jump, 0.25f, true);
			}
		}
	}
	currentHoverOffset_ = LerpFloat(currentHoverOffset_, targetHover, std::min(1.0f, dt * 8.0f));

	if (!isGrounded_) {
		velocity_.y -= gravity_ * dt;
		MoveWithCollision({ 0.0f, velocity_.y * dt, 0.0f }, 0.0f);
		UpdateFloor(std::max(prevFeetY, GetFeetY()));

		if (transform_.translate.y <= groundY_ + currentHoverOffset_) {
			transform_.translate.y = groundY_ + currentHoverOffset_;
			velocity_.y = 0.0f;
			isGrounded_ = true;
			groundVisualY_ = groundY_;

			if (state_ == PlayerAnimState::Jump) {
				float horizSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
				TransitionTo((horizSpeed > 0.6f) ? PlayerAnimState::MoveFloat : PlayerAnimState::Idle, 0.16f);
			}
		}
	}
	else {
		groundVisualY_ = LerpFloat(groundVisualY_, groundY_, 1.0f - std::exp(-22.0f * dt));
		transform_.translate.y = groundVisualY_ + currentHoverOffset_;
	}

	// 姿勢を滑らかに反映
	transform_.rotate.x = LerpFloat(transform_.rotate.x, currentPitch_, std::min(1.0f, dt * 10.0f));
	transform_.rotate.y = WrapAngle(facingYaw_ + modelYawOffset_);
	transform_.rotate.z = LerpFloat(transform_.rotate.z, currentRoll_, std::min(1.0f, dt * 10.0f));
}

void Player::EvaluateClipPose(
	PlayerAnimState state,
	float time,
	std::vector<QuaternionTransform>& outPose) const
{
	if (!baseModel_) { return; }
	const auto& entry = clips_[static_cast<size_t>(state)];
	const auto& activeEntry = entry.loaded ? entry : clips_[static_cast<size_t>(PlayerAnimState::Idle)];
	SkeletonPose::Evaluate(baseModel_->skeleton, activeEntry.loaded ? &activeEntry.clip : nullptr, time, outPose);
}

void Player::ApplyProceduralBoneOverrides(std::vector<QuaternionTransform>& pose) const {
	// Skill2（枝伸ばし）中のみ、指定した枝ボーンの長さスケールを反映
	if (state_ == PlayerAnimState::Skill2_VineGrapple &&
		vineBoneIndex_ >= 0 &&
		static_cast<size_t>(vineBoneIndex_) < pose.size())
	{
		auto& bone = pose[vineBoneIndex_];
		if (vineLengthAxis_ == 0) { bone.scale.x *= currentVineLengthScale_; }
		else if (vineLengthAxis_ == 1) { bone.scale.y *= currentVineLengthScale_; }
		else { bone.scale.z *= currentVineLengthScale_; }
	}
}

void Player::UpdateSkeletonBlend(float dt) {
	if (!baseModel_ || !baseModel_->hasSkinning || baseModel_->skeleton.joints.empty()) {
		return;
	}

	const auto& entry = clips_[static_cast<size_t>(state_)];
	const float duration = (entry.loaded && entry.clip.duration > 1e-4f) ? entry.clip.duration : 1.0f;

	animTime_ += dt * entry.playbackSpeed;
	if (entry.loop) {
		animTime_ = std::fmod(animTime_, duration);
		if (animTime_ < 0.0f) { animTime_ += duration; }
	}
	else {
		animTime_ = std::min(animTime_, duration);
	}

	// ターゲットクリップの現在ポーズを評価
	EvaluateClipPose(state_, animTime_, targetPose_);

	// クロスフェード補間（前ポーズ → ターゲットポーズを SmoothStep + Slerp）
	if (isBlending_ && prevBlendPose_.size() == targetPose_.size()) {
		blendElapsed_ += dt;
		float rawT = std::clamp(blendElapsed_ / std::max(blendDuration_, 0.01f), 0.0f, 1.0f);
		float smoothT = SmoothStep01(rawT);

		SkeletonPose::Blend(prevBlendPose_, targetPose_, smoothT, currentPose_);

		if (rawT >= 1.0f) {
			isBlending_ = false;
		}
	}
	else {
		currentPose_ = targetPose_;
	}

	// プロシージャル制御（Skill2の枝長さなど）を上書きしてGPUバッファへ転送
	std::vector<QuaternionTransform> finalPose = currentPose_;
	ApplyProceduralBoneOverrides(finalPose);
	SkeletonPose::Apply(*baseModel_, finalPose);
}

void Player::Draw(
	const Matrix4x4& viewMatrix,
	const Matrix4x4& projectionMatrix,
	const Vector3& cameraPosition)
{
	if (!baseModel_) { return; }
	ModelDraw::Draw(baseModel_.get(), transform_, viewMatrix, projectionMatrix, cameraPosition);
}

void Player::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::Text("Player Controller (Camera Mode Only)");
	ImGui::Text("State: %s | Grounded: %s | Blending: %s",
		GetStateName(),
		isGrounded_ ? "Yes" : "No",
		isBlending_ ? "Yes" : "No");
	ImGui::SliderFloat("HP", &hp_, 0.0f, kMaxHp, "%.0f");
	ImGui::Separator();

	if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::DragFloat3("Position", &transform_.translate.x, 0.1f)) {
			if (isGrounded_) { groundY_ = transform_.translate.y - currentHoverOffset_; }
		}
		ImGui::DragFloat3("Rotation", &transform_.rotate.x, 0.02f);
		ImGui::DragFloat3("Scale", &transform_.scale.x, 0.05f, 0.01f, 50.0f);
		ImGui::DragFloat("Ground Y", &groundY_, 0.1f);
		ImGui::SliderFloat("Model Yaw Offset", &modelYawOffset_, -kPi, kPi, "%.2f rad");
	}

	if (ImGui::CollapsingHeader("Actions & Test Triggers", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Button("Idle (R)")) { ResetToIdle(); }
		ImGui::SameLine();
		if (ImGui::Button("Skill1 Plant (1)")) { TriggerSkill1PlantSeeds(); }
		ImGui::SameLine();
		if (ImGui::Button("Skill2 Vine (2)")) { TriggerSkill2VineGrapple(treeTargets_); }
		if (ImGui::Button("TreeCling (3)")) { TriggerTreeClingTest(); }
		ImGui::SameLine();
		if (ImGui::Button("Victory (4)")) { TriggerVictory(); }
		ImGui::SameLine();
		if (ImGui::Button("Defeat (5)")) { TriggerDefeat(); }
		ImGui::TextDisabled("Controls in Player Camera: WASD Move, Space Jump, 1 Skill1, 2 Skill2, 3 Cling, 4 Win, 5 Lose");
		ImGui::TextDisabled("On Tree: Arrow / Right-Drag Look, 2 Dash to view direction (Skill1 disabled)");
	}

	if (ImGui::CollapsingHeader("Movement & Float Tuning")) {
		ImGui::TextDisabled("Palace scale x%.2f (length), x%.2f (speed) applied to values below", stageScale_, speedScale_);
		ImGui::DragFloat("Move Speed", &moveSpeed_, 0.2f, 1.0f, 40.0f);
		ImGui::DragFloat("Jump Velocity", &jumpVelocity_, 0.2f, 1.0f, 40.0f);
		ImGui::DragFloat("Gravity", &gravity_, 0.5f, 1.0f, 80.0f);
		ImGui::DragFloat("Float Hover Height", &floatHoverHeight_, 0.02f, 0.0f, 3.0f);
		ImGui::DragFloat("Float Bob Amp", &floatBobAmplitude_, 0.01f, 0.0f, 1.0f);
	}

	if (ImGui::CollapsingHeader("Skill2 Vine & TreeCling Tuning", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (baseModel_ && !baseModel_->skeleton.joints.empty()) {
			std::string curBone = (vineBoneIndex_ >= 0 && static_cast<size_t>(vineBoneIndex_) < baseModel_->skeleton.joints.size())
				? baseModel_->skeleton.joints[vineBoneIndex_].name
				: "(None)";
			if (ImGui::BeginCombo("Vine Bone", curBone.c_str())) {
				if (ImGui::Selectable("(None)", vineBoneIndex_ < 0)) { vineBoneIndex_ = -1; }
				for (size_t i = 0; i < baseModel_->skeleton.joints.size(); ++i) {
					bool sel = (vineBoneIndex_ == static_cast<int32_t>(i));
					if (ImGui::Selectable(baseModel_->skeleton.joints[i].name.c_str(), sel)) {
						vineBoneIndex_ = static_cast<int32_t>(i);
					}
				}
				ImGui::EndCombo();
			}
		}
		static const char* axisNames[] = { "X Axis", "Y Axis (Blender)", "Z Axis" };
		ImGui::Combo("Vine Extend Axis", &vineLengthAxis_, axisNames, IM_ARRAYSIZE(axisNames));
		ImGui::DragFloat("Vine Max Scale", &vineMaxLengthScale_, 0.2f, 1.0f, 40.0f);
		ImGui::DragFloat("Grapple Speed", &grapplePullSpeed_, 0.5f, 5.0f, 100.0f);
		ImGui::DragFloat("Dash Speed", &dashSpeed_, 0.5f, 3.0f, 60.0f);
		ImGui::DragFloat("Dash Duration", &dashDuration_, 0.01f, 0.1f, 3.0f);
		ImGui::DragFloat3("Grapple Body Rot", &grappleBodyRotOffset_.x, 0.02f);
		ImGui::Separator();
		ImGui::DragFloat3("TreeCling Body Rot", &treeClingBodyRotOffset_.x, 0.02f);
		ImGui::DragFloat3("TreeCling Offset", &treeClingSurfaceOffset_.x, 0.05f);
	}
#endif
}