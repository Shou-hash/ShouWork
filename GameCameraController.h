#pragma once
#include "Engine/Base/Common.h"
#include "Engine/3d/Camera.h"
#include "Player.h"
#include <algorithm>
#include <cstdint>
#include <functional>
#include <vector>

class PalaceStage;

enum class GameCameraMode {
	Locked,       // 0: カメラ動けない状態（初期）
	Debug,        // 1: DebugCamera（自由移動）
	PlayerFollow  // 2: Camera（プレイヤー追従・視点＆距離のみ操作・プレイヤー操作可）
};

// 一人称で狙える部位
struct AimTarget {
	Vector3 position;
	float radius;
	bool isHead;
};

// 照準の状態。画面中央のマークはこれを見て描く
struct AimState {
	bool isActive = false;  // 木の上で狙っている間だけ true
	int target = -1;        // 吸い付いている部位の番号（無ければ -1）
	float lock = 0.0f;      // 狙いが定まった度合い (0〜1)
	Vector3 position = { 0.0f, 0.0f, 0.0f };
	float distance = 0.0f;
	bool isHead = false;
	bool IsLocked() const { return target >= 0 && lock > 0.5f; }
};

// 演出で見せたい構図。壁や木を避ける調整はカメラ側で行う
struct CinematicView {
	Vector3 focus = { 0.0f, 0.0f, 0.0f }; // 画面の中心に置く点
	float yaw = 0.0f;
	float pitch = 0.0f;
	float radius = 1.0f;     // この半径の球が画面に収まる距離まで離れる
	float fovY = 0.62f;
	// 建物や木に隠したくない体の範囲
	Vector3 bodyCenter = { 0.0f, 0.0f, 0.0f };
	float bodyHalfWidth = 1.0f;
	float bodyHalfHeight = 1.0f;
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
	// ボスの体など、動く物にもカメラがめり込まないようにする（当たれば true と位置の割合を返す関数）
	void SetMovingObstacle(std::function<bool(const Vector3&, const Vector3&, float&)> raycast) { raycastMovingObstacle_ = std::move(raycast); }
	// 衝撃で画面を揺らす（strength 1 で大きな揺れ）
	void AddShake(float strength);
	// 大きな敵が近くにいる間、全身が入るよう視野を広げる（0: 通常 / 1: 最も広い）
	void SetWideView(float amount) { wideViewTarget_ = amount; }
	// 距離の上限などを宮殿の大きさに合わせる
	void SetStageScale(float scale) { stageScale_ = scale; }

	// 演出カメラ: 毎フレーム構図を渡す。shotId が変わると blend 秒で（道が塞がっていれば即座に）次の構図へ移る
	void PlayCinematic(const CinematicView& view, uint32_t shotId, float blend);
	void EndCinematic(float blend);
	bool IsCinematic() const { return cinematicShot_ != 0; }
	// 一瞬だけ画角を狭める・広げる（命中や突進の勢い付け）
	void AddFovKick(float amount) { fovKick_ += amount; }

	// 一人称で狙える部位を渡す。近くへ向けると磁石のように吸い付く
	void SetAimTargets(const std::vector<AimTarget>& targets, float range);
	const AimState& GetAim() const { return aim_; }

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

	// 画面に出すカメラの状態
	struct CameraState {
		Vector3 position = { 0.0f, 0.0f, 0.0f };
		float yaw = 0.0f;
		float pitch = 0.0f;
		float fovY = 0.45f;
	};

	void UpdatePlayerFollowCamera(float dt, Input* input, bool blockInput, bool allowMouse, const Player& player);
	void HandleViewInput(float dt, Input* input, bool allowMouse);
	void BeginView(PlayerViewHint nextView, const Player& player);
	OrbitPose MakeDesiredPose(const Player& player) const;
	CameraState UpdateCinematicView(float dt);
	void ChooseCinematicAngle();
	void StartTransition(float duration);
	void ApplyCamera(float dt, const CameraState& desired);
	void UpdateAimAssist(float dt, const Vector3& eye);
	// 注視点から後ろへ、カメラを置ける距離を返す
	float ComputeFreeDistance(const Vector3& target, float yaw, float pitch, float distance, bool includeMoving = true) const;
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
	float wideFovY_ = 0.90f; // 大きな敵が近くにいるときの視野
	float firstPersonPitch_ = 0.0f;
	float firstPersonFovY_ = 0.85f;
	float dashCamDistance_ = 2.6f;
	float dashCamPitch_ = 0.06f;

	const PalaceStage* stage_ = nullptr;
	std::function<bool(const Vector3&, const Vector3&, float&)> raycastMovingObstacle_;
	float shake_ = 0.0f;
	float shakeTime_ = 0.0f;
	float wideViewTarget_ = 0.0f;
	float wideView_ = 0.0f;
	float actualDistance_ = 0.0f; // 建物や木で縮めた後の、注視点からの実際の距離
	Vector3 focusPosition_ = { 0.0f, 0.0f, 0.0f };
	float previousYaw_ = 0.0f;
	float stageScale_ = 1.0f;

	// 演出カメラ
	CinematicView cinematicView_{};
	uint32_t cinematicShot_ = 0;       // 0 なら演出なし
	float cinematicYawOffset_ = 0.0f;  // 壁や木を避けるために構図からずらす角度
	float cinematicPitchOffset_ = 0.0f;
	float cinematicNearness_ = 1.0f;   // 手前の橋などを避けて近づく割合（1: 構図どおりの距離）
	float cinematicDistance_ = 0.0f;
	CameraState current_{};            // 今画面に出しているカメラ
	CameraState transitionFrom_{};
	float transitionElapsed_ = 0.0f;
	float transitionDuration_ = 0.0f;
	float transitionLift_ = -1.0f;     // 移る途中で持ち上げる高さ（負なら未決定）
	float fovKick_ = 0.0f;

	// 技の視点
	float skillYaw_ = 0.0f;            // 技を出したときの向き
	bool isTargetedDash_ = false;
	Vector3 dashTarget_ = { 0.0f, 0.0f, 0.0f };
	float dashTargetRadius_ = 1.0f;

	// 照準
	std::vector<AimTarget> aimTargets_;
	float aimRange_ = 0.0f;
	AimState aim_{};
	Vector2 aimInput_ = { 0.0f, 0.0f }; // このフレームに視点を動かした量 (yaw, pitch)

	Matrix4x4 viewMatrix_{};
	Matrix4x4 projectionMatrix_{};
};