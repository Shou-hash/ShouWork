#define NOMINMAX
#include "Engine/3d/SkeletonPose.h"
#include <algorithm>
#include <cmath>

namespace {
	Vector3 LerpVector(const Vector3& a, const Vector3& b, float t) {
		return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
	}

	Quaternion QuatNormalize(const Quaternion& q) {
		float lenSq = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
		if (lenSq < 1e-12f) { return { 0.0f, 0.0f, 0.0f, 1.0f }; }
		float inv = 1.0f / std::sqrt(lenSq);
		return { q.x * inv, q.y * inv, q.z * inv, q.w * inv };
	}

	// 行ベクトル(DirectX)準拠の QuaternionTransform -> 4x4行列 (S * R * T)
	Matrix4x4 MakeMatrixFromQuaternionTransform(const QuaternionTransform& qt) {
		Quaternion q = QuatNormalize(qt.rotate);
		const float xx = q.x * q.x;
		const float yy = q.y * q.y;
		const float zz = q.z * q.z;
		const float xy = q.x * q.y;
		const float xz = q.x * q.z;
		const float yz = q.y * q.z;
		const float wx = q.w * q.x;
		const float wy = q.w * q.y;
		const float wz = q.w * q.z;

		const float r00 = 1.0f - 2.0f * (yy + zz);
		const float r01 = 2.0f * (xy + wz);
		const float r02 = 2.0f * (xz - wy);

		const float r10 = 2.0f * (xy - wz);
		const float r11 = 1.0f - 2.0f * (xx + zz);
		const float r12 = 2.0f * (yz + wx);

		const float r20 = 2.0f * (xz + wy);
		const float r21 = 2.0f * (yz - wx);
		const float r22 = 1.0f - 2.0f * (xx + yy);

		Matrix4x4 m{};
		m.m[0][0] = qt.scale.x * r00;
		m.m[0][1] = qt.scale.x * r01;
		m.m[0][2] = qt.scale.x * r02;
		m.m[0][3] = 0.0f;

		m.m[1][0] = qt.scale.y * r10;
		m.m[1][1] = qt.scale.y * r11;
		m.m[1][2] = qt.scale.y * r12;
		m.m[1][3] = 0.0f;

		m.m[2][0] = qt.scale.z * r20;
		m.m[2][1] = qt.scale.z * r21;
		m.m[2][2] = qt.scale.z * r22;
		m.m[2][3] = 0.0f;

		m.m[3][0] = qt.translate.x;
		m.m[3][1] = qt.translate.y;
		m.m[3][2] = qt.translate.z;
		m.m[3][3] = 1.0f;
		return m;
	}

	Matrix4x4 MakeInverseTranspose3x3(const Matrix4x4& m) {
		const double m00 = m.m[0][0], m01 = m.m[0][1], m02 = m.m[0][2];
		const double m10 = m.m[1][0], m11 = m.m[1][1], m12 = m.m[1][2];
		const double m20 = m.m[2][0], m21 = m.m[2][1], m22 = m.m[2][2];

		const double c00 = m11 * m22 - m12 * m21;
		const double c01 = m12 * m20 - m10 * m22;
		const double c02 = m10 * m21 - m11 * m20;
		const double det = m00 * c00 + m01 * c01 + m02 * c02;
		if (std::abs(det) < 1e-24) {
			return MakeIdentity4x4();
		}
		const double invDet = 1.0 / det;

		Matrix4x4 r{};
		r.m[0][0] = static_cast<float>(c00 * invDet);
		r.m[0][1] = static_cast<float>(c01 * invDet);
		r.m[0][2] = static_cast<float>(c02 * invDet);
		r.m[1][0] = static_cast<float>((m21 * m02 - m22 * m01) * invDet);
		r.m[1][1] = static_cast<float>((m22 * m00 - m20 * m02) * invDet);
		r.m[1][2] = static_cast<float>((m20 * m01 - m21 * m00) * invDet);
		r.m[2][0] = static_cast<float>((m01 * m12 - m02 * m11) * invDet);
		r.m[2][1] = static_cast<float>((m02 * m10 - m00 * m12) * invDet);
		r.m[2][2] = static_cast<float>((m00 * m11 - m01 * m10) * invDet);
		r.m[3][3] = 1.0f;
		return r;
	}

