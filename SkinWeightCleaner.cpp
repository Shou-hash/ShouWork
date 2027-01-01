#define NOMINMAX
#include "SkinWeightCleaner.h"
#include "Engine/3d/ModelLoader.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <unordered_map>

namespace {
	constexpr float kMixedWeight = 0.005f;     // これ以上両方の重みを持つ部品を直す
	constexpr size_t kBodyIslandTriangles = 400; // これより大きい部品を体の表面とみなす（毛束は60面ほど）

	constexpr float kClearSideRatio = 3.0f;    // 毛束の重みが片側にこれだけ偏っていれば、その側の毛とみなす
	constexpr float kClearBodyRatio = 10.0f;   // 体の表面は関節の境目を残したいため、より厳しく見る

	enum Group : uint8_t { kOther, kGroupA, kGroupB };

	struct Island {
		float weight[3] = { 0.0f, 0.0f, 0.0f };
		Vector3 center = { 0.0f, 0.0f, 0.0f };
		size_t triangleCount = 0;

		bool IsBody() const { return triangleCount >= kBodyIslandTriangles; }
		bool IsMixed() const {
			const float limit = kMixedWeight * static_cast<float>(triangleCount * 3);
			return weight[kGroupA] > limit && weight[kGroupB] > limit;
		}
	};

	// 位置が同じ頂点に同じ番号を付ける
	std::vector<uint32_t> WeldByPosition(const std::vector<VertexData>& vertices) {
		struct Key {
			int32_t x, y, z;
			bool operator==(const Key& other) const { return x == other.x && y == other.y && z == other.z; }
		};
		struct Hash {
			size_t operator()(const Key& k) const {
				return static_cast<size_t>(k.x) * 73856093u ^ static_cast<size_t>(k.y) * 19349663u ^ static_cast<size_t>(k.z) * 83492791u;
			}
		};
		std::unordered_map<Key, uint32_t, Hash> ids;
		ids.reserve(vertices.size() / 4);
		std::vector<uint32_t> welded(vertices.size());
		for (size_t i = 0; i < vertices.size(); ++i) {
			const Vector4& p = vertices[i].position;
			const Key key = {
				static_cast<int32_t>(std::lround(p.x * 1000.0f)),
				static_cast<int32_t>(std::lround(p.y * 1000.0f)),
				static_cast<int32_t>(std::lround(p.z * 1000.0f)) };
			welded[i] = ids.try_emplace(key, static_cast<uint32_t>(ids.size())).first->second;
		}
		return welded;
	}

	uint32_t FindRoot(std::vector<uint32_t>& parents, uint32_t i) {
		while (parents[i] != i) {
			parents[i] = parents[parents[i]];
			i = parents[i];
		}
		return i;
	}

	void CopyWeights(VertexData& destination, const VertexData& source) {
		std::memcpy(destination.boneIndices, source.boneIndices, sizeof(source.boneIndices));
		std::memcpy(destination.boneWeights, source.boneWeights, sizeof(source.boneWeights));
	}

	// removed の側の重みを消して、残りの合計を 1 に戻す。全て消える場合は false
	bool RemoveGroup(VertexData& vertex, const std::vector<Group>& jointGroups, Group removed) {
		float total = 0.0f;
		for (int k = 0; k < 4; ++k) {
			if (jointGroups[vertex.boneIndices[k]] == removed) { vertex.boneWeights[k] = 0.0f; }
			total += vertex.boneWeights[k];
		}
		if (total < 1e-3f) { return false; }
		for (float& weight : vertex.boneWeights) { weight /= total; }
		return true;
	}

