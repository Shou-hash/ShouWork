#define NOMINMAX
#include "GameCameraController.h"
#include "PalaceStage.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace {
	float SmoothStep(float t) {
		const float x = std::clamp(t, 0.0f, 1.0f);
		return x * x * (3.0f - 2.0f * x);
	}

	constexpr float kCameraRadius = 0.25f; // カメラと建物・木の間に空ける距離

	Vector3 Lerp3(const Vector3& a, const Vector3& b, float t) {
		return { std::lerp(a.x, b.x, t), std::lerp(a.y, b.y, t), std::lerp(a.z, b.z, t) };
	}
}

void GameCameraController::Initialize(const struct Transform& palaceTransform) {
	camera_.Initialize();
	debugCamera_.Initialize();
	baseFovY_ = camera_.GetFovY();
	ResetToPalace(palaceTransform);

	viewMatrix_ = camera_.GetViewMatrix();
	projectionMatrix_ = camera_.GetProjectionMatrix();
}

void GameCameraController::ResetToPalace(const struct Transform& palaceTransform) {
	const float refScale = std::max({
		std::abs(palaceTransform.scale.x),
		std::abs(palaceTransform.scale.y),
		std::abs(palaceTransform.scale.z),
		0.01f
		});
	const float dist = 1100.0f * refScale;
	const Vector3 target = {
		palaceTransform.translate.x,
		palaceTransform.translate.y + 200.0f * refScale,
		palaceTransform.translate.z
	};
	const Vector3 pos = {
		target.x,
		target.y + 40.0f * refScale,
		target.z - dist
	};

	camera_.SetFarClip(5000.0f);
	camera_.SetTranslate(pos);
	camera_.LookAt(target);

	debugCamera_.SetFarClip(5000.0f);
	debugCamera_.SetMoveSpeed(std::max(0.2f, 16.0f * refScale));
	debugCamera_.SetTranslation(pos);
	debugCamera_.SetRotation(camera_.GetRotate());
}

void GameCameraController::CycleMode(float playerFacingYaw) {
	switch (mode_) {
	case GameCameraMode::Locked:
		// 1回目 Tab: 固定 → DebugCamera
		mode_ = GameCameraMode::Debug;
		debugCamera_.SetTranslation(camera_.GetTranslate());
		debugCamera_.SetRotation(camera_.GetRotate());
		DebugConsole::LogInfo("Camera Mode: DebugCamera");
		break;

	case GameCameraMode::Debug:
		// 2回目 Tab: DebugCamera → Camera（プレイヤー固定追従・プレイヤー操作ON）
		mode_ = GameCameraMode::PlayerFollow;
		playerCamYaw_ = playerFacingYaw;
		hasPose_ = false;
		DebugConsole::LogInfo("Camera Mode: Player Camera (Player Control ON)");
		break;

	case GameCameraMode::PlayerFollow:
	default:
		// 3回目 Tab: Camera → 固定（動けない状態）
		mode_ = GameCameraMode::Locked;
		camera_.SetFovY(baseFovY_);
		cinematicShot_ = 0;
		transitionDuration_ = 0.0f;
		aim_ = {};
		DebugConsole::LogInfo("Camera Mode: Locked (Camera & Player Fixed)");
		break;
	}
}

void GameCameraController::Update(float dt, Input* input, bool blockInput, bool allowMouse, const Player& player) {
	if (mode_ == GameCameraMode::Debug) {
		if (!blockInput && input) {
			debugCamera_.Update(input);
		}
		viewMatrix_ = debugCamera_.GetViewMatrix();
		projectionMatrix_ = debugCamera_.GetProjectionMatrix();
	}
	else if (mode_ == GameCameraMode::PlayerFollow) {
		UpdatePlayerFollowCamera(dt, input, blockInput, allowMouse, player);
		viewMatrix_ = camera_.GetViewMatrix();
		projectionMatrix_ = camera_.GetProjectionMatrix();
	}
	else {
		// Locked: カメラ固定
		camera_.Update();
		viewMatrix_ = camera_.GetViewMatrix();
		projectionMatrix_ = camera_.GetProjectionMatrix();
	}
}

