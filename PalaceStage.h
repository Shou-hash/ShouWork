#pragma once
#include "Engine/Base/Common.h"
#include "FoliageGrowController.h"
#include <memory>
#include <string>
#include <vector>

class PalaceStage {
public:
	void Initialize(const std::string& palaceDir = "Resources/ForestCanal_Palace_v2/");
	void Update(float dt);
	void Draw(
		const Matrix4x4& viewMatrix,
		const Matrix4x4& projectionMatrix,
		const Vector3& cameraPosition);

	std::vector<Vector3> CollectTreeTargets() const;

	void ToggleFoliage() { foliage_.TriggerToggle(); }
	void GrowFoliageIfHidden();
	bool IsFoliageTargetVisible() const { return foliage_.IsTargetVisible(); }

	struct Transform& GetTransform() { return transform_; }
	const struct Transform& GetTransform() const { return transform_; }
	void SetTransform(const struct Transform& t) { transform_ = t; }

	FoliageGrowController& GetFoliage() { return foliage_; }
	const FoliageGrowController& GetFoliage() const { return foliage_; }

	void DrawTransformImGui();
	void DrawStaticInspectorImGui(int& selectedMeshIndex);
	void DrawFoliageInspectorImGui();

private:
	std::shared_ptr<Model> palaceStatic_;
	std::shared_ptr<Model> treeBark_;
	std::shared_ptr<Model> folLeafCore_;
	std::shared_ptr<Model> folCanopy_;
	std::shared_ptr<Model> folHanging_;
	std::shared_ptr<Model> folBushes_;

	struct Transform transform_ = {
		{ 0.05f, 0.05f, 0.05f },
		{ 0.0f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f }
	};

	FoliageGrowController foliage_;
	float waterTime_ = 0.0f;
};