#pragma once
#include "Engine/Base/Common.h"
#include <memory>
#include <string>
#include <vector>

class ExtraModelManager {
public:
	void Clear() { models_.clear(); }

	// 対応拡張子(.obj/.gltf/.glb)なら読み込み、追加されたインデックスを返す（失敗時は -1）
	int AddFromFile(const std::string& filePath);
	void RemoveAt(int index);

	void Update(float dt, const Matrix4x4& viewMatrix, const Matrix4x4& projectionMatrix);
	void Draw();
	void DrawInspectorImGui(int modelIndex, int& selectedMeshIndex);

	bool IsEmpty() const { return models_.empty(); }
	int GetCount() const { return static_cast<int>(models_.size()); }
	const std::shared_ptr<Model>& GetModel(int index) const { return models_[index]; }

private:
	std::vector<std::shared_ptr<Model>> models_;
};