void GameCameraController::UpdatePlayerFollowCamera(
	float dt,
	Input* input,
	bool blockInput,
	bool allowMouse,
	const Player& player)
{
	const Vector3 playerPos = player.GetPosition();
	const Vector3 facePos = player.GetFacePosition();
	const Vector3 faceOffset = {
		facePos.x - playerPos.x,
		facePos.y - playerPos.y,
		facePos.z - playerPos.z
	};
	// アニメーションによる頭の揺れがそのままカメラに伝わらないようならす
	const float faceBlend = hasPose_ ? (1.0f - std::exp(-10.0f * dt)) : 1.0f;
	smoothedFaceOffset_ = Lerp3(smoothedFaceOffset_, faceOffset, faceBlend);

	if (!hasPose_) { transitionDuration_ = 0.0f; }
	const PlayerViewHint view = player.GetViewHint();
	if (!hasPose_ || view != currentView_) {
		BeginView(view, player);
	}
	aimInput_ = { 0.0f, 0.0f };
	if (!blockInput && !IsCinematic()) {
		HandleViewInput(dt, input, allowMouse);
	}
	UpdateAimAssist(dt, { playerPos.x + smoothedFaceOffset_.x, playerPos.y + smoothedFaceOffset_.y, playerPos.z + smoothedFaceOffset_.z });

	wideView_ = std::lerp(wideView_, wideViewTarget_, 1.0f - std::exp(-1.6f * dt));
	const OrbitPose desired = MakeDesiredPose(player);
	if (blendElapsed_ < blendDuration_) {
		blendElapsed_ = std::min(blendElapsed_ + dt, blendDuration_);
		const float t = blendElapsed_ / blendDuration_;
		float moveT = SmoothStep(t);
		float turnT = moveT;
		if (currentView_ == PlayerViewHint::TreeFirstPerson) {
			// 先に頭へ寄ってから木の外側へ振り向く（遠い位置で大きく回り込むのを防ぐ）
			moveT = SmoothStep(t / 0.75f);
			turnT = SmoothStep((t - 0.35f) / 0.65f);
		}
		currentPose_.targetOffset = Lerp3(blendFromPose_.targetOffset, desired.targetOffset, moveT);
		currentPose_.distance = std::lerp(blendFromPose_.distance, desired.distance, moveT);
		currentPose_.fovY = std::lerp(blendFromPose_.fovY, desired.fovY, moveT);
		currentPose_.yaw = std::lerp(blendFromPose_.yaw, desired.yaw, turnT);
		currentPose_.pitch = std::lerp(blendFromPose_.pitch, desired.pitch, turnT);
	}
	else {
		currentPose_ = desired;
	}

	// 注視点から視線の逆方向へ distance だけ離した位置に置く
	Vector3 target = {
		playerPos.x + currentPose_.targetOffset.x,
		playerPos.y + currentPose_.targetOffset.y,
		playerPos.z + currentPose_.targetOffset.z
	};
	if (stage_) {
		// 注視点は頭より少し上にあるため、低い天井の下では天井の手前まで下げる
		const Vector3 body = { playerPos.x, playerPos.y + 0.6f, playerPos.z };
		float t = 0.0f;
		if (stage_->GetCollision().Raycast(body, target, t)) {
			target = Lerp3(body, target, t * 0.7f);
		}
	}
	const Vector3 previousFocus = focusPosition_;
	focusPosition_ = target;
	const float cosP = std::cos(currentPose_.pitch);
	const Vector3 forward = {
		std::sin(currentPose_.yaw) * cosP,
		-std::sin(currentPose_.pitch),
		std::cos(currentPose_.yaw) * cosP
	};
	const float allowed = ComputeFreeDistance(target, currentPose_.yaw, currentPose_.pitch, currentPose_.distance);
	const bool isBlendingView = (blendElapsed_ < blendDuration_);
	float wanted = allowed;
	if (!isBlendingView && dt > 1e-4f) {
		// 少し先の位置と向きでも調べ、柱や木の陰に入る前から寄り始める
		constexpr float kLookAheadTime = 0.2f;
		const float ahead = kLookAheadTime / dt;
		const Vector3 nextTarget = Lerp3(previousFocus, target, 1.0f + ahead);
		const float nextYaw = currentPose_.yaw + (currentPose_.yaw - previousYaw_) * ahead;
		float t = 0.0f;
		if (stage_ && !stage_->RaycastCameraObstacle(target, nextTarget, t)) {
			wanted = std::min(allowed, ComputeFreeDistance(nextTarget, nextYaw, currentPose_.pitch, currentPose_.distance));
		}
	}
	previousYaw_ = currentPose_.yaw;
	// 当たる距離までは突き抜けないよう即座に縮め、離れるときはゆっくり戻す
	const float speed = (wanted < actualDistance_) ? 10.0f : (isBlendingView ? 14.0f : 5.0f);
	actualDistance_ = std::min(allowed, std::lerp(actualDistance_, wanted, 1.0f - std::exp(-speed * dt)));
	CameraState state;
	state.position = {
		target.x - forward.x * actualDistance_,
		target.y - forward.y * actualDistance_,
		target.z - forward.z * actualDistance_
	};
	state.yaw = currentPose_.yaw;
	state.pitch = currentPose_.pitch;
	state.fovY = currentPose_.fovY;
	// 演出中も追従カメラの計算は続け、終わったらすぐ戻れるようにしておく
	ApplyCamera(dt, IsCinematic() ? UpdateCinematicView(dt) : state);
}

