#include "Engine/Base/Common.h"
#include "ImGuiManager.h"
#include "Engine/Base/SrvManager.h"

#ifdef USE_IMGUI
#include "externals/DebugTxt/imgui_internal.h"
#endif

void ImGuiManager::Initialize([[maybe_unused]] WinApp* winApp, DirectXCommon* dxCommon, SrvManager* srvManager)
{
	dxCommon_ = dxCommon;
	srvHeap_ = srvManager->GetDescriptorHeap();

#ifdef USE_IMGUI
	ImGui_ImplWin32_EnableDpiAwareness();

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();

	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;

#ifdef IMGUI_HAS_DOCK
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
	// Shiftを押さずにドラッグだけで分割・タブ化できるようにする
	io.ConfigDockingWithShift = false;
#endif

#ifdef IMGUI_HAS_VIEWPORT
	io.ConfigFlags |= ImGuiConfigFlags_ViewportsEnable;
	// 切り出したウィンドウをタスクバーに表示しない（エディタ標準挙動）
	io.ConfigViewportsNoTaskBarIcon = true;
	// メインウィンドウ外に出た瞬間に自動でOS別ウィンドウ化
	io.ConfigViewportsNoAutoMerge = false;
#endif

	// レイアウト保存先（タブ化・分割・OS別ウィンドウ位置を自動保存）
	io.IniFilename = "imgui_editor_layout.ini";

	ImGui::StyleColorsDark();

	// エディタ向けスタイル調整（マルチビューポート時の枠・不透明度を統一）
	ImGuiStyle& style = ImGui::GetStyle();
	style.TabRounding = 4.0f;
	style.FrameRounding = 3.0f;
	style.DockingSeparatorSize = 3.0f;
#ifdef IMGUI_HAS_VIEWPORT
	if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
		style.WindowRounding = 0.0f;
		style.Colors[ImGuiCol_WindowBg].w = 1.0f;
	}
#endif

	// Win32用初期化
	ImGui_ImplWin32_Init(winApp->GetHwnd());

	// DirectX12用初期化（v1.93.1 必須の InitInfo 形式）
	ImGui_ImplDX12_InitInfo initInfo = {};
	initInfo.Device = dxCommon->GetDevice();
	initInfo.CommandQueue = dxCommon->GetCommandQueue();
	initInfo.NumFramesInFlight = static_cast<int>(dxCommon->GetSwapChainResourcesNum());
	initInfo.RTVFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
	initInfo.DSVFormat = DXGI_FORMAT_D24_UNORM_S8_UINT;
	initInfo.SrvDescriptorHeap = srvHeap_;

	allocCtx_.srv = srvManager;
	allocCtx_.map = &allocatedSrvMap_;
	initInfo.UserData = &allocCtx_;

	initInfo.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE* out_cpu_handle, D3D12_GPU_DESCRIPTOR_HANDLE* out_gpu_handle) {
		auto* ctx = static_cast<AllocContext*>(info->UserData);
		uint32_t index = ctx->srv->Allocate();
		*out_cpu_handle = ctx->srv->GetCPUDescriptorHandle(index);
		*out_gpu_handle = ctx->srv->GetGPUDescriptorHandle(index);
		(*ctx->map)[out_gpu_handle->ptr] = index;
		};

	initInfo.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle) {
		auto* ctx = static_cast<AllocContext*>(info->UserData);
		auto it = ctx->map->find(gpu_handle.ptr);
		if (it != ctx->map->end()) {
			ctx->srv->Free(it->second);
			ctx->map->erase(it);
		}
		};

	ImGui_ImplDX12_Init(&initInfo);
#endif
}

void ImGuiManager::Finalize()
{
#ifdef USE_IMGUI
	if (ImGui::GetCurrentContext() != nullptr) {
		ImGui_ImplDX12_Shutdown();
		ImGui_ImplWin32_Shutdown();
		ImGui::DestroyContext();
	}
	allocatedSrvMap_.clear();
#endif
}

void ImGuiManager::Begin()
{
#ifdef USE_IMGUI
	ImGui_ImplDX12_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
#endif
}

void ImGuiManager::End()
{
#ifdef USE_IMGUI
	ImGui::Render();
#endif
}

void ImGuiManager::Draw(bool renderPlatformWindows)
{
#ifdef USE_IMGUI
	ID3D12GraphicsCommandList* commandList = dxCommon_->GetCommandList();

	// メインウィンドウのImGui描画
	ID3D12DescriptorHeap* ppHeaps[] = { srvHeap_ };
	commandList->SetDescriptorHeaps(_countof(ppHeaps), ppHeaps);
	ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), commandList);

	if (renderPlatformWindows) {
		DrawPlatformWindows();
	}
#else
	(void)renderPlatformWindows;
#endif
}

void ImGuiManager::DrawPlatformWindows()
{
#if defined(USE_IMGUI) && defined(IMGUI_HAS_VIEWPORT)
	ImGuiIO& io = ImGui::GetIO();
	if (io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) {
		ImGui::UpdatePlatformWindows();
		ImGui::RenderPlatformWindowsDefault();
	}
#endif
}

