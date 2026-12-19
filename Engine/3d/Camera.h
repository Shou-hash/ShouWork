#pragma once
#include "Engine/Base/Common.h"

class Camera {
public:
	Camera() = default;
	~Camera() = default;

	void Initialize();
	void Update();

	// 指定ワールド座標の方を向く（ロールは 0 にリセット）
	void LookAt(const Vector3& target);

	// 姿勢・投影パラメータ設定
	void SetTranslate(const Vector3& translate) { transform_.translate = translate; }
	void SetRotate(const Vector3& rotate) { transform_.rotate = rotate; }
	void SetFovY(float fovY) { fovY_ = fovY; }
	void SetAspectRatio(float aspectRatio) { aspectRatio_ = aspectRatio; }
	void SetNearClip(float nearClip) { nearClip_ = nearClip; }
	void SetFarClip(float farClip) { farClip_ = farClip; }

	// ゲッター
	const Vector3& GetTranslate() const { return transform_.translate; }
	const Vector3& GetRotate() const { return transform_.rotate; }
	float GetFovY() const { return fovY_; }
	float GetAspectRatio() const { return aspectRatio_; }
	float GetNearClip() const { return nearClip_; }
	float GetFarClip() const { return farClip_; }

	const Matrix4x4& GetWorldMatrix() const { return worldMatrix_; }
	const Matrix4x4& GetViewMatrix() const { return viewMatrix_; }
	const Matrix4x4& GetProjectionMatrix() const { return projectionMatrix_; }
	const Matrix4x4& GetViewProjectionMatrix() const { return viewProjectionMatrix_; }

	// 方向ベクトル（ワールド空間）
	Vector3 GetForward() const;
	Vector3 GetRight() const;
	Vector3 GetUp() const;

private:
	Matrix4x4 MakeRotationMatrix() const;

	struct Transform transform_ = { { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -20.0f } };
	float fovY_ = 0.45f;
	float aspectRatio_ = static_cast<float>(WinApp::kWindowWidth) / static_cast<float>(WinApp::kWindowHeight);
	float nearClip_ = 0.1f;
	float farClip_ = 100.0f;

	Matrix4x4 worldMatrix_ = MakeIdentity4x4();
	Matrix4x4 viewMatrix_ = MakeIdentity4x4();
	Matrix4x4 projectionMatrix_ = MakeIdentity4x4();
	Matrix4x4 viewProjectionMatrix_ = MakeIdentity4x4();
};