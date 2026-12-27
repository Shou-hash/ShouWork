#define NOMINMAX
#include "Player.h"
#include "StageCollision.h"
#include "Engine/Base/BaseScene.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"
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

	Quaternion QuatNormalize(const Quaternion& q) {
		float lenSq = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
		if (lenSq < 1e-12f) { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
		float inv = 1.0f / std::sqrt(lenSq);
		return { q.x * inv, q.y * inv, q.z * inv, q.w * inv };
	}

	Quaternion QuatSlerp(const Quaternion& a, const Quaternion& b, float t) {
		Quaternion q0 = QuatNormalize(a);
		Quaternion q1 = QuatNormalize(b);
		float dot = q0.x * q1.x + q0.y * q1.y + q0.z * q1.z + q0.w * q1.w;
		if (dot < 0.0f) {
			dot = -dot;
			q1 = { -q1.x, -q1.y, -q1.z, -q1.w };
		}
		if (dot > 0.9995f) {
			Quaternion r = {
				q0.x + (q1.x - q0.x) * t,
				q0.y + (q1.y - q0.y) * t,
				q0.z + (q1.z - q0.z) * t,
				q0.w + (q1.w - q0.w) * t
			};
			return QuatNormalize(r);
		}
		float theta = std::acos(std::clamp(dot, -1.0f, 1.0f));
		float sinTheta = std::sin(theta);
		float s0 = std::sin((1.0f - t) * theta) / sinTheta;
		float s1 = std::sin(t * theta) / sinTheta;
		return {
			q0.x * s0 + q1.x * s1,
			q0.y * s0 + q1.y * s1,
			q0.z * s0 + q1.z * s1,
			q0.w * s0 + q1.w * s1
		};
	}

	// 行ベクトル(DirectX)準拠の QuaternionTransform -> 4x4行列 (S * R * T)
	Matrix4x4 MakeMatrixFromQuaternionTransform(const QuaternionTransform& qt) {
		Quaternion q = QuatNormalize(qt.rotate);
		const float xx = q.x * q.x;
		const float yy = q.y * q.y;
		const float zz = q.z * q.z;
		const float xy = q.x * q.y;
		const float xz = q.x * q.z;
		const float yz = q.y * q.z;
		const float wx = q.w * q.x;
		const float wy = q.w * q.y;
		const float wz = q.w * q.z;

		const float r00 = 1.0f - 2.0f * (yy + zz);
		const float r01 = 2.0f * (xy + wz);
		const float r02 = 2.0f * (xz - wy);

		const float r10 = 2.0f * (xy - wz);
		const float r11 = 1.0f - 2.0f * (xx + zz);
		const float r12 = 2.0f * (yz + wx);

		const float r20 = 2.0f * (xz + wy);
		const float r21 = 2.0f * (yz - wx);
		const float r22 = 1.0f - 2.0f * (xx + yy);

		Matrix4x4 m{};
		m.m[0][0] = qt.scale.x * r00;
		m.m[0][1] = qt.scale.x * r01;
		m.m[0][2] = qt.scale.x * r02;
		m.m[0][3] = 0.0f;

		m.m[1][0] = qt.scale.y * r10;
		m.m[1][1] = qt.scale.y * r11;
		m.m[1][2] = qt.scale.y * r12;
		m.m[1][3] = 0.0f;

		m.m[2][0] = qt.scale.z * r20;
		m.m[2][1] = qt.scale.z * r21;
		m.m[2][2] = qt.scale.z * r22;
		m.m[2][3] = 0.0f;

		m.m[3][0] = qt.translate.x;
		m.m[3][1] = qt.translate.y;
		m.m[3][2] = qt.translate.z;
		m.m[3][3] = 1.0f;
		return m;
	}

	Matrix4x4 MakeInverseTranspose3x3(const Matrix4x4& m) {
		const double m00 = m.m[0][0], m01 = m.m[0][1], m02 = m.m[0][2];
		const double m10 = m.m[1][0], m11 = m.m[1][1], m12 = m.m[1][2];
		const double m20 = m.m[2][0], m21 = m.m[2][1], m22 = m.m[2][2];

		const double c00 = m11 * m22 - m12 * m21;
		const double c01 = m12 * m20 - m10 * m22;
		const double c02 = m10 * m21 - m11 * m20;
		const double det = m00 * c00 + m01 * c01 + m02 * c02;
		if (std::abs(det) < 1e-24) {
			return MakeIdentity4x4();
		}
		const double invDet = 1.0 / det;

		Matrix4x4 r{};
		r.m[0][0] = static_cast<float>(c00 * invDet);
		r.m[0][1] = static_cast<float>(c01 * invDet);
		r.m[0][2] = static_cast<float>(c02 * invDet);
		r.m[1][0] = static_cast<float>((m21 * m02 - m22 * m01) * invDet);
		r.m[1][1] = static_cast<float>((m22 * m00 - m20 * m02) * invDet);
		r.m[1][2] = static_cast<float>((m20 * m01 - m21 * m00) * invDet);
		r.m[2][0] = static_cast<float>((m01 * m12 - m02 * m11) * invDet);
		r.m[2][1] = static_cast<float>((m02 * m10 - m00 * m12) * invDet);
		r.m[2][2] = static_cast<float>((m00 * m11 - m01 * m10) * invDet);
		r.m[3][3] = 1.0f;
		return r;
	}

	bool IsZeroMatrix(const Matrix4x4& m) {
		float sum = 0.0f;
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				sum += std::abs(m.m[r][c]);
			}
		}
		return sum < 1e-6f;
	}

	Vector3 EvaluateVectorCurve(const AnimationCurve<Vector3>& curve, float time, const Vector3& fallback) {
		const auto& keys = curve.keyframes;
		if (keys.empty()) { return fallback; }
		if (keys.size() == 1 || time <= keys.front().time) { return keys.front().value; }
		if (time >= keys.back().time) { return keys.back().value; }
		for (size_t i = 0; i + 1 < keys.size(); ++i) {
			if (time >= keys[i].time && time <= keys[i + 1].time) {
				float span = std::max(keys[i + 1].time - keys[i].time, 1e-6f);
				float t = std::clamp((time - keys[i].time) / span, 0.0f, 1.0f);
				return VecLerp(keys[i].value, keys[i + 1].value, t);
			}
		}
		return keys.back().value;
	}

	Quaternion EvaluateQuatCurve(const AnimationCurve<Quaternion>& curve, float time, const Quaternion& fallback) {
		const auto& keys = curve.keyframes;
		if (keys.empty()) { return fallback; }
		if (keys.size() == 1 || time <= keys.front().time) { return QuatNormalize(keys.front().value); }
		if (time >= keys.back().time) { return QuatNormalize(keys.back().value); }
		for (size_t i = 0; i + 1 < keys.size(); ++i) {
			if (time >= keys[i].time && time <= keys[i + 1].time) {
				float span = std::max(keys[i + 1].time - keys[i].time, 1e-6f);
				float t = std::clamp((time - keys[i].time) / span, 0.0f, 1.0f);
				return QuatSlerp(keys[i].value, keys[i + 1].value, t);
			}
		}
		return QuatNormalize(keys.back().value);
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

	AutoDetectVineBone();
	EvaluateClipPose(PlayerAnimState::Idle, 0.0f, currentPose_);
	UploadPoseToSkinningBuffer(currentPose_);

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

void Player::MoveWithCollision(const Vector3& delta, float dt) {
	if (!stage_ || !stage_->IsReady()) {
		transform_.translate = VecAdd(transform_.translate, delta);
		return;
	}
	const Vector3 feet = { transform_.translate.x, GetFeetY(), transform_.translate.z };
	Vector3 limited = delta;
	limited.y = std::min(limited.y, std::max(playAreaTop_ - feet.y, 0.0f));
	const Vector3 moved = VecSub(stage_->MoveBody(feet, limited, bodyRadius_, bodyHeight_, stepHeight_), feet);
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
	const StageFloor floor = stage_->FindFloor(transform_.translate.x, transform_.translate.z, fromFeetY + stepHeight_);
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
		onWaterContactCallback_(contactPos, velocity_, std::clamp(0.7f + landingSpeed_ * 0.07f, 0.7f, 1.6f));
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
			onWaterContactCallback_(contactPos, velocity_, std::clamp(speed / 20.0f, 0.3f, 0.6f));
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
		if (dist < 2.0f || dist > grappleMaxRange_) { continue; }

		Vector3 dirHoriz = VecNormalize({ toTree.x, 0.0f, toTree.z }, forward);
		float align = dirHoriz.x * forward.x + dirHoriz.z * forward.z;
		if (align < 0.35f) { continue; } // 前方コーン内の木を優先

		if (stage_ && stage_->IsReady()) {
			if (tree.y + 2.0f > playAreaTop_) { continue; } // 屋根の上の木には届かない
			// 建物の向こう側や、足場の無いステージ外の木は選ばない
			const Vector3 end = {
				tree.x - dirHoriz.x * 0.6f,
				std::max(tree.y + 2.0f, transform_.translate.y + 1.0f),
				tree.z - dirHoriz.z * 0.6f
			};
			const Vector3 chest = { transform_.translate.x, GetFeetY() + bodyHeight_ * 0.7f, transform_.translate.z };
			float t = 0.0f;
			if (stage_->Raycast(chest, end, t) || !stage_->FindFloor(end.x, end.z, end.y).hit) { continue; }
		}

		float score = align * 100.0f - dist;
		if (score > bestScore) {
			bestScore = score;
			outTarget = tree;
			found = true;
		}
	}
	return found;
}