void GameCameraController::ApplyCamera(float dt, const CameraState& desired) {
	CameraState next = desired;
	if (transitionElapsed_ < transitionDuration_) {
		const Vector3& from = transitionFrom_.position;
		auto pointOnPath = [&](float t) {
			Vector3 p = Lerp3(from, desired.position, t);
			p.y += transitionLift_ * 4.0f * t * (1.0f - t);
			return p;
			};
		if (transitionLift_ < 0.0f) {
			// 壁や木を突き抜けない道を、まっすぐ → 少しずつ高く持ち上げて探す。無ければその場で切り替える
			bool isClear = false;
			for (const float lift : { 0.0f, 1.5f, 3.5f, 6.0f }) {
				transitionLift_ = lift * stageScale_;
				isClear = true;
				constexpr int kSegments = 12;
				for (int i = 0; i < kSegments && isClear && stage_; ++i) {
					float hit = 0.0f;
					isClear = !stage_->RaycastCameraObstacle(
						pointOnPath(static_cast<float>(i) / kSegments), pointOnPath(static_cast<float>(i + 1) / kSegments), hit);
				}
				if (isClear) { break; }
			}
			if (!isClear) { transitionDuration_ = 0.0f; }
		}
		transitionElapsed_ += dt;
		if (transitionElapsed_ < transitionDuration_) {
			const float t = SmoothStep(transitionElapsed_ / transitionDuration_);
			const Vector3 position = pointOnPath(t);
			float hit = 0.0f;
			if (stage_ && stage_->RaycastCameraObstacle(current_.position, position, hit)) {
				transitionDuration_ = 0.0f; // 行き先が動いて道が塞がった
			}
			else {
				next.position = position;
				next.yaw = transitionFrom_.yaw + std::remainder(desired.yaw - transitionFrom_.yaw, 2.0f * std::numbers::pi_v<float>) * t;
				next.pitch = std::lerp(transitionFrom_.pitch, desired.pitch, t);
				next.fovY = std::lerp(transitionFrom_.fovY, desired.fovY, t);
			}
		}
	}
	current_ = next;

	camera_.SetTranslate(next.position);
	// 位置は動かさず向きだけを揺らす（壁へめり込ませないため）
	shakeTime_ += dt;
	shake_ *= std::exp(-4.5f * dt);
	const float shakeAngle = shake_ * shake_ * 0.045f + shake_ * 0.008f;
	camera_.SetRotate({
		next.pitch + shakeAngle * std::sin(shakeTime_ * 47.0f),
		next.yaw + shakeAngle * std::sin(shakeTime_ * 39.0f + 1.7f),
		shakeAngle * 0.7f * std::sin(shakeTime_ * 31.0f + 0.6f)
		});
	fovKick_ *= std::exp(-4.0f * dt);
	camera_.SetFovY(std::clamp(next.fovY + fovKick_, 0.2f, 1.7f));
	camera_.Update();
}

void GameCameraController::StartTransition(float duration) {
	transitionFrom_ = current_;
	transitionElapsed_ = 0.0f;
	transitionDuration_ = duration;
	transitionLift_ = -1.0f;
}

void GameCameraController::PlayCinematic(const CinematicView& view, uint32_t shotId, float blend) {
	cinematicView_ = view;
	if (shotId == cinematicShot_) { return; }
	cinematicShot_ = shotId;
	StartTransition(blend);
	ChooseCinematicAngle();
	cinematicDistance_ = 0.0f;
}

void GameCameraController::EndCinematic(float blend) {
	if (cinematicShot_ == 0) { return; }
	cinematicShot_ = 0;
	StartTransition(blend);
}

