#define NOMINMAX
#include "StageCollision.h"
#include "Engine/3d/ModelLoader.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace {
	constexpr float kCellSize = 1.0f;
	constexpr float kFloorNormalY = 0.5f; // これより水平に近い面を床とみなす

	Vector3 Sub(const Vector3& a, const Vector3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	Vector3 AddScaled(const Vector3& a, const Vector3& d, float s) { return { a.x + d.x * s, a.y + d.y * s, a.z + d.z * s }; }
	float Dot3(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	Vector3 Cross3(const Vector3& a, const Vector3& b) {
		return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
	}

	Vector3 TransformPoint(const Vector4& p, const Matrix4x4& m) {
		return {
			p.x * m.m[0][0] + p.y * m.m[1][0] + p.z * m.m[2][0] + m.m[3][0],
			p.x * m.m[0][1] + p.y * m.m[1][1] + p.z * m.m[2][1] + m.m[3][1],
			p.x * m.m[0][2] + p.y * m.m[1][2] + p.z * m.m[2][2] + m.m[3][2]
		};
	}

	void Expand(Vector3& mn, Vector3& mx, const Vector3& p) {
		mn = { std::min(mn.x, p.x), std::min(mn.y, p.y), std::min(mn.z, p.z) };
		mx = { std::max(mx.x, p.x), std::max(mx.y, p.y), std::max(mx.z, p.z) };
	}

	// 三角形上の最近接点
	Vector3 ClosestPoint(const Vector3& p, const Vector3& a, const Vector3& b, const Vector3& c) {
		const Vector3 ab = Sub(b, a), ac = Sub(c, a), ap = Sub(p, a);
		const float d1 = Dot3(ab, ap), d2 = Dot3(ac, ap);
		if (d1 <= 0.0f && d2 <= 0.0f) { return a; }
		const Vector3 bp = Sub(p, b);
		const float d3 = Dot3(ab, bp), d4 = Dot3(ac, bp);
		if (d3 >= 0.0f && d4 <= d3) { return b; }
		const float vc = d1 * d4 - d3 * d2;
		if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) { return AddScaled(a, ab, d1 / (d1 - d3)); }
		const Vector3 cp = Sub(p, c);
		const float d5 = Dot3(ab, cp), d6 = Dot3(ac, cp);
		if (d6 >= 0.0f && d5 <= d6) { return c; }
		const float vb = d5 * d2 - d1 * d6;
		if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) { return AddScaled(a, ac, d2 / (d2 - d6)); }
		const float va = d3 * d6 - d5 * d4;
		if (va <= 0.0f && (d4 - d3) >= 0.0f && (d5 - d6) >= 0.0f) {
			return AddScaled(b, Sub(c, b), (d4 - d3) / ((d4 - d3) + (d5 - d6)));
		}
		const float inv = 1.0f / (va + vb + vc);
		return AddScaled(AddScaled(a, ab, vb * inv), ac, vc * inv);
	}
}

