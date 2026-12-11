#pragma once
#include <d3d12.h>
#include <filesystem>
#include <string>
#include <vector>

#ifdef USE_IMGUI
#include "externals/DebugTxt/imgui.h"
#endif

class ContentBrowserPanel {
public:
	void Initialize(const std::filesystem::path& rootDirectory = "Resources");
	void Draw(bool* pOpen = nullptr);
	void Refresh();

private:
	struct EntryCache {
		std::filesystem::path path;
		std::string filename;
		std::string genericPath;
		bool isDirectory = false;
		D3D12_GPU_DESCRIPTOR_HANDLE icon{};
	};

	void RebuildDirectoryCache();

	std::filesystem::path rootDirectory_;
	std::filesystem::path currentDirectory_;
	std::vector<EntryCache> entries_;
	bool cacheDirty_ = true;

	D3D12_GPU_DESCRIPTOR_HANDLE directoryIcon_{};
	D3D12_GPU_DESCRIPTOR_HANDLE fileIcon_{};

	float padding_ = 16.0f;
	float thumbnailSize_ = 96.0f;
#ifdef USE_IMGUI
	ImGuiTextFilter searchFilter_;
#endif
};