void GameCameraController::ChooseCinematicAngle() {
	// 望みの角度の周りで、頭から足元・左右の手まで遮られない位置を選ぶ。
	// 手前の橋などに隠れるときは、近づいて（その分は画角を広げて）橋の内側から映す
	cinematicYawOffset_ = 0.0f;
	cinematicPitchOffset_ = 0.0f;
	cinematicNearness_ = 1.0f;
	if (!stage_) { return; }
	const CinematicView& view = cinematicView_;
	const float distance = view.radius / std::sin(view.fovY * 0.5f);
	float bestScore = -1.0e9f;
	for (const float yawOffset : { 0.0f, 0.35f, -0.35f, 0.7f, -0.7f, 1.05f, -1.05f, 1.5f, -1.5f, 2.1f, -2.1f, 3.1f }) {
		for (const float pitchOffset : { 0.0f, 0.18f, 0.40f }) {
			const float yaw = view.yaw + yawOffset, pitch = view.pitch + pitchOffset;
			// 全身が見えたとしても今の最良を超えられない向きは、調べずに飛ばす
			constexpr float kVisibleScore = 3.5f;
			const float anglePenalty = std::abs(yawOffset) * 0.28f + pitchOffset * 0.6f;
			if (kVisibleScore - anglePenalty <= bestScore) { continue; }
			const float free = ComputeFreeDistance(view.focus, yaw, pitch, distance, false);
			const float cosP = std::cos(pitch);
			for (const float nearness : { 1.0f, 0.72f, 0.5f, 0.36f }) {
				const float d = std::min(free, distance * nearness);
				const float penalty = anglePenalty + (1.0f - d / distance) * 1.1f;
				if (kVisibleScore - penalty <= bestScore) { continue; }
				const Vector3 eye = {
					view.focus.x - std::sin(yaw) * cosP * d,
					view.focus.y + std::sin(pitch) * d,
					view.focus.z - std::cos(yaw) * cosP * d
				};
				constexpr Vector2 kBodyPoints[] = { { 0.0f, 0.85f }, { 0.0f, 0.3f }, { 0.0f, -0.3f }, { 0.0f, -0.85f }, { 0.8f, -0.4f }, { -0.8f, -0.4f } };
				float visible = 0.0f;
				for (const Vector2& body : kBodyPoints) {
					float t = 0.0f;
					const Vector3 point = {
						view.bodyCenter.x + std::cos(yaw) * body.x * view.bodyHalfWidth,
						view.bodyCenter.y + body.y * view.bodyHalfHeight,
						view.bodyCenter.z - std::sin(yaw) * body.x * view.bodyHalfWidth
					};
					if (!stage_->RaycastCameraObstacle(point, eye, t)) { visible += 1.0f / static_cast<float>(std::size(kBodyPoints)); }
				}
				const float score = visible * kVisibleScore - penalty;
				if (score > bestScore) {
					bestScore = score;
					cinematicYawOffset_ = yawOffset;
					cinematicPitchOffset_ = pitchOffset;
					cinematicNearness_ = nearness;
				}
			}
		}
	}
}

GameCameraController::CameraState GameCameraController::UpdateCinematicView(float dt) {
	const CinematicView& view = cinematicView_;
	const float yaw = view.yaw + cinematicYawOffset_;
	const float pitch = view.pitch + cinematicPitchOffset_;
	const float distance = view.radius / std::sin(view.fovY * 0.5f);
	const float allowed = ComputeFreeDistance(view.focus, yaw, pitch, distance * cinematicNearness_, false);
	// 縮めるときは突き抜けないよう即座に、離れるときはゆっくり
	cinematicDistance_ = (cinematicDistance_ <= 0.0f) ? allowed
		: std::min(allowed, std::lerp(cinematicDistance_, allowed, 1.0f - std::exp(-6.0f * dt)));

	CameraState state;
	const float cosP = std::cos(pitch);
	state.position = {
		view.focus.x - std::sin(yaw) * cosP * cinematicDistance_,
		view.focus.y + std::sin(pitch) * cinematicDistance_,
		view.focus.z - std::cos(yaw) * cosP * cinematicDistance_
	};
	state.yaw = yaw;
	state.pitch = pitch;
	// 壁のせいで十分に下がれない分は、画角を広げて全身を収める
	const float half = std::atan(std::tan(view.fovY * 0.5f) * distance / std::max(cinematicDistance_, 0.1f));
	state.fovY = std::clamp(half * 2.0f, view.fovY, 1.5f);
	return state;
}

void GameCameraController::SetAimTargets(const std::vector<AimTarget>& targets, float range) {
	aimTargets_ = targets;
	aimRange_ = range;
}