void StageCollision::Build(const std::vector<RenderMeshInstance>& instances, const Matrix4x4& world) {
	triangles_.clear();
	cellStart_.clear();
	cellTriangles_.clear();
	hasWater_ = false;

	constexpr float kBig = std::numeric_limits<float>::max();
	boundsMin_ = { kBig, kBig, kBig };
	boundsMax_ = { -kBig, -kBig, -kBig };
	waterMin_ = boundsMin_;
	waterMax_ = boundsMax_;

	std::vector<VertexData> vertices;
	for (const auto& inst : instances) {
		if (!inst.vertexResource || inst.vertexCount < 3) { continue; }
		// 頂点バッファは書き込み専用メモリで読み出しが遅いため、一括コピーしてから使う
		VertexData* mapped = nullptr;
		if (FAILED(inst.vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&mapped))) || !mapped) { continue; }
		vertices.resize(inst.vertexCount);
		std::memcpy(vertices.data(), mapped, sizeof(VertexData) * inst.vertexCount);
		inst.vertexResource->Unmap(0, nullptr);

		const bool isWater = (inst.materialName.find("Water") != std::string::npos);
		for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
			Triangle t{};
			t.a = TransformPoint(vertices[i].position, world);
			t.b = TransformPoint(vertices[i + 1].position, world);
			t.c = TransformPoint(vertices[i + 2].position, world);
			if (isWater) {
				hasWater_ = true;
				Expand(waterMin_, waterMax_, t.a);
				Expand(waterMin_, waterMax_, t.b);
				Expand(waterMin_, waterMax_, t.c);
				continue;
			}
			const Vector3 n = Cross3(Sub(t.b, t.a), Sub(t.c, t.a));
			const float len = std::sqrt(Dot3(n, n));
			if (len < 1e-9f) { continue; }
			t.normal = { n.x / len, n.y / len, n.z / len };
			Expand(boundsMin_, boundsMax_, t.a);
			Expand(boundsMin_, boundsMax_, t.b);
			Expand(boundsMin_, boundsMax_, t.c);
			triangles_.push_back(t);
		}
	}
	if (triangles_.empty()) { return; }

	cellCountX_ = static_cast<int>((boundsMax_.x - boundsMin_.x) / kCellSize) + 1;
	cellCountZ_ = static_cast<int>((boundsMax_.z - boundsMin_.z) / kCellSize) + 1;

	auto forEachCell = [this](const Triangle& t, auto&& func) {
		const int x0 = CellX(std::min({ t.a.x, t.b.x, t.c.x })), x1 = CellX(std::max({ t.a.x, t.b.x, t.c.x }));
		const int z0 = CellZ(std::min({ t.a.z, t.b.z, t.c.z })), z1 = CellZ(std::max({ t.a.z, t.b.z, t.c.z }));
		for (int z = z0; z <= z1; ++z) {
			for (int x = x0; x <= x1; ++x) { func(static_cast<size_t>(z) * cellCountX_ + x); }
		}
	};

	// 数える → 開始位置を決める → 詰める
	cellStart_.assign(static_cast<size_t>(cellCountX_) * cellCountZ_ + 1, 0);
	for (const Triangle& t : triangles_) { forEachCell(t, [this](size_t c) { ++cellStart_[c + 1]; }); }
	for (size_t i = 1; i < cellStart_.size(); ++i) { cellStart_[i] += cellStart_[i - 1]; }
	cellTriangles_.resize(cellStart_.back());
	std::vector<uint32_t> cursor(cellStart_.begin(), cellStart_.end() - 1);
	for (uint32_t i = 0; i < triangles_.size(); ++i) {
		forEachCell(triangles_[i], [&](size_t c) { cellTriangles_[cursor[c]++] = i; });
	}
}

int StageCollision::CellX(float x) const {
	return std::clamp(static_cast<int>((x - boundsMin_.x) / kCellSize), 0, cellCountX_ - 1);
}

int StageCollision::CellZ(float z) const {
	return std::clamp(static_cast<int>((z - boundsMin_.z) / kCellSize), 0, cellCountZ_ - 1);
}

bool StageCollision::IsWaterArea(float x, float z) const {
	return hasWater_ && x >= waterMin_.x && x <= waterMax_.x && z >= waterMin_.z && z <= waterMax_.z;
}

