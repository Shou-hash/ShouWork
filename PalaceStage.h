#pragma once
#include "Engine/Base/Common.h"
#include "FoliageGrowController.h"
#include "StageCollision.h"
#include <cmath>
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

	// 掴まれる木の位置。植物が育っていない間は空を返す
	std::vector<Vector3> CollectTreeTargets() const;

	const StageCollision& GetCollision() const { return collision_; }
	const StageCollision& GetTreeCollision() const { return treeCollision_; }

	// 宮殿の縮尺が既定の何倍か。プレイヤーとボスの判定・距離・速さをこれに合わせる
	static constexpr float kBaseScale = 0.05f;
	float GetSizeRatio() const { return std::abs(transform_.scale.x) / kBaseScale; }
	// 当たり判定を作り直した回数。変わったら、上に乗っている物の位置を合わせ直す
	uint32_t GetPlacementVersion() const { return placementVersion_; }
	// 前回の配置での位置を、今の配置の同じ場所へ移す
	Vector3 CarryToNewPlacement(const Vector3& position) const;
	// 待たずに今の配置で当たり判定を作る（読み込み直後など）
	void RebuildCollision();

	// カメラを遮る物（建物と、育った木の幹・枝）に最初に当たる位置の割合(0〜1)を返す
	bool RaycastCameraObstacle(const Vector3& from, const Vector3& to, float& outT) const;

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
	bool AreTreesGrown() const;
	void InvalidateShadowIfChanged();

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

	StageCollision collision_;
	StageCollision treeCollision_; // 幹と枝（カメラ用）
	struct Transform collisionTransform_{}; // 当たり判定を作ったときの配置
	struct Transform previousTransform_{};
	Matrix4x4 placementChange_ = MakeIdentity4x4(); // 前の配置から今の配置への変換
	uint32_t placementVersion_ = 0;
	std::vector<float> shadowState_; // 影の形を決める値。変わったら影を描き直す
};