PlayerViewHint Player::GetViewHint() const {
	if (state_ == PlayerAnimState::TreeClingIdle) {
		return PlayerViewHint::TreeFirstPerson;
	}
	if (state_ == PlayerAnimState::Skill2_VineGrapple && grapplePhase_ == GrapplePhase::CameraDash) {
		return PlayerViewHint::DashSide;
	}
	return PlayerViewHint::ThirdPerson;
}

Vector3 Player::GetFacePosition() const {
	const Matrix4x4 world = MakeAffineMatrix(transform_.scale, transform_.rotate, transform_.translate);
	Vector3 local = { 0.0f, 0.85f, 0.0f }; // head ボーンが無い場合のおおよその顔の高さ
	if (baseModel_) {
		const auto& skeleton = baseModel_->skeleton;
		auto it = skeleton.jointMap.find("head");
		if (it != skeleton.jointMap.end() && static_cast<size_t>(it->second) < skeleton.joints.size()) {
			// ボーン原点は首の付け根なので、ボーンのY軸方向へ少し上げて顔の中心にする
			constexpr float kFaceUp = 0.12f;
			const Matrix4x4& m = skeleton.joints[it->second].skeletonSpaceMatrix;
			local = {
				m.m[3][0] + m.m[1][0] * kFaceUp,
				m.m[3][1] + m.m[1][1] * kFaceUp,
				m.m[3][2] + m.m[1][2] * kFaceUp
			};
		}
	}
	return {
		local.x * world.m[0][0] + local.y * world.m[1][0] + local.z * world.m[2][0] + world.m[3][0],
		local.x * world.m[0][1] + local.y * world.m[1][1] + local.z * world.m[2][1] + world.m[3][1],
		local.x * world.m[0][2] + local.y * world.m[1][2] + local.z * world.m[2][2] + world.m[3][2]
	};
}