StageFloor StageCollision::FindFloor(float x, float z, float fromY) const {
	StageFloor floor;
	if (!IsReady()) { return floor; }

	if (IsWaterArea(x, z) && waterMax_.y <= fromY) {
		floor = { true, waterMax_.y, true };
	}
	if (x < boundsMin_.x || x > boundsMax_.x || z < boundsMin_.z || z > boundsMax_.z) { return floor; }

	const size_t cell = static_cast<size_t>(CellZ(z)) * cellCountX_ + CellX(x);
	for (uint32_t i = cellStart_[cell]; i < cellStart_[cell + 1]; ++i) {
		const Triangle& t = triangles_[cellTriangles_[i]];
		if (std::abs(t.normal.y) < kFloorNormalY) { continue; }
		// XZ 平面での内外判定（向きに依らず3辺の符号が揃えば内側）
		const float e0 = (t.b.x - t.a.x) * (z - t.a.z) - (t.b.z - t.a.z) * (x - t.a.x);
		const float e1 = (t.c.x - t.b.x) * (z - t.b.z) - (t.c.z - t.b.z) * (x - t.b.x);
		const float e2 = (t.a.x - t.c.x) * (z - t.c.z) - (t.a.z - t.c.z) * (x - t.c.x);
		const bool inside = (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) || (e0 <= 0.0f && e1 <= 0.0f && e2 <= 0.0f);
		if (!inside) { continue; }
		const float y = t.a.y - (t.normal.x * (x - t.a.x) + t.normal.z * (z - t.a.z)) / t.normal.y;
		if (y <= fromY && (!floor.hit || y > floor.y)) {
			floor = { true, y, false };
		}
	}
	return floor;
}

void StageCollision::PushOutOfWalls(Vector3& feet, float radius, float height, float stepHeight) const {
	// 段差より上の胴体を縦に並べた3つの球で近似する
	const float low = feet.y + stepHeight + radius;
	const float high = std::max(feet.y + height - radius, low);
	const float centers[3] = { low, (low + high) * 0.5f, high };

	for (int iteration = 0; iteration < 4; ++iteration) {
		bool pushed = false;
		const int x0 = CellX(feet.x - radius), x1 = CellX(feet.x + radius);
		const int z0 = CellZ(feet.z - radius), z1 = CellZ(feet.z + radius);
		for (int cz = z0; cz <= z1; ++cz) {
			for (int cx = x0; cx <= x1; ++cx) {
				const size_t cell = static_cast<size_t>(cz) * cellCountX_ + cx;
				for (uint32_t i = cellStart_[cell]; i < cellStart_[cell + 1]; ++i) {
					const Triangle& t = triangles_[cellTriangles_[i]];
					if (std::max({ t.a.y, t.b.y, t.c.y }) < low - radius ||
						std::min({ t.a.y, t.b.y, t.c.y }) > high + radius) {
						continue;
					}
					for (float centerY : centers) {
						const Vector3 center = { feet.x, centerY, feet.z };
						const Vector3 closest = ClosestPoint(center, t.a, t.b, t.c);
						const float dy = center.y - closest.y;
						const float need = radius * radius - dy * dy;
						if (need <= 0.0f) { continue; }
						float dx = center.x - closest.x;
						float dz = center.z - closest.z;
						const float distSq = dx * dx + dz * dz;
						if (distSq >= need) { continue; }
						// 水平方向にだけ押し戻す（上下は床の判定が受け持つ）
						float dist = std::sqrt(distSq);
						if (dist < 1e-4f) {
							const float nLen = std::sqrt(t.normal.x * t.normal.x + t.normal.z * t.normal.z);
							if (nLen < 1e-3f) { continue; }
							dx = t.normal.x / nLen;
							dz = t.normal.z / nLen;
							dist = 0.0f;
						}
						else {
							dx /= dist;
							dz /= dist;
						}
						const float push = std::sqrt(need) - dist + 1e-4f;
						feet.x += dx * push;
						feet.z += dz * push;
						pushed = true;
					}
				}
			}
		}
		if (!pushed) { return; }
	}
}

