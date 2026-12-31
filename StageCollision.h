#pragma once
#include "Engine/Base/Common.h"
#include <cstdint>
#include <vector>

struct RenderMeshInstance;

// 真下の床の情報
struct StageFloor {
	bool hit = false;
	float y = 0.0f;
	bool isWater = false;
};

// 建物や木のモデルの三角形を XZ 格子に分けて持ち、床の高さ・壁の押し戻し・レイ判定を行う
class StageCollision {
public:
	// M_Water は歩ける水面として、それ以外は壁・床として登録する
	void Build(const std::vector<RenderMeshInstance>& instances, const Matrix4x4& world);
	bool IsReady() const { return !triangles_.empty(); }

	// (x, z) の真下で fromY 以下にある一番高い床（水面を含む）
	StageFloor FindFloor(float x, float z, float fromY) const;

	// 足元位置 feet を delta だけ動かす。壁に沿って滑り、床の無い場所（ステージの外）へは出ない
	// stepHeight より低い段差は壁とみなさない
	Vector3 MoveBody(const Vector3& feet, const Vector3& delta, float radius, float height, float stepHeight) const;

	// from → to の間で最初に当たる位置の割合(0〜1)を返す
	bool Raycast(const Vector3& from, const Vector3& to, float& outT) const;

private:
	struct Triangle {
		Vector3 a, b, c;
		Vector3 normal;
	};

	int CellX(float x) const;
	int CellZ(float z) const;
	bool IsWaterArea(float x, float z) const;
	void PushOutOfWalls(Vector3& feet, float radius, float height, float stepHeight) const;

	std::vector<Triangle> triangles_;
	std::vector<uint32_t> cellStart_;     // 各セルの cellTriangles_ 内の開始位置（末尾に番兵）
	std::vector<uint32_t> cellTriangles_;
	int cellCountX_ = 0;
	int cellCountZ_ = 0;
	Vector3 boundsMin_ = { 0.0f, 0.0f, 0.0f };
	Vector3 boundsMax_ = { 0.0f, 0.0f, 0.0f };

	bool hasWater_ = false;
	Vector3 waterMin_ = { 0.0f, 0.0f, 0.0f };
	Vector3 waterMax_ = { 0.0f, 0.0f, 0.0f };
};
