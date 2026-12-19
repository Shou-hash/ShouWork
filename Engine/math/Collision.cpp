#define NOMINMAX
#include "Engine/Math/Collision.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace Collision {

	namespace {
		float Dot(const Vector3& a, const Vector3& b) {
			return a.x * b.x + a.y * b.y + a.z * b.z;
		}
		Vector3 Add(const Vector3& a, const Vector3& b) {
			return { a.x + b.x, a.y + b.y, a.z + b.z };
		}
		Vector3 Sub(const Vector3& a, const Vector3& b) {
			return { a.x - b.x, a.y - b.y, a.z - b.z };
		}
		Vector3 Scale(const Vector3& v, float s) {
			return { v.x * s, v.y * s, v.z * s };
		}
		float LengthSq(const Vector3& v) {
			return Dot(v, v);
		}
		Vector3 NormalizeSafe(const Vector3& v) {
			float lenSq = LengthSq(v);
			if (lenSq < 1e-12f) { return { 0.0f, 0.0f, 0.0f }; }
			float invLen = 1.0f / std::sqrt(lenSq);
			return Scale(v, invLen);
		}
		Vector3 ClosestPointOnSegment(const Vector3& p, const Vector3& a, const Vector3& b) {
			Vector3 ab = Sub(b, a);
			float abLenSq = LengthSq(ab);
			if (abLenSq < 1e-12f) { return a; }
			float t = std::clamp(Dot(Sub(p, a), ab) / abLenSq, 0.0f, 1.0f);
			return Add(a, Scale(ab, t));
		}
		float SegmentSegmentDistanceSq(const Vector3& p1, const Vector3& q1, const Vector3& p2, const Vector3& q2) {
			Vector3 d1 = Sub(q1, p1);
			Vector3 d2 = Sub(q2, p2);
			Vector3 r = Sub(p1, p2);
			float a = LengthSq(d1);
			float e = LengthSq(d2);
			float f = Dot(d2, r);

			float s = 0.0f;
			float t = 0.0f;
			constexpr float kEps = 1e-8f;

			if (a <= kEps && e <= kEps) {
				return LengthSq(Sub(p1, p2));
			}
			if (a <= kEps) {
				t = std::clamp(f / e, 0.0f, 1.0f);
			}
			else {
				float c = Dot(d1, r);
				if (e <= kEps) {
					s = std::clamp(-c / a, 0.0f, 1.0f);
				}
				else {
					float b = Dot(d1, d2);
					float denom = a * e - b * b;
					if (denom != 0.0f) {
						s = std::clamp((b * f - c * e) / denom, 0.0f, 1.0f);
					}
					t = (b * s + f) / e;
					if (t < 0.0f) {
						t = 0.0f;
						s = std::clamp(-c / a, 0.0f, 1.0f);
					}
					else if (t > 1.0f) {
						t = 1.0f;
						s = std::clamp((b - c) / a, 0.0f, 1.0f);
					}
				}
			}

			Vector3 c1 = Add(p1, Scale(d1, s));
			Vector3 c2 = Add(p2, Scale(d2, t));
			return LengthSq(Sub(c1, c2));
		}
	} // namespace

	bool InvertMatrix4x4(const Matrix4x4& m, Matrix4x4& outInv) {
		float inv[16]{};
		const float* a = &m.m[0][0];
		inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
		inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
		inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
		inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
		inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
		inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
		inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
		inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
		inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
		inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
		inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
		inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
		inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
		inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
		inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
		inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];

		float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
		if (std::abs(det) < 1e-6f) {
			return false;
		}
		float invDet = 1.0f / det;
		float* dst = &outInv.m[0][0];
		for (int i = 0; i < 16; ++i) {
			dst[i] = inv[i] * invDet;
		}
		return true;
	}

	Ray ScreenToWorldRay(
		float screenX, float screenY,
		float viewportWidth, float viewportHeight,
		const Matrix4x4& viewMatrix, const Matrix4x4& projectionMatrix)
	{
		Ray ray{};
		if (viewportWidth <= 0.0f || viewportHeight <= 0.0f) {
			return ray;
		}

		Matrix4x4 vp = Multiply(viewMatrix, projectionMatrix);
		Matrix4x4 invVP{};
		if (!InvertMatrix4x4(vp, invVP)) {
			return ray;
		}

		float ndcX = (screenX / viewportWidth) * 2.0f - 1.0f;
		float ndcY = 1.0f - (screenY / viewportHeight) * 2.0f;

		auto unproject = [&](float nx, float ny, float nz) -> Vector3 {
			float x = nx * invVP.m[0][0] + ny * invVP.m[1][0] + nz * invVP.m[2][0] + invVP.m[3][0];
			float y = nx * invVP.m[0][1] + ny * invVP.m[1][1] + nz * invVP.m[2][1] + invVP.m[3][1];
			float z = nx * invVP.m[0][2] + ny * invVP.m[1][2] + nz * invVP.m[2][2] + invVP.m[3][2];
			float w = nx * invVP.m[0][3] + ny * invVP.m[1][3] + nz * invVP.m[2][3] + invVP.m[3][3];
			if (std::abs(w) > 1e-6f) {
				x /= w; y /= w; z /= w;
			}
			return { x, y, z };
			};

		Vector3 nearPt = unproject(ndcX, ndcY, 0.0f);
		Vector3 farPt = unproject(ndcX, ndcY, 1.0f);
		ray.origin = nearPt;
		ray.direction = NormalizeSafe(Sub(farPt, nearPt));
		return ray;
	}

	bool IsHit(const Sphere& a, const Sphere& b) {
		float r = a.radius + b.radius;
		return LengthSq(Sub(a.center, b.center)) <= r * r;
	}

	bool IsHit(const AABB& a, const AABB& b) {
		return (a.min.x <= b.max.x && a.max.x >= b.min.x) &&
			(a.min.y <= b.max.y && a.max.y >= b.min.y) &&
			(a.min.z <= b.max.z && a.max.z >= b.min.z);
	}

	bool IsHit(const Sphere& sphere, const AABB& aabb) {
		Vector3 closest{
			std::clamp(sphere.center.x, aabb.min.x, aabb.max.x),
			std::clamp(sphere.center.y, aabb.min.y, aabb.max.y),
			std::clamp(sphere.center.z, aabb.min.z, aabb.max.z)
		};
		return LengthSq(Sub(sphere.center, closest)) <= sphere.radius * sphere.radius;
	}

	bool IsHit(const Sphere& sphere, const Plane& plane) {
		Vector3 n = NormalizeSafe(plane.normal);
		float dist = std::abs(Dot(n, sphere.center) - plane.distance);
		return dist <= sphere.radius;
	}

	bool IsHit(const Sphere& sphere, const Capsule& capsule) {
		Vector3 closest = ClosestPointOnSegment(sphere.center, capsule.start, capsule.end);
		float r = sphere.radius + capsule.radius;
		return LengthSq(Sub(sphere.center, closest)) <= r * r;
	}

	bool IsHit(const Capsule& a, const Capsule& b) {
		float distSq = SegmentSegmentDistanceSq(a.start, a.end, b.start, b.end);
		float r = a.radius + b.radius;
		return distSq <= r * r;
	}

	RaycastHit RaycastPlane(const Ray& ray, const Plane& plane) {
		RaycastHit result{};
		Vector3 n = NormalizeSafe(plane.normal);
		Vector3 d = NormalizeSafe(ray.direction);
		float denom = Dot(n, d);
		if (std::abs(denom) < 1e-6f) {
			return result;
		}
		float t = (plane.distance - Dot(n, ray.origin)) / denom;
		if (t < 0.0f) {
			return result;
		}
		result.hit = true;
		result.distance = t;
		result.point = Add(ray.origin, Scale(d, t));
		result.normal = (denom < 0.0f) ? n : Scale(n, -1.0f);
		return result;
	}

	RaycastHit RaycastSphere(const Ray& ray, const Sphere& sphere) {
		RaycastHit result{};
		Vector3 d = NormalizeSafe(ray.direction);
		Vector3 m = Sub(ray.origin, sphere.center);
		float b = Dot(m, d);
		float c = LengthSq(m) - sphere.radius * sphere.radius;
		if (c > 0.0f && b > 0.0f) {
			return result;
		}
		float discr = b * b - c;
		if (discr < 0.0f) {
			return result;
		}
		float t = -b - std::sqrt(discr);
		if (t < 0.0f) {
			t = 0.0f;
		}
		result.hit = true;
		result.distance = t;
		result.point = Add(ray.origin, Scale(d, t));
		result.normal = NormalizeSafe(Sub(result.point, sphere.center));
		return result;
	}

	RaycastHit RaycastAABB(const Ray& ray, const AABB& aabb) {
		RaycastHit result{};
		Vector3 d = NormalizeSafe(ray.direction);
		const float orig[3] = { ray.origin.x, ray.origin.y, ray.origin.z };
		const float dir[3] = { d.x, d.y, d.z };
		const float bMin[3] = { aabb.min.x, aabb.min.y, aabb.min.z };
		const float bMax[3] = { aabb.max.x, aabb.max.y, aabb.max.z };

		float tMin = 0.0f;
		float tMax = std::numeric_limits<float>::max();
		int hitAxis = -1;
		float hitSign = 0.0f;

		for (int i = 0; i < 3; ++i) {
			if (std::abs(dir[i]) < 1e-6f) {
				if (orig[i] < bMin[i] || orig[i] > bMax[i]) {
					return result;
				}
			}
			else {
				float invD = 1.0f / dir[i];
				float t1 = (bMin[i] - orig[i]) * invD;
				float t2 = (bMax[i] - orig[i]) * invD;
				float sign = -1.0f;
				if (t1 > t2) {
					std::swap(t1, t2);
					sign = 1.0f;
				}
				if (t1 > tMin) {
					tMin = t1;
					hitAxis = i;
					hitSign = sign;
				}
				tMax = std::min(tMax, t2);
				if (tMin > tMax) {
					return result;
				}
			}
		}

		result.hit = true;
		result.distance = tMin;
		result.point = Add(ray.origin, Scale(d, tMin));
		if (hitAxis == 0) { result.normal = { hitSign, 0.0f, 0.0f }; }
		else if (hitAxis == 1) { result.normal = { 0.0f, hitSign, 0.0f }; }
		else if (hitAxis == 2) { result.normal = { 0.0f, 0.0f, hitSign }; }
		return result;
	}

} // namespace Collision