	size_t SeparateMesh(RenderMeshInstance& mesh, const std::vector<Group>& jointGroups) {
		VertexData* mapped = nullptr;
		if (!mesh.vertexResource || FAILED(mesh.vertexResource->Map(0, nullptr, reinterpret_cast<void**>(&mapped)))) { return 0; }
		// アップロード用メモリは読み出しが遅いため、まとめて写してから調べる
		std::vector<VertexData> vertices(mapped, mapped + mesh.vertexCount);

		// つながっている三角形を1つの部品としてまとめる
		const std::vector<uint32_t> welded = WeldByPosition(vertices);
		std::vector<uint32_t> parents(vertices.size());
		for (uint32_t i = 0; i < parents.size(); ++i) { parents[i] = i; }
		for (size_t i = 0; i + 2 < vertices.size(); i += 3) {
			const uint32_t root = FindRoot(parents, welded[i]);
			parents[FindRoot(parents, welded[i + 1])] = root;
			parents[FindRoot(parents, welded[i + 2])] = root;
		}
		std::vector<Island> islands(vertices.size());
		std::vector<uint32_t> islandOf(vertices.size());
		for (size_t i = 0; i < vertices.size(); ++i) {
			islandOf[i] = FindRoot(parents, welded[i]);
			Island& island = islands[islandOf[i]];
			for (int k = 0; k < 4; ++k) { island.weight[jointGroups[vertices[i].boneIndices[k]]] += vertices[i].boneWeights[k]; }
			island.center.x += vertices[i].position.x;
			island.center.y += vertices[i].position.y;
			island.center.z += vertices[i].position.z;
			if (i % 3 == 0) { ++island.triangleCount; }
		}

		// 小さな部品（毛束）ごとに、動きの手本にする頂点を探す。
		// ほとんどが片側に付いている毛束は自分の中で最もその側に付いた頂点、
		// どちらとも言えない毛束は付け根に一番近い体の頂点を手本にする
		struct Tuft { Vector3 center; float nearest; size_t modelVertex; Group side; };
		std::unordered_map<uint32_t, Tuft> tufts;
		for (uint32_t i = 0; i < islands.size(); ++i) {
			const Island& island = islands[i];
			if (island.triangleCount == 0 || island.IsBody() || !island.IsMixed()) { continue; }
			const float inverse = 1.0f / static_cast<float>(island.triangleCount * 3);
			const float a = island.weight[kGroupA], b = island.weight[kGroupB];
			const Group side = (a > b * kClearSideRatio) ? kGroupA : (b > a * kClearSideRatio) ? kGroupB : kOther;
			tufts[i] = { { island.center.x * inverse, island.center.y * inverse, island.center.z * inverse }, std::numeric_limits<float>::max(), 0, side };
		}
		for (size_t i = 0; i < vertices.size(); ++i) {
			const auto found = tufts.find(islandOf[i]);
			if (found == tufts.end() || found->second.side == kOther) { continue; }
			float weight = 0.0f;
			for (int k = 0; k < 4; ++k) {
				if (jointGroups[vertices[i].boneIndices[k]] == found->second.side) { weight += vertices[i].boneWeights[k]; }
			}
			if (1.0f - weight < found->second.nearest) {
				found->second.nearest = 1.0f - weight;
				found->second.modelVertex = i;
			}
		}
		for (size_t i = 0; i < vertices.size(); i += 3) {
			if (!islands[islandOf[i]].IsBody()) { continue; }
			const Vector4& p = vertices[i].position;
			for (auto& [id, tuft] : tufts) {
				if (tuft.side != kOther) { continue; }
				const float dx = p.x - tuft.center.x, dy = p.y - tuft.center.y, dz = p.z - tuft.center.z;
				const float distance = dx * dx + dy * dy + dz * dz;
				if (distance < tuft.nearest) {
					tuft.nearest = distance;
					tuft.modelVertex = i;
				}
			}
		}

		// 腕（や脚）に少しだけ混ざった、反対側の重みを消す
		auto cleanVertex = [&](size_t i) {
			const Island& island = islands[islandOf[i]];
			const float a = island.weight[kGroupA], b = island.weight[kGroupB];
			const float ratio = island.IsBody() ? kClearBodyRatio : kClearSideRatio;
			VertexData vertex = vertices[i];
			if (a > b * ratio) { RemoveGroup(vertex, jointGroups, kGroupB); }
			else if (b > a * ratio) { RemoveGroup(vertex, jointGroups, kGroupA); }
			return vertex;
			};
		size_t fixedCount = 0;
		for (size_t i = 0; i < vertices.size(); ++i) {
			const auto tuft = tufts.find(islandOf[i]);
			if (tuft == tufts.end() && !islands[islandOf[i]].IsBody()) { continue; }
			// 毛束は全体を付け根と同じように動かす
			const VertexData fixed = cleanVertex(tuft != tufts.end() ? tuft->second.modelVertex : i);
			if (std::memcmp(fixed.boneWeights, vertices[i].boneWeights, sizeof(fixed.boneWeights)) == 0
				&& std::memcmp(fixed.boneIndices, vertices[i].boneIndices, sizeof(fixed.boneIndices)) == 0) { continue; }
			CopyWeights(mapped[i], fixed);
			++fixedCount;
		}
		mesh.vertexResource->Unmap(0, nullptr);
		return fixedCount;
	}
}

size_t SkinWeightCleaner::Separate(Model& model, const std::vector<std::string>& groupA, const std::vector<std::string>& groupB) {
	auto startsWithAny = [](const std::string& name, const std::vector<std::string>& prefixes) {
		return std::any_of(prefixes.begin(), prefixes.end(), [&name](const std::string& prefix) { return name.starts_with(prefix); });
		};
	std::vector<Group> jointGroups(kMaxBones, kOther);
	for (const Joint& joint : model.skeleton.joints) {
		if (joint.index < 0 || static_cast<size_t>(joint.index) >= jointGroups.size()) { continue; }
		if (startsWithAny(joint.name, groupA)) { jointGroups[joint.index] = kGroupA; }
		else if (startsWithAny(joint.name, groupB)) { jointGroups[joint.index] = kGroupB; }
	}
	size_t fixedCount = 0;
	for (auto& mesh : model.instances) { fixedCount += SeparateMesh(mesh, jointGroups); }
	return fixedCount;
}