float Player::GetTreeOutwardYaw() const {
	return std::atan2(treeClingNormal_.x, treeClingNormal_.z);
}

void Player::StartCameraDash() {
	dashDir_ = VecNormalize(cameraForward_, { std::sin(facingYaw_), 0.0f, std::cos(facingYaw_) });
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
	const bool isThrusting = (grapplePhaseTime_ < dashDuration_);
	if (isThrusting) {
		const float ramp = SmoothStep01(grapplePhaseTime_ / std::max(dashRampTime_, 0.01f));
		velocity_ = VecMul(dashDir_, dashSpeed_ * ramp);
	}
	else {
		// 直進後は通常の移動速度まで減速しながら落下する
		const float horizSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
		if (horizSpeed > moveSpeed_) {
			const float scale = LerpFloat(horizSpeed, moveSpeed_, 1.0f - std::exp(-3.0f * dt)) / horizSpeed;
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
			grapplePhaseTime_ = dashDuration_; // 壁に正面から当たったら直進をやめて落下する
		}
	}
	UpdateFloor(std::max(prevFeetY, GetFeetY()));

	const float landY = groundY_ + currentHoverOffset_;
	if (transform_.translate.y <= landY) {
		transform_.translate.y = landY;
		// 地面すれすれの水平突進は、直進が終わるまで着地扱いにしない
		if (!isThrusting || dashDir_.y < -0.1f) {
			const float horizSpeed = std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
			if (horizSpeed > moveSpeed_) {
				velocity_.x *= moveSpeed_ / horizSpeed;
				velocity_.z *= moveSpeed_ / horizSpeed;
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
	// 少し高い位置の幹に掴まるよう調整
	grappleTargetPos_.y = std::max(grappleTargetPos_.y + 2.0f, transform_.translate.y + 1.0f);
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

void Player::ResetToIdle() {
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

	// 入力がある場合のみ（Camera＝Player追従モード時のみ）操作を反映
	if (input) {
		if (input->TriggerKey(DIK_R)) {
			ResetToIdle();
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
		targetVelXZ = VecMul(worldDir, moveSpeed_);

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
	float targetPitch = (horizSpeed / std::max(moveSpeed_, 0.1f)) * 0.16f;
	currentPitch_ = LerpFloat(currentPitch_, targetPitch, std::min(1.0f, dt * 8.0f));

	// ジャンプ開始（高さはアニメに無いのでコード側で速度付与）
	if (jumpTriggered && isGrounded_) {
		isGrounded_ = false;
		velocity_.y = jumpVelocity_;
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

		float step = grapplePullSpeed_ * dt;
		if (dist <= step + 0.6f) {
			// 木に到達 → TreeClingIdle へスムーズ移行（位置合わせは UpdateTreeCling の補間に任せる）
			treeClingAnchorPos_ = VecAdd(grappleTargetPos_, VecMul(treeClingNormal_, 0.6f));
			grapplePhase_ = GrapplePhase::None;
			currentVineLengthScale_ = 1.0f;
			TransitionTo(PlayerAnimState::TreeClingIdle, 0.16f, true);
			return;
		}

		Vector3 dir = VecMul(toTarget, 1.0f / dist);
		MoveWithCollision(VecMul(dir, step), dt);
		UpdateFloor(GetFeetY());
		const float newDist = VecLength(VecSub(grappleTargetPos_, transform_.translate));
		grappleBlockedTime_ = (dist - newDist < step * 0.3f) ? grappleBlockedTime_ + dt : 0.0f;
		if (grappleBlockedTime_ > 0.12f) {
			CancelGrapple(); // 建物に引っかかったら諦めて落下する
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
		velocity_ = VecAdd(VecMul(treeClingNormal_, moveSpeed_ * 0.85f), { 0.0f, jumpVelocity_ * 0.9f, 0.0f });
		facingYaw_ = std::atan2(treeClingNormal_.x, treeClingNormal_.z);
		TransitionTo(PlayerAnimState::Jump, 0.14f, true);
		return;
	}

	// WASD を押し直したら木から離れる（押しっぱなしで到達した瞬間に離れないよう Trigger で判定）
	if (input->TriggerKey(DIK_W) || input->TriggerKey(DIK_S) || input->TriggerKey(DIK_A) || input->TriggerKey(DIK_D)) {
		isGrounded_ = (transform_.translate.y <= groundY_ + 0.05f);
		velocity_ = VecMul(treeClingNormal_, moveSpeed_ * 0.45f);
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
		if (prevGroundY - groundY_ > stepHeight_ + 0.05f) {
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
	const auto& joints = baseModel_->skeleton.joints;
	outPose.resize(joints.size());

	const auto& entry = clips_[static_cast<size_t>(state)];
	const AnimClipEntry* activeEntry = entry.loaded ? &entry : &clips_[static_cast<size_t>(PlayerAnimState::Idle)];

	for (size_t i = 0; i < joints.size(); ++i) {
		QuaternionTransform qt = joints[i].transform;
		if (activeEntry && activeEntry->loaded) {
			auto it = activeEntry->clip.nodeAnimations.find(joints[i].name);
			if (it != activeEntry->clip.nodeAnimations.end()) {
				const NodeAnimation& na = it->second;
				qt.translate = EvaluateVectorCurve(na.translate, time, qt.translate);
				qt.rotate = EvaluateQuatCurve(na.rotate, time, qt.rotate);
				qt.scale = EvaluateVectorCurve(na.scale, time, qt.scale);
			}
		}
		outPose[i] = qt;
	}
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

		currentPose_.resize(targetPose_.size());
		for (size_t i = 0; i < targetPose_.size(); ++i) {
			currentPose_[i].translate = VecLerp(prevBlendPose_[i].translate, targetPose_[i].translate, smoothT);
			currentPose_[i].rotate = QuatSlerp(prevBlendPose_[i].rotate, targetPose_[i].rotate, smoothT);
			currentPose_[i].scale = VecLerp(prevBlendPose_[i].scale, targetPose_[i].scale, smoothT);
		}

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
	UploadPoseToSkinningBuffer(finalPose);
}

void Player::UploadPoseToSkinningBuffer(const std::vector<QuaternionTransform>& pose) {
	if (!baseModel_ || !baseModel_->skinningData) { return; }

	auto& joints = baseModel_->skeleton.joints;
	const size_t count = std::min({ joints.size(), pose.size(), static_cast<size_t>(kMaxBones) });

	// 1. ローカル行列 → スケルトン空間行列を親子順に計算
	for (size_t i = 0; i < count; ++i) {
		joints[i].localMatrix = MakeMatrixFromQuaternionTransform(pose[i]);
		if (joints[i].parent.has_value()) {
			const int32_t parentIdx = joints[i].parent.value();
			if (parentIdx >= 0 && static_cast<size_t>(parentIdx) < count) {
				joints[i].skeletonSpaceMatrix = Multiply(joints[i].localMatrix, joints[parentIdx].skeletonSpaceMatrix);
			}
			else {
				joints[i].skeletonSpaceMatrix = joints[i].localMatrix;
			}
		}
		else {
			joints[i].skeletonSpaceMatrix = joints[i].localMatrix;
		}
	}

	// 2. SkinningBuffer (GPU定数バッファ) に書き込み
	SkinningBuffer* sd = baseModel_->skinningData;
	sd->useSkinning = 1u;
	for (size_t i = 0; i < count; ++i) {
		const Matrix4x4 invBind = IsZeroMatrix(joints[i].inverseBindPoseMatrix)
			? MakeIdentity4x4()
			: joints[i].inverseBindPoseMatrix;
		const Matrix4x4 skinMat = Multiply(invBind, joints[i].skeletonSpaceMatrix);
		sd->bones[i].skeletonSpaceMatrix = skinMat;
		sd->bones[i].skeletonSpaceInverseTransposeMatrix = MakeInverseTranspose3x3(skinMat);
	}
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