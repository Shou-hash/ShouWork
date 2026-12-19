#pragma once
#include "Engine/3d/ModelLoader.h"
#include <memory>
#include <vector>

enum class PlantRole {
	Trunk,     // TREE_Bark: 地面(minY)から上へ伸びる
	Bush,      // FOL_Bushes: 地面(minY)から弾むように出現
	LeafCore,  // FOL_LeafCore: 樹冠の中心から膨らむ
	Canopy,    // FOL_Canopy: 樹冠の中心から広がる
	Hanging,   // FOL_Hanging: 上端(maxY)から下へ垂れる
};

struct PlantEntry {
	std::shared_ptr<Model> model;
	size_t instanceIndex = 0;
	Vector3 pivot = { 0.0f, 0.0f, 0.0f };
	PlantRole role = PlantRole::Trunk;
	float waveFactor = 0.0f;

	// 頂点シェーダ拡縮方式用
	bool useShaderGrow = false;
	Vector3 waveOrigin = { 0.0f, 0.0f, 0.0f };
	float invMaxDist = 0.0f;
};

class FoliageGrowController {
public:
	void Clear();
	void RegisterPlant(
		const std::shared_ptr<Model>& model,
		size_t instanceIndex,
		const Vector3& pivot,
		PlantRole role,
		float waveFactor = 0.0f
	);
	void RegisterClusteredModel(
		const std::shared_ptr<Model>& model,
		PlantRole role,
		const Vector3& waveOrigin
	);

	void SetTotalDuration(float seconds) { totalDuration_ = (seconds > 0.05f) ? seconds : 0.05f; }
	float GetTotalDuration() const { return totalDuration_; }

	void SetWaveSpread(float spread);
	float GetWaveSpread() const { return waveSpread_; }

	void SetProgress(float progress);
	float GetProgress() const { return progress_; }

	void TriggerToggle();
	void ResetHidden();
	void Update(float deltaTime);

	bool IsTargetVisible() const { return targetProgress_ > 0.5f; }
	size_t GetRegisteredCount() const;
	const char* GetActiveDrawMode() const;

private:
	void TrackModel(const std::shared_ptr<Model>& model);
	void ApplyTransforms();
	static float Clamp01(float v);
	static float EaseOutCubic(float t);
	static float EaseOutBack(float t);
	static Matrix4x4 MakePivotScaleMatrix(const Vector3& pivot, const Vector3& scale);

	std::vector<PlantEntry> entries_;
	std::vector<std::shared_ptr<Model>> managedModels_;
	float progress_ = 0.0f;
	float targetProgress_ = 0.0f;
	float totalDuration_ = 2.6f;
	float waveSpread_ = 0.25f;
	bool isDirty_ = true;
};