void GameCameraController::UpdateAimAssist(float dt, const Vector3& eye) {
	aim_.isActive = (currentView_ == PlayerViewHint::TreeFirstPerson) && !IsCinematic();
	if (!aim_.isActive) {
		aim_.target = -1;
		aim_.lock = 0.0f;
		return;
	}
	const int previous = aim_.target;
	aim_.target = -1;
	float bestScore = 1.0f;
	float bestYaw = 0.0f, bestPitch = 0.0f, bestAngle = 0.0f, bestCone = 1.0f, bestSize = 0.0f;
	for (int i = 0; i < static_cast<int>(aimTargets_.size()); ++i) {
		const AimTarget& target = aimTargets_[i];
		const Vector3 to = { target.position.x - eye.x, target.position.y - eye.y, target.position.z - eye.z };
		const float flat = std::sqrt(to.x * to.x + to.z * to.z);
		const float distance = std::sqrt(flat * flat + to.y * to.y);
		if (distance > aimRange_ || distance < 0.1f) { continue; }
		const float pitch = std::atan2(-to.y, flat);
		const float yawDiff = std::remainder(std::atan2(to.x, to.z) - playerCamYaw_, 2.0f * std::numbers::pi_v<float>);
		const float pitchDiff = pitch - firstPersonPitch_;
		const float angle = std::hypot(yawDiff * std::cos(pitch), pitchDiff);
		const float size = std::atan(target.radius / distance);
		const float cone = std::clamp(size * 1.3f + 0.12f, 0.16f, 0.42f); // この角度まで近づくと引き寄せ始める
		// 頭を少し優先し、いま吸い付いている部位からは簡単に移らない
		const float score = angle / cone - (i == previous ? 0.22f : 0.0f) - (target.isHead ? 0.06f : 0.0f);
		if (angle > cone || score >= bestScore) { continue; }
		float t = 0.0f;
		if (stage_ && stage_->GetCollision().Raycast(eye, target.position, t)) { continue; } // 建物に隠れている
		bestScore = score;
		aim_.target = i;
		aim_.position = target.position;
		aim_.distance = distance;
		aim_.isHead = target.isHead;
		bestYaw = yawDiff;
		bestPitch = pitchDiff;
		bestAngle = angle;
		bestCone = cone;
		bestSize = size;
	}

	float lockTarget = 0.0f;
	if (aim_.target >= 0) {
		const float closeness = 1.0f - bestAngle / bestCone;
		float step = 1.0f - std::exp(-(3.0f + 7.0f * closeness) * dt);
		const float inputAmount = std::hypot(aimInput_.x, aimInput_.y);
		if (inputAmount > 1e-5f && aimInput_.x * bestYaw + aimInput_.y * bestPitch < 0.0f) {
			// 離れようと操作しているときは弱く引き、別の部位へ向けられるようにする
			step = std::min(step * 0.25f, inputAmount * 0.35f / std::max(bestAngle, 1e-3f));
		}
		playerCamYaw_ += bestYaw * step;
		firstPersonPitch_ = std::clamp(firstPersonPitch_ + bestPitch * step, -1.35f, 1.35f);
		lockTarget = (bestAngle < bestSize * 0.35f + 0.03f) ? 1.0f : 0.0f;
	}
	if (aim_.target != previous) { aim_.lock *= 0.3f; }
	aim_.lock = std::lerp(aim_.lock, lockTarget, 1.0f - std::exp(-12.0f * dt));
}

float GameCameraController::ComputeFreeDistance(const Vector3& target, float yaw, float pitch, float distance, bool includeMoving) const {
	if (!stage_ || distance < 0.01f) { return distance; }
	const float sinY = std::sin(yaw), cosY = std::cos(yaw);
	const float sinP = std::sin(pitch), cosP = std::cos(pitch);
	const Vector3 forward = { sinY * cosP, -sinP, cosY * cosP };
	const Vector3 right = { cosY, 0.0f, -sinY };
	const Vector3 up = { sinY * sinP, cosP, cosY * sinP };

	// 中央と上下左右の5本で調べ、画面の端が壁や幹に埋まるのを防ぐ
	const float reach = distance + kCameraRadius;
	const float offsets[5][2] = { { 0.0f, 0.0f }, { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f } };
	float nearest = 1.0f;
	for (const auto& offset : offsets) {
		const float r = offset[0] * kCameraRadius, u = offset[1] * kCameraRadius;
		const Vector3 end = {
			target.x - forward.x * reach + right.x * r + up.x * u,
			target.y - forward.y * reach + right.y * r + up.y * u,
			target.z - forward.z * reach + right.z * r + up.z * u
		};
		float t = 0.0f;
		if (stage_->RaycastCameraObstacle(target, end, t)) { nearest = std::min(nearest, t); }
		if (includeMoving && raycastMovingObstacle_ && raycastMovingObstacle_(target, end, t)) { nearest = std::min(nearest, t); }
	}
	return (nearest < 1.0f) ? std::max(reach * nearest - kCameraRadius, 0.0f) : distance;
}

