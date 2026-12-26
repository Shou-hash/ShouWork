#pragma once
#include "Engine/3d/ModelLoader.h"
#include <cmath>
#include <memory>
#include <numbers>
#include <vector>

namespace SceneModelUtils {

	inline Matrix4x4 MakeInverseTranspose(const Matrix4x4& m) {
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

	// UVが変化したインスタンスだけ行列を再生成する
	inline void UpdateModelUV(const std::shared_ptr<Model>& model) {
		if (!model) { return; }

		auto updateList = [](std::vector<RenderMeshInstance>& list) {
			for (auto& inst : list) {
				if (!inst.materialData) { continue; }
				const bool unchanged = inst.uvCacheValid &&
					inst.cachedUvScale[0] == inst.uiUVScale[0] &&
					inst.cachedUvScale[1] == inst.uiUVScale[1] &&
					inst.cachedUvRotate == inst.uiUVRotate &&
					inst.cachedUvTranslate[0] == inst.uiUVTranslate[0] &&
					inst.cachedUvTranslate[1] == inst.uiUVTranslate[1];
				if (unchanged) { continue; }

				inst.uvScale.x = inst.uiUVScale[0];
				inst.uvScale.y = inst.uiUVScale[1];
				inst.uvRotate.z = inst.uiUVRotate * (std::numbers::pi_v<float> / 180.0f);
				inst.uvTranslate.x = inst.uiUVTranslate[0];
				inst.uvTranslate.y = inst.uiUVTranslate[1];
				inst.materialData->uvTransform = MakeUVTransformMatrix(inst.uvScale, inst.uvRotate, inst.uvTranslate);

				inst.cachedUvScale[0] = inst.uiUVScale[0];
				inst.cachedUvScale[1] = inst.uiUVScale[1];
				inst.cachedUvRotate = inst.uiUVRotate;
				inst.cachedUvTranslate[0] = inst.uiUVTranslate[0];
				inst.cachedUvTranslate[1] = inst.uiUVTranslate[1];
				inst.uvCacheValid = true;
			}
			};

		updateList(model->instances);
		updateList(model->mergedInstances);
	}

} // namespace SceneModelUtils