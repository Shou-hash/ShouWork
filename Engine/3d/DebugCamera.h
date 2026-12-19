#pragma once
#include "Engine/Base/Common.h"

class Input;

class DebugCamera
{
public:
	void Initialize();
	void Update(const Input* input);

	void SetTranslation(const Vector3& translation);
	void SetRotation(const Vector3& rotation);
	void SetMoveSpeed(float speed) { moveSpeed_ = speed; }
	void SetRotateSpeed(float speed) { rotateSpeed_ = speed; }
	void SetFarClip(float farClip);
	void SetProjection(float fovY, float aspectRatio, float nearClip, float farClip);

	const Matrix4x4& GetViewMatrix() const { return viewMatrix_; }
	const Matrix4x4& GetProjectionMatrix() const { return projectionMatrix_; }
	const Vector3& GetTranslation() const { return translation_; }
	const Vector3& GetRotation() const { return rotation_; }
	float GetMoveSpeed() const { return moveSpeed_; }
	float GetFarClip() const { return farClip_; }

private:
	void UpdateViewMatrix();

	Vector3 rotation_ = { 0.0f, 0.0f, 0.0f };
	Vector3 translation_ = { 0.0f, 0.0f, -50.0f };

	float fovY_ = 0.45f;
	float aspectRatio_ = 1280.0f / 720.0f;
	float nearClip_ = 0.1f;
	float farClip_ = 5000.0f;
	float moveSpeed_ = 0.8f;
	float rotateSpeed_ = 0.02f;

	Matrix4x4 viewMatrix_ = MakeIdentity4x4();
	Matrix4x4 projectionMatrix_ = MakeIdentity4x4();
};