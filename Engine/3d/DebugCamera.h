#pragma once
#include "Engine/Base/Common.h"

class Input; // 前方宣言

/// <summary>
/// デバッグカメラ
/// </summary>
class DebugCamera
{
public:
    /// <summary>
    /// 初期化
    /// </summary>
    void Initialize();

    /// <summary>
    /// 更新
    /// </summary>
    void Update(const Input* input);

    // ゲッター
    const Matrix4x4& GetViewMatrix() const { return viewMatrix_; }
    const Matrix4x4& GetProjectionMatrix() const { return projectionMatrix_; }
    const Vector3& GetTranslation() const { return translation_; }

private:
    // X, Y, Z軸回りのローカル回転角
    Vector3 rotation_ = { 0.0f, 0.0f, 0.0f };

    // ローカル座標
    Vector3 translation_ = { 0.0f, 0.0f, -50.0f };

    // ビュー行列
    Matrix4x4 viewMatrix_;

    // 射影行列
    Matrix4x4 projectionMatrix_;
};