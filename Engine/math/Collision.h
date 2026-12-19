#pragma once
#include "Engine/Base/Common.h"

namespace Collision {

	struct Sphere {
		Vector3 center{ 0.0f, 0.0f, 0.0f };
		float radius = 0.5f;
	};

	struct AABB {
		Vector3 min{ -0.5f, -0.5f, -0.5f };
		Vector3 max{ 0.5f, 0.5f, 0.5f };
	};

	struct Plane {
		Vector3 normal{ 0.0f, 1.0f, 0.0f };
		float distance = 0.0f; // 原点からの符号付き距離 (dot(n, p) = distance)
	};

	struct Ray {
		Vector3 origin{ 0.0f, 0.0f, 0.0f };
		Vector3 direction{ 0.0f, 0.0f, 1.0f }; // 正規化済み推奨
	};

	struct Segment {
		Vector3 origin{ 0.0f, 0.0f, 0.0f };
		Vector3 diff{ 0.0f, 1.0f, 0.0f }; // 終点 = origin + diff
	};

	struct Capsule {
		Vector3 start{ 0.0f, 0.0f, 0.0f };
		Vector3 end{ 0.0f, 1.0f, 0.0f };
		float radius = 0.5f;
	};

	struct RaycastHit {
		bool hit = false;
		float distance = 0.0f;
		Vector3 point{ 0.0f, 0.0f, 0.0f };
		Vector3 normal{ 0.0f, 1.0f, 0.0f };
	};

	// 行列ユーティリティ（4x4逆行列・スクリーン座標から3Dレイ生成）
	bool InvertMatrix4x4(const Matrix4x4& m, Matrix4x4& outInv);
	Ray ScreenToWorldRay(
		float screenX, float screenY,
		float viewportWidth, float viewportHeight,
		const Matrix4x4& viewMatrix, const Matrix4x4& projectionMatrix);

	// 交差判定
	bool IsHit(const Sphere& a, const Sphere& b);
	bool IsHit(const AABB& a, const AABB& b);
	bool IsHit(const Sphere& sphere, const AABB& aabb);
	bool IsHit(const Sphere& sphere, const Plane& plane);
	bool IsHit(const Sphere& sphere, const Capsule& capsule);
	bool IsHit(const Capsule& a, const Capsule& b);

	// レイキャスト
	RaycastHit RaycastPlane(const Ray& ray, const Plane& plane);
	RaycastHit RaycastSphere(const Ray& ray, const Sphere& sphere);
	RaycastHit RaycastAABB(const Ray& ray, const AABB& aabb);

} // namespace Collision