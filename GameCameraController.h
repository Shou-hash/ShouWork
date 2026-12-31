#pragma once
#include "Engine/Base/Common.h"
#include "Engine/3d/Camera.h"
#include "Player.h"

class PalaceStage;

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
	// allowMouse: Sceneビューポート上など、マウスで視点操作してよいとき true
	void Update(float dt, Input* input, bool blockInput, bool allowMouse, const Player& player);
	void DrawImGui(const struct Transform& palaceTransform, float playerFacingYaw);

	GameCameraMode GetMode() const { return mode_; }
	const char* GetModeShortLabel() const;
	bool IsPlayerControlMode() const { return mode_ == GameCameraMode::PlayerFollow; }

	float GetPlayerCamYaw() const { return playerCamYaw_; }
	const Matrix4x4& GetViewMatrix() const { return viewMatrix_; }
	const Matrix4x4& GetProjectionMatrix() const { return projectionMatrix_; }
	Vector3 GetActiveCameraPosition() const;
	Vector3 GetCameraForward() const { return camera_.GetForward(); }
	// カメラが頭の中にある（一人称）間はプレイヤーを描画しない
	bool IsPlayerHidden() const;

	Camera& GetCamera() { return camera_; }
	const Camera& GetCamera() const { return camera_; }
	DebugCamera& GetDebugCamera() { return debugCamera_; }
	const DebugCamera& GetDebugCamera() const { return debugCamera_; }

	void SetFarClip(float farClip);

	// カメラが建物や木を突き抜けないよう、当たる手前まで距離を自動で縮める
	void SetStage(const PalaceStage* stage) { stage_ = stage; }
	// 追従カメラが見ている位置（プレイヤーの顔のあたり）
	Vector3 GetFocusPosition() const { return focusPosition_; }

private:
	// 注視点（プレイヤーからの相対位置）を中心とした軌道で視点を表す。一人称は distance = 0
	struct OrbitPose {
		Vector3 targetOffset = { 0.0f, 0.0f, 0.0f };
		float yaw = 0.0f;
		float pitch = 0.0f;
		float distance = 0.0f;
		float fovY = 0.45f;
	};

	void UpdatePlayerFollowCamera(float dt, Input* input, bool blockInput, bool allowMouse, const Player& player);
	void HandleViewInput(float dt, Input* input, bool allowMouse);
	void BeginView(PlayerViewHint nextView, const Player& player);
	OrbitPose MakeDesiredPose() const;
	// 注視点から後ろへ、カメラを置ける距離を返す
	float ComputeFreeDistance(const Vector3& target, float yaw, float pitch, float distance) const;
	float ChooseDashSide(const Player& player) const;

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

	// 視点の切り替え（三人称 / 木の一人称 / 突進の横視点）
	PlayerViewHint currentView_ = PlayerViewHint::ThirdPerson;
	bool hasPose_ = false;            // false の間は補間せず即座に目標の視点にする
	OrbitPose currentPose_{};         // 実際に表示中の視点
	OrbitPose blendFromPose_{};
	float blendElapsed_ = 0.0f;
	float blendDuration_ = 0.0f;      // 0 なら補間なし
	Vector3 smoothedFaceOffset_ = { 0.0f, 0.0f, 0.0f };
	float dashYaw_ = 0.0f;
	float dashSide_ = 1.0f;           // 1: 進行方向の右から / -1: 左から映す
	float baseFovY_ = 0.45f;
	float firstPersonPitch_ = 0.0f;
	float firstPersonFovY_ = 0.85f;
	float dashCamDistance_ = 2.6f;
	float dashCamPitch_ = 0.06f;

	const PalaceStage* stage_ = nullptr;
	float actualDistance_ = 0.0f; // 建物や木で縮めた後の、注視点からの実際の距離
	Vector3 focusPosition_ = { 0.0f, 0.0f, 0.0f };
	float previousYaw_ = 0.0f;

	Matrix4x4 viewMatrix_{};
	Matrix4x4 projectionMatrix_{};
};