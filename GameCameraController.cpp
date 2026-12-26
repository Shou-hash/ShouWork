#define NOMINMAX
#include "GameCameraController.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"
#include <algorithm>
#include <cmath>

void GameCameraController::Initialize(const struct Transform& palaceTransform) {
	camera_.Initialize();
	debugCamera_.Initialize();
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
		DebugConsole::LogInfo("Camera Mode: Player Camera (Player Control ON)");
		break;

	case GameCameraMode::PlayerFollow:
	default:
		// 3回目 Tab: Camera → 固定（動けない状態）
		mode_ = GameCameraMode::Locked;
		DebugConsole::LogInfo("Camera Mode: Locked (Camera & Player Fixed)");
		break;
	}
}

void GameCameraController::Update(float dt, Input* input, bool blockInput, const Vector3& playerPosition) {
	if (mode_ == GameCameraMode::Debug) {
		if (!blockInput && input) {
			debugCamera_.Update(input);
		}
		viewMatrix_ = debugCamera_.GetViewMatrix();
		projectionMatrix_ = debugCamera_.GetProjectionMatrix();
	}
	else if (mode_ == GameCameraMode::PlayerFollow) {
		UpdatePlayerFollowCamera(dt, input, blockInput, playerPosition);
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
	const Vector3& playerPosition)
{
	// 視点回転（矢印キー / 右クリックドラッグ）と距離（Q・E / マウスホイール）のみ変更
	if (!blockInput && input) {
		const float rotSpeed = 1.9f;
		const float zoomSpeed = 12.0f;
		if (input->PushKey(DIK_LEFT)) { playerCamYaw_ -= rotSpeed * dt; }
		if (input->PushKey(DIK_RIGHT)) { playerCamYaw_ += rotSpeed * dt; }
		if (input->PushKey(DIK_UP)) { playerCamPitch_ += rotSpeed * dt; }
		if (input->PushKey(DIK_DOWN)) { playerCamPitch_ -= rotSpeed * dt; }
		if (input->PushKey(DIK_Q)) { playerCamDistance_ -= zoomSpeed * dt; }
		if (input->PushKey(DIK_E)) { playerCamDistance_ += zoomSpeed * dt; }
	}

#ifdef USE_IMGUI
	if (!blockInput) {
		const ImGuiIO& io = ImGui::GetIO();
		if (!io.WantCaptureMouse) {
			if (io.MouseDown[1]) { // 右ドラッグで視点回転
				playerCamYaw_ += io.MouseDelta.x * 0.006f;
				playerCamPitch_ += io.MouseDelta.y * 0.006f;
			}
			if (std::abs(io.MouseWheel) > 0.001f) { // ホイールで距離変更
				playerCamDistance_ -= io.MouseWheel * 1.5f;
			}
		}
	}
#endif

	playerCamPitch_ = std::clamp(playerCamPitch_, -0.35f, 1.25f);
	playerCamDistance_ = std::clamp(playerCamDistance_, playerCamMinDist_, playerCamMaxDist_);

	// 注視点をプレイヤー座標に固定し、距離と角度からカメラ位置を算出
	const Vector3 target = {
		playerPosition.x + playerCamTargetOffset_.x,
		playerPosition.y + playerCamTargetOffset_.y,
		playerPosition.z + playerCamTargetOffset_.z
	};

	const float cosP = std::cos(playerCamPitch_);
	const float sinP = std::sin(playerCamPitch_);
	const float sinY = std::sin(playerCamYaw_);
	const float cosY = std::cos(playerCamYaw_);

	const Vector3 camPos = {
		target.x - sinY * cosP * playerCamDistance_,
		target.y + sinP * playerCamDistance_,
		target.z - cosY * cosP * playerCamDistance_
	};

	camera_.SetTranslate(camPos);
	camera_.LookAt(target);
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