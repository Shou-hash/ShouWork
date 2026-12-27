#define NOMINMAX
#include "GameCameraController.h"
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

	const PlayerViewHint view = player.GetViewHint();
	if (!hasPose_ || view != currentView_) {
		BeginView(view, player);
	}
	if (!blockInput) {
		HandleViewInput(dt, input, allowMouse);
	}

	const OrbitPose desired = MakeDesiredPose();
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
	const float cosP = std::cos(currentPose_.pitch);
	const Vector3 forward = {
		std::sin(currentPose_.yaw) * cosP,
		-std::sin(currentPose_.pitch),
		std::cos(currentPose_.yaw) * cosP
	};
	const Vector3 target = {
		playerPos.x + currentPose_.targetOffset.x,
		playerPos.y + currentPose_.targetOffset.y,
		playerPos.z + currentPose_.targetOffset.z
	};
	float allowed = currentPose_.distance;
	if (stage_ && currentPose_.distance > 0.01f) {
		constexpr float kWallMargin = 0.25f;
		const float reach = currentPose_.distance + kWallMargin;
		const Vector3 end = { target.x - forward.x * reach, target.y - forward.y * reach, target.z - forward.z * reach };
		float t = 0.0f;
		if (stage_->Raycast(target, end, t)) {
			allowed = std::max(reach * t - kWallMargin, 0.0f);
		}
	}
	// 壁に近づくときは即座に縮め、離れるときはゆっくり戻す
	if (allowed <= actualDistance_ || blendElapsed_ < blendDuration_) {
		actualDistance_ = allowed;
	}
	else {
		actualDistance_ = std::lerp(actualDistance_, allowed, 1.0f - std::exp(-5.0f * dt));
	}
	camera_.SetTranslate({
		target.x - forward.x * actualDistance_,
		target.y - forward.y * actualDistance_,
		target.z - forward.z * actualDistance_
	});
	camera_.SetRotate({ currentPose_.pitch, currentPose_.yaw, 0.0f });
	camera_.SetFovY(currentPose_.fovY);
	camera_.Update();
}

void GameCameraController::HandleViewInput(float dt, Input* input, bool allowMouse) {
	if (currentView_ == PlayerViewHint::DashSide) {
		return; // 突進中は横視点に固定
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

	playerCamYaw_ += yawDelta;
	if (isFirstPerson) {
		firstPersonPitch_ = std::clamp(firstPersonPitch_ + pitchDelta, -1.35f, 1.35f);
	}
	else {
		playerCamPitch_ = std::clamp(playerCamPitch_ + pitchDelta, -0.35f, 1.25f);
		playerCamDistance_ = std::clamp(playerCamDistance_ + zoomDelta, playerCamMinDist_, playerCamMaxDist_);
	}
}

void GameCameraController::BeginView(PlayerViewHint nextView, const Player& player) {
	currentView_ = nextView;

	float duration = 0.8f; // 三人称へ戻る時間
	if (nextView == PlayerViewHint::TreeFirstPerson) {
		playerCamYaw_ = player.GetTreeOutwardYaw(); // 幹ではなく外側を見る
		firstPersonPitch_ = 0.0f;
		duration = 1.0f;
	}
	else if (nextView == PlayerViewHint::DashSide) {
		dashYaw_ = player.GetFacingYaw();
		playerCamYaw_ = dashYaw_; // 着地後はそのまま背後からの三人称へ戻れる
		duration = 0.45f;
	}

	blendElapsed_ = 0.0f;
	blendDuration_ = hasPose_ ? duration : 0.0f;
	hasPose_ = true;

	// 表示中の視点から補間を始める。回転は近い方向へ回るよう、開始時に一度だけ揃える
	blendFromPose_ = currentPose_;
	const float desiredYaw = MakeDesiredPose().yaw;
	blendFromPose_.yaw = desiredYaw + std::remainder(blendFromPose_.yaw - desiredYaw, 2.0f * std::numbers::pi_v<float>);
}

GameCameraController::OrbitPose GameCameraController::MakeDesiredPose() const {
	switch (currentView_) {
	case PlayerViewHint::TreeFirstPerson:
		return { smoothedFaceOffset_, playerCamYaw_, firstPersonPitch_, 0.0f, firstPersonFovY_ };
	case PlayerViewHint::DashSide:
		// 進行方向の真横から顔を中心に寄る
		return { smoothedFaceOffset_, dashYaw_ - std::numbers::pi_v<float> * 0.5f, dashCamPitch_, dashCamDistance_, baseFovY_ };
	case PlayerViewHint::ThirdPerson:
	default:
		return { playerCamTargetOffset_, playerCamYaw_, playerCamPitch_, playerCamDistance_, baseFovY_ };
	}
}

bool GameCameraController::IsPlayerHidden() const {
	constexpr float kHideDistance = 0.9f; // フードを含む頭の半径より少し大きい値
	return mode_ == GameCameraMode::PlayerFollow && hasPose_ && actualDistance_ < kHideDistance;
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