#define NOMINMAX
#include "FoliageGrowController.h"
#include <algorithm>
#include <cmath>
#include <cstring>

void FoliageGrowController::Clear() {
	entries_.clear();
	managedModels_.clear();
	progress_ = 0.0f;
	targetProgress_ = 0.0f;
	isDirty_ = true;
}

void FoliageGrowController::TrackModel(const std::shared_ptr<Model>& model) {
	if (!model) { return; }
	for (const auto& m : managedModels_) {
		if (m == model) { return; }
	}
	managedModels_.push_back(model);
}

void FoliageGrowController::RegisterPlant(
	const std::shared_ptr<Model>& model,
	size_t instanceIndex,
	const Vector3& pivot,
	PlantRole role,
	float waveFactor)
{
	if (!model || instanceIndex >= model->instances.size()) {
		return;
	}
	TrackModel(model);

	PlantEntry entry;
	entry.model = model;
	entry.instanceIndex = instanceIndex;
	entry.pivot = pivot;
	entry.role = role;
	entry.waveFactor = Clamp01(waveFactor);
	entries_.push_back(entry);

	auto& inst = model->instances[instanceIndex];
	inst.pivot = pivot;
	inst.useLocalMatrix = true;
	inst.visible = false;
	inst.localMatrixDirty = true;
	isDirty_ = true;
}

void FoliageGrowController::RegisterClusteredModel(
	const std::shared_ptr<Model>& model,
	PlantRole role,
	const Vector3& waveOrigin)
{
	if (!model || model->mergedInstances.empty()) {
		return;
	}
	TrackModel(model);

	float maxDist = 0.0f;
	for (const Vector3& p : model->foliagePivots) {
		const float dx = p.x - waveOrigin.x;
		const float dz = p.z - waveOrigin.z;
		const float d = std::sqrt(dx * dx + dz * dz);
		if (d > maxDist) {
			maxDist = d;
		}
	}

	PlantEntry entry;
	entry.model = model;
	entry.role = role;
	entry.useShaderGrow = true;
	entry.waveOrigin = waveOrigin;
	entry.invMaxDist = (maxDist > 1e-4f) ? (1.0f / maxDist) : 0.0f;
	entries_.push_back(entry);

	model->useMergedDraw = true;
	model->allHidden = (progress_ <= 0.0005f);
	isDirty_ = true;
}

size_t FoliageGrowController::GetRegisteredCount() const {
	size_t total = 0;
	for (const auto& entry : entries_) {
		if (entry.useShaderGrow && entry.model) {
			total += entry.model->foliagePivots.size();
		}
		else {
			++total;
		}
	}
	return total;
}

void FoliageGrowController::SetWaveSpread(float spread) {
	const float clamped = std::clamp(spread, 0.0f, 0.5f);
	if (std::abs(waveSpread_ - clamped) > 1e-6f) {
		waveSpread_ = clamped;
		isDirty_ = true;
	}
}

void FoliageGrowController::SetProgress(float progress) {
	const float clamped = Clamp01(progress);
	if (std::abs(progress_ - clamped) > 1e-6f || std::abs(targetProgress_ - clamped) > 1e-6f) {
		progress_ = clamped;
		targetProgress_ = clamped;
		isDirty_ = true;
	}
	if (isDirty_) {
		ApplyTransforms();
	}
}

void FoliageGrowController::TriggerToggle() {
	targetProgress_ = (targetProgress_ < 0.5f) ? 1.0f : 0.0f;
	isDirty_ = true;
}

void FoliageGrowController::ResetHidden() {
	progress_ = 0.0f;
	targetProgress_ = 0.0f;
	isDirty_ = true;
	ApplyTransforms();
}

void FoliageGrowController::Update(float deltaTime) {
	const float dt = std::clamp(deltaTime, 0.0f, 0.1f);
	if (progress_ != targetProgress_) {
		const float step = dt / std::max(totalDuration_, 0.05f);
		if (progress_ < targetProgress_) {
			progress_ = std::min(progress_ + step, targetProgress_);
		}
		else {
			progress_ = std::max(progress_ - step, targetProgress_);
		}
		isDirty_ = true;
	}
	if (isDirty_) {
		ApplyTransforms();
	}
}

const char* FoliageGrowController::GetActiveDrawMode() const {
	if (progress_ <= 0.0005f) {
		return "Hidden (0 draw calls)";
	}
	if (progress_ >= 0.9995f) {
		return "Merged (static, 1 draw / model)";
	}
	return "Animating (VS pivot, 1 draw / model)";
}

