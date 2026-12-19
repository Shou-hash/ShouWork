#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Engine/3d/Camera.h"
#include <cmath>

void Camera::Initialize() {
	transform_.scale = { 1.0f, 1.0f, 1.0f };
	transform_.rotate = { 0.0f, 0.0f, 0.0f };
	transform_.translate = { 0.0f, 0.0f, -20.0f };

	fovY_ = 0.45f;
	aspectRatio_ = static_cast<float>(WinApp::kWindowWidth) / static_cast<float>(WinApp::kWindowHeight);
	nearClip_ = 0.1f;
	farClip_ = 100.0f;

	Update();
}

Matrix4x4 Camera::MakeRotationMatrix() const {
	Matrix4x4 matRotX = MakeRotateXMatrix(transform_.rotate.x);
	Matrix4x4 matRotY = MakeRotateYMatrix(transform_.rotate.y);
	Matrix4x4 matRotZ = MakeRotateZMatrix(transform_.rotate.z);
	return Multiply(matRotX, Multiply(matRotY, matRotZ));
}

void Camera::Update() {
	Matrix4x4 matRot = MakeRotationMatrix();
	Matrix4x4 matTrans = MakeTranslateMatrix(transform_.translate);

	worldMatrix_ = Multiply(matRot, matTrans);
	viewMatrix_ = Inverse(worldMatrix_);
	projectionMatrix_ = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
	viewProjectionMatrix_ = Multiply(viewMatrix_, projectionMatrix_);
}

void Camera::LookAt(const Vector3& target) {
	Vector3 dir = {
		target.x - transform_.translate.x,
		target.y - transform_.translate.y,
		target.z - transform_.translate.z
	};
	float horizLen = std::sqrt(dir.x * dir.x + dir.z * dir.z);
	if (horizLen < 1e-6f && std::abs(dir.y) < 1e-6f) {
		return;
	}
	transform_.rotate.y = std::atan2(dir.x, dir.z);
	transform_.rotate.x = std::atan2(-dir.y, horizLen);
	transform_.rotate.z = 0.0f;
	Update();
}

Vector3 Camera::GetForward() const {
	return TransformNormal({ 0.0f, 0.0f, 1.0f }, MakeRotationMatrix());
}

Vector3 Camera::GetRight() const {
	return TransformNormal({ 1.0f, 0.0f, 0.0f }, MakeRotationMatrix());
}

Vector3 Camera::GetUp() const {
	return TransformNormal({ 0.0f, 1.0f, 0.0f }, MakeRotationMatrix());
}