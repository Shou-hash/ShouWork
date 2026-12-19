#include "DebugCamera.h"
#include <cmath>

void DebugCamera::Initialize()
{
	rotation_ = { 0.0f, 0.0f, 0.0f };
	translation_ = { 0.0f, 0.0f, -20.0f };

	fovY_ = 0.45f;
	aspectRatio_ = 1280.0f / 720.0f;
	nearClip_ = 0.1f;
	farClip_ = 5000.0f;
	moveSpeed_ = 0.8f;
	rotateSpeed_ = 0.02f;

	UpdateViewMatrix();
	projectionMatrix_ = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
}

void DebugCamera::SetTranslation(const Vector3& translation)
{
	translation_ = translation;
	UpdateViewMatrix();
}

void DebugCamera::SetRotation(const Vector3& rotation)
{
	rotation_ = rotation;
	UpdateViewMatrix();
}

void DebugCamera::SetFarClip(float farClip)
{
	farClip_ = farClip;
	projectionMatrix_ = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
}

void DebugCamera::SetProjection(float fovY, float aspectRatio, float nearClip, float farClip)
{
	fovY_ = fovY;
	aspectRatio_ = aspectRatio;
	nearClip_ = nearClip;
	farClip_ = farClip;
	projectionMatrix_ = MakePerspectiveFovMatrix(fovY_, aspectRatio_, nearClip_, farClip_);
}

void DebugCamera::UpdateViewMatrix()
{
	Matrix4x4 matRotX = MakeRotateXMatrix(rotation_.x);
	Matrix4x4 matRotY = MakeRotateYMatrix(rotation_.y);
	Matrix4x4 matRotZ = MakeRotateZMatrix(rotation_.z);
	Matrix4x4 matRot = Multiply(matRotX, Multiply(matRotY, matRotZ));
	Matrix4x4 matTrans = MakeTranslateMatrix(translation_);
	Matrix4x4 worldMatrix = Multiply(matRot, matTrans);
	viewMatrix_ = Inverse(worldMatrix);
}

void DebugCamera::Update(const Input* input)
{
	if (!input) { return; }

	if (input->PushKey(DIK_UP)) { rotation_.x -= rotateSpeed_; }
	if (input->PushKey(DIK_DOWN)) { rotation_.x += rotateSpeed_; }
	if (input->PushKey(DIK_LEFT)) { rotation_.y -= rotateSpeed_; }
	if (input->PushKey(DIK_RIGHT)) { rotation_.y += rotateSpeed_; }

	Vector3 move = { 0.0f, 0.0f, 0.0f };
	if (input->PushKey(DIK_W)) { move.z += moveSpeed_; }
	if (input->PushKey(DIK_S)) { move.z -= moveSpeed_; }
	if (input->PushKey(DIK_D)) { move.x += moveSpeed_; }
	if (input->PushKey(DIK_A)) { move.x -= moveSpeed_; }
	if (input->PushKey(DIK_SPACE)) { move.y += moveSpeed_; }
	if (input->PushKey(DIK_LSHIFT)) { move.y -= moveSpeed_; }

	Matrix4x4 matRotX = MakeRotateXMatrix(rotation_.x);
	Matrix4x4 matRotY = MakeRotateYMatrix(rotation_.y);
	Matrix4x4 matRotZ = MakeRotateZMatrix(rotation_.z);
	Matrix4x4 matRot = Multiply(matRotX, Multiply(matRotY, matRotZ));
	Vector3 rotatedMove = TransformNormal(move, matRot);

	translation_.x += rotatedMove.x;
	translation_.y += rotatedMove.y;
	translation_.z += rotatedMove.z;

	UpdateViewMatrix();
}