float GameCameraController::ChooseDashSide(const Player& player) const {
	// 突進の道筋の数か所で左右の空きを比べ、壁や木に塞がれにくい側から映す
	const float yaw = player.GetFacingYaw();
	const Vector3 face = player.GetFacePosition();
	float openness[2] = { 0.0f, 0.0f };
	for (const float ahead : { 0.0f, 4.0f, 8.0f }) {
		const Vector3 point = { face.x + std::sin(yaw) * ahead, face.y, face.z + std::cos(yaw) * ahead };
		float t = 0.0f;
		if (stage_ && ahead > 0.0f && stage_->GetCollision().Raycast(face, point, t)) { break; } // この先は壁
		for (int i = 0; i < 2; ++i) {
			const float side = (i == 0) ? 1.0f : -1.0f;
			openness[i] += ComputeFreeDistance(point, yaw - side * std::numbers::pi_v<float> * 0.5f, dashCamPitch_, dashCamDistance_);
		}
	}
	return (openness[1] > openness[0] + 0.1f) ? -1.0f : 1.0f;
}

void GameCameraController::HandleViewInput(float dt, Input* input, bool allowMouse) {
	if (currentView_ != PlayerViewHint::ThirdPerson && currentView_ != PlayerViewHint::TreeFirstPerson) {
		return; // 技の演出中は視点を固定
	}
	const bool isFirstPerson = (currentView_ == PlayerViewHint::TreeFirstPerson);
	float yawDelta = 0.0f;
	float pitchDelta = 0.0f;
	float zoomDelta = 0.0f;

	// 視点回転（矢印キー / 右クリックドラッグ）と距離（Q・E / マウスホイール）
	if (input) {
		const float rotStep = 1.9f * dt;
		const float zoomStep = 12.0f * dt;
		// 三人称の↑はカメラを上げる操作、一人称の↑は上を見る操作
		const float upSign = isFirstPerson ? -1.0f : 1.0f;
		if (input->PushKey(DIK_LEFT)) { yawDelta -= rotStep; }
		if (input->PushKey(DIK_RIGHT)) { yawDelta += rotStep; }
		if (input->PushKey(DIK_UP)) { pitchDelta += rotStep * upSign; }
		if (input->PushKey(DIK_DOWN)) { pitchDelta -= rotStep * upSign; }
		if (input->PushKey(DIK_Q)) { zoomDelta -= zoomStep; }
		if (input->PushKey(DIK_E)) { zoomDelta += zoomStep; }
	}

#ifdef USE_IMGUI
	const ImGuiIO& io = ImGui::GetIO();
	if (allowMouse || !io.WantCaptureMouse) {
		if (io.MouseDown[1]) { // 右ドラッグで視点回転
			yawDelta += io.MouseDelta.x * 0.006f;
			pitchDelta += io.MouseDelta.y * 0.006f;
		}
		if (std::abs(io.MouseWheel) > 0.001f) { // ホイールで距離変更
			zoomDelta -= io.MouseWheel * 1.5f;
		}
	}
#else
	(void)allowMouse;
#endif

	if (isFirstPerson) {
		// 狙いが定まっている間は、行き過ぎないよう少し重くする
		const float sensitivity = 1.0f - 0.45f * aim_.lock;
		yawDelta *= sensitivity;
		pitchDelta *= sensitivity;
		aimInput_ = { yawDelta, pitchDelta };
	}
	playerCamYaw_ += yawDelta;
	if (isFirstPerson) {
		firstPersonPitch_ = std::clamp(firstPersonPitch_ + pitchDelta, -1.35f, 1.35f);
	}
	else {
		playerCamPitch_ = std::clamp(playerCamPitch_ + pitchDelta, -0.35f, 1.25f);
		playerCamDistance_ = std::clamp(playerCamDistance_ + zoomDelta, playerCamMinDist_, playerCamMaxDist_ * std::max(stageScale_, 1.0f));
	}
}

