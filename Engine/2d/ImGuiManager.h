#pragma once

#ifdef USE_IMGUI
#include "externals/DebugTxt/imgui.h"
#include "externals/DebugTxt/imgui_impl_dx12.h"
#include "externals/DebugTxt/imgui_impl_win32.h"
#endif

#include <d3d12.h>
#include <cstdint>
#include <functional>
#include <unordered_map>

class WinApp;
class DirectXCommon;
class SrvManager;

// エディタ用ドッキングレイアウトのプリセット
enum class EditorLayoutPreset {
	UnityDefault, // 上Toolbar / 左Hierarchy / 中央Scene / 右Inspector / 下ContentBrowser
	WideEditor,   // 左Scene大 / 右上Hierarchy+Inspectorタブ / 下ContentBrowser
	FocusScene    // 中央Scene最大化 / 右に各パネルをタブ集約
};

// ImGuiの管理（v1.93.1-docking: タブ化 / 分割結合 / OS別ウィンドウ化対応）
class ImGuiManager {
public:
	ImGuiManager() = default;
	~ImGuiManager() = default;
	ImGuiManager(const ImGuiManager&) = delete;
	ImGuiManager& operator=(const ImGuiManager&) = delete;
	ImGuiManager(ImGuiManager&&) = delete;
	ImGuiManager& operator=(ImGuiManager&&) = delete;

	void Initialize(WinApp* winApp, DirectXCommon* dxCommon, SrvManager* srvManager);
	void Finalize();
	void Begin();
	void End();

	/// <summary>
	/// メインウィンドウのImGui描画を記録する
	/// ※DirectX12でSceneテクスチャを別OSウィンドウへ安全に表示するため、
	///   main側で PostDraw() 後に DrawPlatformWindows() を呼ぶ構成にしたら
	///   renderPlatformWindows = false で呼び出すこと
	/// </summary>
	void Draw(bool renderPlatformWindows = true);

	/// <summary>
	/// メインウィンドウ外へ切り離された独立OSウィンドウ群の更新・描画
	/// （メインのCommandList実行後に呼び出すのが最も安全）
	/// </summary>
	void DrawPlatformWindows();

	/// <summary>
	/// 現在のレイアウトを手動で .ini へ保存
	/// </summary>
	static void SaveLayoutToDisk();

	/// <summary>
	/// 従来の呼び出し互換（UnityDefaultで構築）
	/// </summary>
	static void BeginUnityDockSpace(bool forceResetLayout = false);

	/// <summary>
	/// メニューバー統合型ドッキング空間（初回のみ自動分割し、以後はimgui.iniを保持）
	/// </summary>
	static void BeginEditorDockSpace(
		const std::function<void()>& menuBarCallback = nullptr,
		bool forceResetLayout = false,
		EditorLayoutPreset preset = EditorLayoutPreset::UnityDefault
	);

private:
	struct AllocContext {
		SrvManager* srv = nullptr;
		std::unordered_map<uint64_t, uint32_t>* map = nullptr;
	};

	DirectXCommon* dxCommon_ = nullptr;
	ID3D12DescriptorHeap* srvHeap_ = nullptr;
	std::unordered_map<uint64_t, uint32_t> allocatedSrvMap_;
	AllocContext allocCtx_{};
};