void FoliageGrowController::ApplyTransforms() {
	isDirty_ = false;

	// 1. 収納完了: 描画スキップ（0ドローコール）
	if (progress_ <= 0.0005f) {
		for (auto& model : managedModels_) {
			if (!model) { continue; }
			model->allHidden = true;
			model->useMergedDraw = true;
			if (model->skinningData) {
				model->skinningData->useSkinning = 0u;
			}
		}
		return;
	}

	// 2. 出現完了・静止: シェーダ計算もスキップして1ファイル1ドローコール描画
	if (progress_ >= 0.9995f) {
		const Matrix4x4 id = MakeIdentity4x4();
		for (auto& model : managedModels_) {
			if (!model) { continue; }
			model->allHidden = false;
			if (!model->mergedInstances.empty()) {
				model->useMergedDraw = true;
			}
			else {
				model->useMergedDraw = false;
				for (auto& inst : model->instances) {
					inst.visible = true;
					inst.localMatrix = id;
					inst.localMatrixDirty = true;
				}
			}
			if (model->skinningData) {
				model->skinningData->useSkinning = 0u;
			}
		}
		return;
	}

	// 3. アニメ再生中: 頂点シェーダ方式は mergedInstances のまま 1モデル1ドローコール
	for (auto& model : managedModels_) {
		if (!model) { continue; }
		model->allHidden = false;
		model->useMergedDraw = false;
	}

	for (const auto& entry : entries_) {
		if (!entry.model) { continue; }

		if (entry.useShaderGrow) {
			entry.model->useMergedDraw = true;
			if (auto* sd = entry.model->skinningData) {
				sd->useSkinning = 2u;
				std::memcpy(&sd->padding[0], &progress_, sizeof(float));
				std::memcpy(&sd->padding[1], &waveSpread_, sizeof(float));
				sd->padding[2] = static_cast<uint32_t>(entry.role);
				sd->bones[0].skeletonSpaceMatrix.m[0][0] = entry.waveOrigin.x;
				sd->bones[0].skeletonSpaceMatrix.m[1][1] = entry.waveOrigin.y;
				sd->bones[0].skeletonSpaceMatrix.m[2][2] = entry.waveOrigin.z;
				sd->bones[0].skeletonSpaceMatrix.m[3][3] = entry.invMaxDist;
			}
			continue;
		}

		// 従来の RegisterPlant 経由フォールバック
		if (entry.instanceIndex >= entry.model->instances.size()) {
			continue;
		}
		auto& inst = entry.model->instances[entry.instanceIndex];

		float start = 0.0f;
		float span = 0.45f;
		switch (entry.role) {
		case PlantRole::Trunk:    start = 0.00f; span = 0.45f; break;
		case PlantRole::Bush:     start = 0.14f; span = 0.42f; break;
		case PlantRole::LeafCore: start = 0.28f; span = 0.40f; break;
		case PlantRole::Canopy:   start = 0.36f; span = 0.38f; break;
		case PlantRole::Hanging:  start = 0.48f; span = 0.32f; break;
		}

		start = std::min(start + entry.waveFactor * waveSpread_, 0.90f);
		span = std::max(std::min(span, 1.0f - start), 0.05f);

		const float localT = Clamp01((progress_ - start) / span);
		if (localT <= 0.001f) {
			inst.visible = false;
			continue;
		}

		Vector3 s = { 1.0f, 1.0f, 1.0f };
		switch (entry.role) {
		case PlantRole::Trunk: {
			const float sy = EaseOutBack(localT);
			const float sxz = EaseOutCubic(localT);
			s = { sxz, sy, sxz };
			break;
		}
		case PlantRole::Bush:
		case PlantRole::LeafCore: {
			const float e = EaseOutBack(localT);
			s = { e, e, e };
			break;
		}
		case PlantRole::Canopy: {
			const float sxz = EaseOutBack(localT);
			const float sy = EaseOutCubic(localT);
			s = { sxz, sy, sxz };
			break;
		}
		case PlantRole::Hanging: {
			const float sxz = EaseOutCubic(Clamp01(localT * 1.4f));
			const float sy = EaseOutCubic(localT);
			s = { sxz, sy, sxz };
			break;
		}
		}

		s.x = std::max(s.x, 0.001f);
		s.y = std::max(s.y, 0.001f);
		s.z = std::max(s.z, 0.001f);

		inst.visible = true;
		inst.useLocalMatrix = true;
		inst.localMatrix = MakePivotScaleMatrix(entry.pivot, s);
		inst.localMatrixDirty = true;
	}
}

float FoliageGrowController::Clamp01(float v) {
	return std::clamp(v, 0.0f, 1.0f);
}

float FoliageGrowController::EaseOutCubic(float t) {
	const float u = 1.0f - Clamp01(t);
	return 1.0f - u * u * u;
}

float FoliageGrowController::EaseOutBack(float t) {
	const float c1 = 1.70158f;
	const float c3 = c1 + 1.0f;
	const float x = Clamp01(t) - 1.0f;
	return 1.0f + c3 * x * x * x + c1 * x * x;
}

Matrix4x4 FoliageGrowController::MakePivotScaleMatrix(const Vector3& pivot, const Vector3& scale) {
	Matrix4x4 toOrigin = MakeTranslateMatrix({ -pivot.x, -pivot.y, -pivot.z });
	Matrix4x4 matScale = MakeScaleMatrix(scale);
	Matrix4x4 toBack = MakeTranslateMatrix(pivot);
	return Multiply(Multiply(toOrigin, matScale), toBack);
}