void ImGuiManager::SaveLayoutToDisk()
{
#ifdef USE_IMGUI
	const ImGuiIO& io = ImGui::GetIO();
	if (io.IniFilename != nullptr) {
		ImGui::SaveIniSettingsToDisk(io.IniFilename);
	}
#endif
}

void ImGuiManager::BeginUnityDockSpace(bool forceResetLayout)
{
	BeginEditorDockSpace(nullptr, forceResetLayout, EditorLayoutPreset::UnityDefault);
}

void ImGuiManager::BeginEditorDockSpace(
	const std::function<void()>& menuBarCallback,
	bool forceResetLayout,
	EditorLayoutPreset preset)
{
#if defined(USE_IMGUI) && defined(IMGUI_HAS_DOCK)
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::SetNextWindowViewport(viewport->ID);

	ImGuiWindowFlags hostFlags =
		ImGuiWindowFlags_NoTitleBar |
		ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoResize |
		ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoBringToFrontOnFocus |
		ImGuiWindowFlags_NoNavFocus |
		ImGuiWindowFlags_NoDocking;

	if (menuBarCallback) {
		hostFlags |= ImGuiWindowFlags_MenuBar;
	}

	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("EditorDockSpaceHost", nullptr, hostFlags);
	ImGui::PopStyleVar(3);

	if (menuBarCallback && ImGui::BeginMenuBar()) {
		menuBarCallback();
		ImGui::EndMenuBar();
	}

	ImGuiID dockspaceId = ImGui::GetID("EditorMainDockSpace");

	// DockSpace() 呼び出し前にノード有無を確認することで、imgui.ini の保存配置を破壊しない
	bool hasSavedLayout = (ImGui::DockBuilderGetNode(dockspaceId) != nullptr);
	if (forceResetLayout || !hasSavedLayout) {
		ImGui::DockBuilderRemoveNode(dockspaceId);
		ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
		ImGui::DockBuilderSetNodePos(dockspaceId, viewport->WorkPos);
		ImGui::DockBuilderSetNodeSize(dockspaceId, viewport->WorkSize);

		ImGuiID dockMain = dockspaceId;

		if (preset == EditorLayoutPreset::UnityDefault) {
			ImGuiID dockTop = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Up, 0.07f, nullptr, &dockMain);
			ImGuiID dockRight = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.25f, nullptr, &dockMain);
			ImGuiID dockBottom = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down, 0.28f, nullptr, &dockMain);
			ImGuiID dockLeft = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left, 0.22f, nullptr, &dockMain);

			ImGui::DockBuilderDockWindow("Toolbar", dockTop);
			ImGui::DockBuilderDockWindow("Hierarchy", dockLeft);
			ImGui::DockBuilderDockWindow("Inspector", dockRight);
			ImGui::DockBuilderDockWindow("Content Browser", dockBottom);
			ImGui::DockBuilderDockWindow("Console", dockBottom); // 追加
			ImGui::DockBuilderDockWindow("Scene", dockMain);
			ImGui::DockBuilderDockWindow("Dear ImGui Demo", dockMain);
		}
		else if (preset == EditorLayoutPreset::WideEditor) {
			ImGuiID dockTop = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Up, 0.07f, nullptr, &dockMain);
			ImGuiID dockBottom = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Down, 0.25f, nullptr, &dockMain);
			ImGuiID dockRight = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.30f, nullptr, &dockMain);

			ImGui::DockBuilderDockWindow("Toolbar", dockTop);
			ImGui::DockBuilderDockWindow("Scene", dockMain);
			ImGui::DockBuilderDockWindow("Inspector", dockRight);
			ImGui::DockBuilderDockWindow("Hierarchy", dockRight);
			ImGui::DockBuilderDockWindow("Content Browser", dockBottom);
			ImGui::DockBuilderDockWindow("Console", dockBottom); // 追加
			ImGui::DockBuilderDockWindow("Dear ImGui Demo", dockBottom);
		}
		else { // FocusScene
			ImGuiID dockRight = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.26f, nullptr, &dockMain);
			ImGui::DockBuilderDockWindow("Scene", dockMain);
			ImGui::DockBuilderDockWindow("Toolbar", dockRight);
			ImGui::DockBuilderDockWindow("Hierarchy", dockRight);
			ImGui::DockBuilderDockWindow("Inspector", dockRight);
			ImGui::DockBuilderDockWindow("Content Browser", dockRight);
			ImGui::DockBuilderDockWindow("Console", dockRight); // 追加
			ImGui::DockBuilderDockWindow("Dear ImGui Demo", dockRight);
		}

		ImGui::DockBuilderFinish(dockspaceId);
	}

	ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_None);
	ImGui::End();
#else
	(void)menuBarCallback;
	(void)forceResetLayout;
	(void)preset;
#endif
}