Vector3 StageCollision::MoveBody(const Vector3& feet, const Vector3& delta, float radius, float height, float stepHeight) const {
	if (!IsReady()) { return AddScaled(feet, delta, 1.0f); }

	// 薄い壁を飛び越えないよう、半径より十分小さい歩幅に分けて動かす
	const int steps = std::max(1, static_cast<int>(std::ceil(std::sqrt(Dot3(delta, delta)) / (radius * 0.45f))));
	const float inv = 1.0f / static_cast<float>(steps);
	Vector3 pos = feet;

	for (int i = 0; i < steps; ++i) {
		const Vector3 before = pos;
		float moveY = delta.y * inv;
		if (moveY > 0.0f) {
			// 天井
			const Vector3 head = { pos.x, pos.y + height * 0.5f, pos.z };
			float t = 0.0f;
			if (Raycast(head, { head.x, pos.y + height + moveY, head.z }, t)) { moveY = 0.0f; }
		}
		pos.y += moveY;

		auto tryMove = [&](float dx, float dz) {
			Vector3 next = { before.x + dx, pos.y, before.z + dz };
			PushOutOfWalls(next, radius, height, stepHeight);
			// 押し戻しで壁の裏側へ抜けた場合と、床の無い場所へ出る場合は動かさない
			const Vector3 chestFrom = { before.x, pos.y + stepHeight + radius, before.z };
			const Vector3 chestTo = { next.x, chestFrom.y, next.z };
			float t = 0.0f;
			if (Raycast(chestFrom, chestTo, t)) { return false; }
			if (!FindFloor(next.x, next.z, next.y + stepHeight).hit) { return false; }
			pos.x = next.x;
			pos.z = next.z;
			return true;
		};
		const float dx = delta.x * inv, dz = delta.z * inv;
		if (!tryMove(dx, dz) && !tryMove(dx, 0.0f)) { tryMove(0.0f, dz); }
	}
	return pos;
}

bool StageCollision::Raycast(const Vector3& from, const Vector3& to, float& outT) const {
	if (!IsReady()) { return false; }
	const Vector3 dir = Sub(to, from);
	float best = 2.0f;

	auto testCell = [&](int cx, int cz) {
		const size_t cell = static_cast<size_t>(cz) * cellCountX_ + cx;
		for (uint32_t i = cellStart_[cell]; i < cellStart_[cell + 1]; ++i) {
			const Triangle& t = triangles_[cellTriangles_[i]];
			const Vector3 e1 = Sub(t.b, t.a), e2 = Sub(t.c, t.a);
			const Vector3 p = Cross3(dir, e2);
			const float det = Dot3(e1, p);
			if (std::abs(det) < 1e-12f) { continue; }
			const float inv = 1.0f / det;
			const Vector3 s = Sub(from, t.a);
			const float u = Dot3(s, p) * inv;
			if (u < 0.0f || u > 1.0f) { continue; }
			const Vector3 q = Cross3(s, e1);
			const float v = Dot3(dir, q) * inv;
			if (v < 0.0f || u + v > 1.0f) { continue; }
			const float hit = Dot3(e2, q) * inv;
			if (hit >= 0.0f && hit <= 1.0f && hit < best) { best = hit; }
		}
	};

	// 線分が通るセルを順にたどる（2D DDA）
	int cx = CellX(from.x), cz = CellZ(from.z);
	const int endX = CellX(to.x), endZ = CellZ(to.z);
	const int stepX = (dir.x > 0.0f) ? 1 : -1, stepZ = (dir.z > 0.0f) ? 1 : -1;
	auto boundaryT = [](float origin, float d, float base, int cell, int step) {
		if (std::abs(d) < 1e-9f) { return std::numeric_limits<float>::max(); }
		return (base + (cell + (step > 0 ? 1 : 0)) * kCellSize - origin) / d;
	};
	float nextX = boundaryT(from.x, dir.x, boundsMin_.x, cx, stepX);
	float nextZ = boundaryT(from.z, dir.z, boundsMin_.z, cz, stepZ);
	const float addX = (std::abs(dir.x) < 1e-9f) ? 0.0f : kCellSize / std::abs(dir.x);
	const float addZ = (std::abs(dir.z) < 1e-9f) ? 0.0f : kCellSize / std::abs(dir.z);
	for (int guard = cellCountX_ + cellCountZ_ + 2; guard > 0; --guard) {
		testCell(cx, cz);
		if ((cx == endX && cz == endZ) || best <= std::min(nextX, nextZ)) { break; }
		if (nextX < nextZ) { cx += stepX; nextX += addX; }
		else { cz += stepZ; nextZ += addZ; }
		if (cx < 0 || cz < 0 || cx >= cellCountX_ || cz >= cellCountZ_) { break; }
	}

	if (best > 1.0f) { return false; }
	outT = best;
	return true;
}
