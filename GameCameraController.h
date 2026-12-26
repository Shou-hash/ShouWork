#pragma once
#include "Engine/Base/Common.h"
#include "Engine/3d/Camera.h"

enum class GameCameraMode {
	Locked,       // 0: カメラ動けない状態（初期）
	Debug,        // 1: DebugCamera（自由移動）
	PlayerFollow  // 2: Camera（プレイヤー追従・視点＆距離のみ操作・プレイヤー操作可）
};

class GameCameraController {
public:
	void Initialize(const struct Transform& palaceTransform);
	void ResetToPalace(const struct Transform& palaceTransform);
	void CycleMode(float playerFacingYaw);
	void Update(float dt, Input* input, bool blockInput, const Vector3& playerPosition);
	void DrawImGui(const struct Transform& palaceTransform, float playerFacingYaw);

	GameCameraMode GetMode() const { return mode_; }
	const char* GetModeShortLabel() const;
	bool IsPlayerControlMode() const { return mode_ == GameCameraMode::PlayerFollow; }

	float GetPlayerCamYaw() const { return playerCamYaw_; }
	const Matrix4x4& GetViewMatrix() const { return viewMatrix_; }
	const Matrix4x4& GetProjectionMatrix() const { return projectionMatrix_; }
	Vector3 GetActiveCameraPosition() const;

	Camera& GetCamera() { return camera_; }
	const Camera& GetCamera() const { return camera_; }
	DebugCamera& GetDebugCamera() { return debugCamera_; }
	const DebugCamera& GetDebugCamera() const { return debugCamera_; }

	void SetFarClip(float farClip);

private:
	void UpdatePlayerFollowCamera(float dt, Input* input, bool blockInput, const Vector3& playerPosition);

	Camera camera_;
	DebugCamera debugCamera_;
	GameCameraMode mode_ = GameCameraMode::Locked;

	// PlayerFollow カメラ用パラメータ（座標はプレイヤー固定、視点と距離のみ変更）
	float playerCamYaw_ = 0.0f;
	float playerCamPitch_ = 0.28f;
	float playerCamDistance_ = 10.0f;
	float playerCamMinDist_ = 3.0f;
	float playerCamMaxDist_ = 30.0f;
	Vector3 playerCamTargetOffset_ = { 0.0f, 1.6f, 0.0f };

	Matrix4x4 viewMatrix_{};
	Matrix4x4 projectionMatrix_{};
};