void GameCameraController::BeginView(PlayerViewHint nextView, const Player& player) {
	const PlayerViewHint previousView = currentView_;
	currentView_ = nextView;

	float duration = 0.8f; // 三人称へ戻る時間
	if (nextView == PlayerViewHint::TreeFirstPerson) {
		playerCamYaw_ = player.GetTreeOutwardYaw(); // 幹ではなく外側を見る
		firstPersonPitch_ = 0.0f;
		duration = 1.0f;
	}
	else if (nextView == PlayerViewHint::DashSide) {
		isTargetedDash_ = aim_.IsLocked();
		if (isTargetedDash_) {
			dashTarget_ = aim_.position;
			dashTargetRadius_ = aimTargets_[aim_.target].radius;
		}
		dashYaw_ = player.GetFacingYaw();
		dashSide_ = ChooseDashSide(player);
		playerCamYaw_ = dashYaw_; // 着地後はそのまま背後からの三人称へ戻れる
		duration = 0.45f;
	}
	else if (nextView == PlayerViewHint::PlantSeeds) {
		skillYaw_ = player.GetFacingYaw();
		duration = 0.5f;
	}
	else if (nextView == PlayerViewHint::Grapple) {
		skillYaw_ = player.GetFacingYaw();
		duration = 0.3f;
	}
	else if (previousView == PlayerViewHint::DashSide && isTargetedDash_) {
		duration = 1.2f; // 命中した手応えを見せてから戻る
	}

	blendElapsed_ = 0.0f;
	blendDuration_ = hasPose_ ? duration : 0.0f;
	hasPose_ = true;

	// 表示中の視点から補間を始める。回転は近い方向へ回るよう、開始時に一度だけ揃える
	blendFromPose_ = currentPose_;
	const float desiredYaw = MakeDesiredPose(player).yaw;
	blendFromPose_.yaw = desiredYaw + std::remainder(blendFromPose_.yaw - desiredYaw, 2.0f * std::numbers::pi_v<float>);
}

GameCameraController::OrbitPose GameCameraController::MakeDesiredPose(const Player& player) const {
	constexpr float kPi = std::numbers::pi_v<float>;
	const float progress = player.GetSkillProgress();
	switch (currentView_) {
	case PlayerViewHint::PlantSeeds: {
		// 正面の低い位置で手元を見せ、芽吹いた瞬間に回り込みながら引いて、広がる森を見せる
		const float trigger = player.GetSkill1TriggerRatio();
		const float closeUp = SmoothStep(progress / trigger);
		const float reveal = SmoothStep((progress - trigger) / (0.95f - trigger));
		return {
			Lerp3({ 0.0f, 0.55f, 0.0f }, { 0.0f, 1.2f, 0.0f }, reveal),
			skillYaw_ + kPi - 0.75f + closeUp * 0.45f + reveal * 1.1f,
			std::lerp(0.10f, 0.34f, reveal),
			std::lerp(3.6f - closeUp * 0.9f, 8.5f * std::sqrt(std::max(stageScale_, 1.0f)), reveal),
			std::lerp(0.60f, 0.85f, reveal)
		};
	}
	case PlayerViewHint::Grapple: {
		// 背後の低い位置から、伸びる枝と飛ぶ先の木を見上げる。飛び始めたら画角を広げて速さを出す
		const bool isFlying = player.GetSkillPhase() == PlayerSkillPhase::PullToTree;
		const float rush = isFlying ? SmoothStep(progress * 3.0f) * (1.0f - SmoothStep((progress - 0.75f) * 4.0f)) : 0.0f;
		return { smoothedFaceOffset_, skillYaw_ + 0.22f, -0.10f + rush * 0.12f, std::lerp(2.9f, 3.8f, rush), std::lerp(0.58f, 1.0f, rush) };
	}
	case PlayerViewHint::TreeFirstPerson:
		return { smoothedFaceOffset_, playerCamYaw_, firstPersonPitch_, 0.0f, firstPersonFovY_ };
	case PlayerViewHint::DashSide:
	{
		// 進行方向の真横から顔を中心に寄る
		const float speedUp = SmoothStep(progress * 4.0f);
		OrbitPose pose = { smoothedFaceOffset_, dashYaw_ - dashSide_ * kPi * 0.5f, dashCamPitch_, dashCamDistance_, baseFovY_ + 0.16f * speedUp };
		if (isTargetedDash_) {
			// 狙った部位へ近づくにつれて引き、プレイヤーとぶつかる先を一緒に映す
			const Vector3 position = player.GetPosition();
			const Vector3 to = { dashTarget_.x - position.x, dashTarget_.y - position.y, dashTarget_.z - position.z };
			const float gap = std::max(std::sqrt(to.x * to.x + to.y * to.y + to.z * to.z) - dashTargetRadius_, 0.0f);
			const float closeness = 1.0f - SmoothStep(gap / (7.0f * stageScale_));
			pose.targetOffset = Lerp3(pose.targetOffset, to, closeness * 0.45f);
			pose.distance += closeness * dashTargetRadius_ * 3.2f;
			pose.yaw += dashSide_ * closeness * 0.55f; // 少し後ろへ回り、ぶつかる瞬間を正面に捉える
			pose.fovY += closeness * 0.15f;
		}
		return pose;
	}
	case PlayerViewHint::ThirdPerson:
	default:
		return { playerCamTargetOffset_, playerCamYaw_, playerCamPitch_, playerCamDistance_, std::lerp(baseFovY_, wideFovY_, wideView_) };
	}
}