	bool IsZeroMatrix(const Matrix4x4& m) {
		float sum = 0.0f;
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				sum += std::abs(m.m[r][c]);
			}
		}
		return sum < 1e-6f;
	}

	template <typename T, typename Interpolate>
	T EvaluateCurve(const AnimationCurve<T>& curve, float time, const T& fallback, Interpolate interpolate) {
		const auto& keys = curve.keyframes;
		if (keys.empty()) { return fallback; }
		if (time <= keys.front().time) { return keys.front().value; }
		if (time >= keys.back().time) { return keys.back().value; }
		const auto next = std::upper_bound(keys.begin(), keys.end(), time,
			[](float t, const Keyframe<T>& key) { return t < key.time; });
		const auto previous = next - 1;
		const float span = std::max(next->time - previous->time, 1e-6f);
		return interpolate(previous->value, next->value, std::clamp((time - previous->time) / span, 0.0f, 1.0f));
	}
}

Quaternion SkeletonPose::Slerp(const Quaternion& a, const Quaternion& b, float t) {
	Quaternion q0 = QuatNormalize(a);
	Quaternion q1 = QuatNormalize(b);
	float dot = q0.x * q1.x + q0.y * q1.y + q0.z * q1.z + q0.w * q1.w;
	if (dot < 0.0f) {
		dot = -dot;
		q1 = { -q1.x, -q1.y, -q1.z, -q1.w };
	}
	float s0 = 1.0f - t;
	float s1 = t;
	if (dot <= 0.9995f) {
		const float theta = std::acos(std::clamp(dot, -1.0f, 1.0f));
		const float sinTheta = std::sin(theta);
		s0 = std::sin((1.0f - t) * theta) / sinTheta;
		s1 = std::sin(t * theta) / sinTheta;
	}
	return QuatNormalize({
		q0.x * s0 + q1.x * s1,
		q0.y * s0 + q1.y * s1,
		q0.z * s0 + q1.z * s1,
		q0.w * s0 + q1.w * s1
		});
}

void SkeletonPose::Evaluate(const Skeleton& skeleton, const Animation* clip, float time, std::vector<QuaternionTransform>& outPose) {
	const auto& joints = skeleton.joints;
	outPose.resize(joints.size());
	for (size_t i = 0; i < joints.size(); ++i) {
		QuaternionTransform qt = joints[i].transform;
		if (clip) {
			const auto it = clip->nodeAnimations.find(joints[i].name);
			if (it != clip->nodeAnimations.end()) {
				qt.translate = EvaluateCurve(it->second.translate, time, qt.translate, LerpVector);
				qt.rotate = EvaluateCurve(it->second.rotate, time, qt.rotate, SkeletonPose::Slerp);
				qt.scale = EvaluateCurve(it->second.scale, time, qt.scale, LerpVector);
			}
		}
		outPose[i] = qt;
	}
}

void SkeletonPose::Blend(
	const std::vector<QuaternionTransform>& from,
	const std::vector<QuaternionTransform>& to,
	float t,
	std::vector<QuaternionTransform>& outPose)
{
	outPose.resize(to.size());
	for (size_t i = 0; i < to.size(); ++i) {
		outPose[i].translate = LerpVector(from[i].translate, to[i].translate, t);
		outPose[i].rotate = Slerp(from[i].rotate, to[i].rotate, t);
		outPose[i].scale = LerpVector(from[i].scale, to[i].scale, t);
	}
}

void SkeletonPose::Apply(Model& model, const std::vector<QuaternionTransform>& pose) {
	if (!model.skinningData) { return; }
	auto& joints = model.skeleton.joints;
	const size_t count = std::min({ joints.size(), pose.size(), static_cast<size_t>(kMaxBones) });
	model.skinningData->useSkinning = 1u;
	for (size_t i = 0; i < count; ++i) {
		Joint& joint = joints[i];
		joint.localMatrix = MakeMatrixFromQuaternionTransform(pose[i]);
		const int32_t parent = joint.parent.value_or(-1);
		joint.skeletonSpaceMatrix = (parent >= 0 && static_cast<size_t>(parent) < count)
			? Multiply(joint.localMatrix, joints[parent].skeletonSpaceMatrix)
			: joint.localMatrix;

		const Matrix4x4 skin = IsZeroMatrix(joint.inverseBindPoseMatrix)
			? joint.skeletonSpaceMatrix
			: Multiply(joint.inverseBindPoseMatrix, joint.skeletonSpaceMatrix);
		model.skinningData->bones[i].skeletonSpaceMatrix = skin;
		model.skinningData->bones[i].skeletonSpaceInverseTransposeMatrix = MakeInverseTranspose3x3(skin);
	}
}
