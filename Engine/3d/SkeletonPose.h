#pragma once
#include "Engine/Base/Common.h"
#include <vector>

// 骨アニメーションの姿勢の計算。姿勢は関節ごとのローカル変換の配列で表す
namespace SkeletonPose {
	Quaternion Slerp(const Quaternion& a, const Quaternion& b, float t);

	// clip の time 秒時点の姿勢を求める。clip が nullptr、または動かない関節は基本姿勢のまま
	void Evaluate(const Skeleton& skeleton, const Animation* clip, float time, std::vector<QuaternionTransform>& outPose);

	// from から to へ t(0〜1) の割合で混ぜる（要素数は同じであること）
	void Blend(
		const std::vector<QuaternionTransform>& from,
		const std::vector<QuaternionTransform>& to,
		float t,
		std::vector<QuaternionTransform>& outPose);

	// 姿勢を親子順に行列へ直し、描画用のスキニングバッファへ書き込む
	void Apply(Model& model, const std::vector<QuaternionTransform>& pose);
}