void GameCameraController::AddShake(float strength) {
	shake_ = std::min(shake_ + strength, 1.5f);
}

bool GameCameraController::IsPlayerHidden() const {
	constexpr float kHideDistance = 0.9f; // フードを含む頭の半径より少し大きい値
	const float dx = current_.position.x - focusPosition_.x;
	const float dy = current_.position.y - focusPosition_.y;
	const float dz = current_.position.z - focusPosition_.z;
	return mode_ == GameCameraMode::PlayerFollow && hasPose_ && dx * dx + dy * dy + dz * dz < kHideDistance * kHideDistance;
}

const char* GameCameraController::GetModeShortLabel() const {
	switch (mode_) {
	case GameCameraMode::Locked:       return "Cam: Locked (Tab)";
	case GameCameraMode::Debug:        return "Cam: Debug (Tab)";
	case GameCameraMode::PlayerFollow: return "Cam: Player (Tab)";
	default:                           return "Cam: Locked (Tab)";
	}
}

Vector3 GameCameraController::GetActiveCameraPosition() const {
	return (mode_ == GameCameraMode::Debug)
		? debugCamera_.GetTranslation()
		: camera_.GetTranslate();
}

void GameCameraController::SetFarClip(float farClip) {
	camera_.SetFarClip(farClip);
	debugCamera_.SetFarClip(farClip);
}

void GameCameraController::DrawImGui(const struct Transform& palaceTransform, float playerFacingYaw) {
#ifdef USE_IMGUI
	ImGui::Text("Camera Mode: %s",
		(mode_ == GameCameraMode::Locked) ? "Locked (Fixed)" :
		(mode_ == GameCameraMode::Debug) ? "DebugCamera (Free)" :
		"Player Camera (Orbit + Player Control)");
	if (ImGui::Button("Next Camera Mode (Tab)", ImVec2(200, 26))) {
		CycleMode(playerFacingYaw);
	}
	ImGui::Separator();

	if (mode_ == GameCameraMode::Debug) {
		Vector3 pos = debugCamera_.GetTranslation();
		Vector3 rot = debugCamera_.GetRotation();
		if (ImGui::DragFloat3("Debug Pos", &pos.x, 0.5f)) { debugCamera_.SetTranslation(pos); }
		if (ImGui::DragFloat3("Debug Rot", &rot.x, 0.01f)) { debugCamera_.SetRotation(rot); }
		float moveSpeed = debugCamera_.GetMoveSpeed();
		if (ImGui::SliderFloat("Move Speed", &moveSpeed, 0.05f, 20.0f, "%.2f")) {
			debugCamera_.SetMoveSpeed(moveSpeed);
		}
	}
	else if (mode_ == GameCameraMode::PlayerFollow) {
		ImGui::SliderFloat("Orbit Yaw", &playerCamYaw_, -3.14159f, 3.14159f);
		ImGui::SliderFloat("Orbit Pitch", &playerCamPitch_, -0.35f, 1.25f);
		ImGui::SliderFloat("Distance", &playerCamDistance_, playerCamMinDist_, playerCamMaxDist_);
		ImGui::DragFloat3("Target Offset", &playerCamTargetOffset_.x, 0.1f);
		ImGui::SliderFloat("Tree 1st-Person FOV", &firstPersonFovY_, 0.3f, 1.4f, "%.2f rad");
		ImGui::SliderFloat("Boss Fight FOV", &wideFovY_, 0.45f, 1.4f, "%.2f rad");
		ImGui::SliderFloat("Dash Side Distance", &dashCamDistance_, 1.2f, 10.0f);
		ImGui::TextDisabled("Orbit: Arrow Keys / Right-Drag | Zoom: Q,E / Wheel");
	}
	else {
		Vector3 pos = camera_.GetTranslate();
		Vector3 rot = camera_.GetRotate();
		if (ImGui::DragFloat3("Locked Pos", &pos.x, 0.5f)) { camera_.SetTranslate(pos); }
		if (ImGui::DragFloat3("Locked Rot", &rot.x, 0.01f)) { camera_.SetRotate(rot); }
	}

	float farClip = (mode_ == GameCameraMode::Debug) ? debugCamera_.GetFarClip() : camera_.GetFarClip();
	if (ImGui::DragFloat("Far Clip", &farClip, 10.0f, 100.0f, 20000.0f)) {
		SetFarClip(farClip);
	}

	if (ImGui::Button("Focus Palace", ImVec2(140.0f, 26.0f))) {
		ResetToPalace(palaceTransform);
	}
#else
	(void)palaceTransform;
	(void)playerFacingYaw;
#endif
}