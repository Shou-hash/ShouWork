#pragma once
#include "Engine/Base/Common.h"
#include "Engine/Base/SrvManager.h"
#include "Engine/2d/ImGuiManager.h"
#include <functional>

class Input;
class DirectInput;
class Sound;

// シーンが使うエンジン層の機能(Frameworkが所有するものを借りる)
struct SceneContext {
	WinApp* winApp = nullptr;
	DirectXCommon* dxCommon = nullptr;
	SrvManager* srvManager = nullptr;
	IDxcUtils* dxcUtils = nullptr;
	IDxcCompiler3* dxcCompiler = nullptr;
	IDxcIncludeHandler* dxcIncludeHandler = nullptr;
	ID3D12RootSignature* rootSignature = nullptr;
	Input* input = nullptr;
	DirectInput* gamePad = nullptr;
	Sound* sound = nullptr;
};

// 全シーン共通の Scene ビューポート状態（マウス座標変換・ロード演出描画に利用）
struct SceneViewportState {
	bool isHovered = false;
	bool isFocused = false;
	float imageMin[2] = { 0.0f, 0.0f };
	float imageSize[2] = { 1280.0f, 720.0f };
};

using ViewportOverlayCallback = std::function<void(const SceneViewportState&)>;

// シーン基底クラス(エンジン層)。具体的なシーン(アプリ層)はこれを継承する
class BaseScene {
public:
	explicit BaseScene(const SceneContext& context) : ctx_(context) {}
	virtual ~BaseScene() = default;

	// 初期化・終了・更新・描画
	virtual void Initialize() = 0;
	virtual void Finalize() = 0;
	virtual void Update() = 0;
	virtual void Draw() = 0;

	// --- 段階的ロード（進捗バー付きロード）用フック ---
	// 重いシーンで分割ロードしたい場合のみ true を返し、UpdateLoadStep をオーバーライドする
	virtual bool UsesSteppedLoad() const { return false; }
	// 1フレーム分のロードを進め、完了したら true を返す（outProgress は 0.0f ~ 1.0f）
	virtual bool UpdateLoadStep(float& outProgress) {
		Initialize();
		outProgress = 1.0f;
		return true;
	}

	// --- 全シーン共通エディタ基盤の拡張フック（必要なシーンだけオーバーライド） ---
	virtual void OnDrawFileMenu() {}       // File メニュー内の項目
	virtual void OnDrawWindowMenu() {}     // Window メニュー内のパネル開閉項目
	virtual void OnDrawEditorPanels() {}   // 各シーン固有のドッキング可能パネル群

	// GPU完了待機（シーン切り替え時の安全なリソース解放用）
	void WaitForGPU() {
		if (ctx_.dxCommon) {
			ctx_.dxCommon->WaitForGPU();
		}
	}

	// 毎フレーム SceneManager から呼ばれる共通 DockSpace ＋ Scene ビューポート描画
	void BeginEditorFrame(const ViewportOverlayCallback& overlayDrawer = nullptr) {
		DrawEditorFrameInternal(
			ctx_,
			sceneViewport_,
			[this]() { OnDrawFileMenu(); },
			[this]() { OnDrawWindowMenu(); },
			overlayDrawer
		);
	}

	// Loading 中（旧シーン解放済み・新シーン未完了）でも DockSpace と Scene 枠を維持する
	static void DrawLoadingEditorFrame(const SceneContext& ctx, const ViewportOverlayCallback& overlayDrawer = nullptr) {
		SceneViewportState tempViewport{};
		DrawEditorFrameInternal(ctx, tempViewport, nullptr, nullptr, overlayDrawer);
	}

protected:
	// ImGui で文字入力中・ドラッグ操作中・ポップアップ表示中か判定
	bool IsGameKeyboardBlocked() const {
#ifdef USE_IMGUI
		const ImGuiIO& io = ImGui::GetIO();
		return io.WantTextInput ||
			ImGui::IsAnyItemActive() ||
			ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
#else
		return false;
#endif
	}

	static void DrawEditorFrameInternal(
		const SceneContext& ctx,
		SceneViewportState& viewport,
		const std::function<void()>& fileMenuDrawer,
		const std::function<void()>& windowMenuDrawer,
		const ViewportOverlayCallback& overlayDrawer
	) {
#ifdef USE_IMGUI
		ImGuiManager::BeginEditorDockSpace(
			[&]() {
				if (ImGui::BeginMenu("File")) {
					if (fileMenuDrawer) { fileMenuDrawer(); }
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("Window")) {
					ImGui::MenuItem("Scene", nullptr, &showSceneViewport_);
					if (windowMenuDrawer) { windowMenuDrawer(); }
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("Layout")) {
					if (ImGui::MenuItem("Unity Default")) {
						layoutPreset_ = EditorLayoutPreset::UnityDefault;
						resetDockLayout_ = true;
					}
					if (ImGui::MenuItem("Wide Editor")) {
						layoutPreset_ = EditorLayoutPreset::WideEditor;
						resetDockLayout_ = true;
					}
					if (ImGui::MenuItem("Focus Scene")) {
						layoutPreset_ = EditorLayoutPreset::FocusScene;
						resetDockLayout_ = true;
					}
					ImGui::Separator();
					if (ImGui::MenuItem("Save Layout")) {
						ImGuiManager::SaveLayoutToDisk();
					}
					ImGui::EndMenu();
				}
				if (ImGui::BeginMenu("Tools")) {
					ImGui::MenuItem("ImGui Demo Window", nullptr, &showDemoWindow_);
					ImGui::EndMenu();
				}
			},
			resetDockLayout_,
			layoutPreset_
		);
		resetDockLayout_ = false;

		DrawCommonSceneViewportPanel(ctx, viewport, overlayDrawer);

		if (showDemoWindow_) {
			ImGui::ShowDemoWindow(&showDemoWindow_);
		}
#else
		(void)ctx;
		(void)viewport;
		(void)fileMenuDrawer;
		(void)windowMenuDrawer;
		(void)overlayDrawer;
#endif
	}

	// 全シーン共通の Scene ビューポートウィンドウ（タブ化・分割・OSウィンドウ外出し対応）
	static void DrawCommonSceneViewportPanel(
		const SceneContext& ctx,
		SceneViewportState& viewport,
		const ViewportOverlayCallback& overlayDrawer
	) {
#ifdef USE_IMGUI
		if (!showSceneViewport_) {
			viewport.isHovered = false;
			viewport.isFocused = false;
			return;
		}

		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		bool open = ImGui::Begin("Scene", &showSceneViewport_,
			ImGuiWindowFlags_NoScrollbar |
			ImGuiWindowFlags_NoScrollWithMouse |
			ImGuiWindowFlags_NoNavInputs);
		ImGui::PopStyleVar();

		if (open) {
			viewport.isHovered = ImGui::IsWindowHovered();
			viewport.isFocused = ImGui::IsWindowFocused();

			ImVec2 avail = ImGui::GetContentRegionAvail();
			if (avail.x > 1.0f && avail.y > 1.0f && ctx.dxCommon) {
				const float targetAspect =
					static_cast<float>(WinApp::kWindowWidth) /
					static_cast<float>(WinApp::kWindowHeight);
				float drawW = avail.x;
				float drawH = drawW / targetAspect;
				if (drawH > avail.y) {
					drawH = avail.y;
					drawW = drawH * targetAspect;
				}

				// パネル中央にレターボックス配置
				float offsetX = (avail.x - drawW) * 0.5f;
				float offsetY = (avail.y - drawH) * 0.5f;
				ImVec2 cursor = ImGui::GetCursorPos();
				ImGui::SetCursorPos(ImVec2(cursor.x + offsetX, cursor.y + offsetY));

				// スクリーン座標を保存（独立OSウィンドウ切り出し時も含めマウス座標変換・ロード演出に対応）
				ImVec2 screenPos = ImGui::GetCursorScreenPos();
				viewport.imageMin[0] = screenPos.x;
				viewport.imageMin[1] = screenPos.y;
				viewport.imageSize[0] = drawW;
				viewport.imageSize[1] = drawH;

				D3D12_GPU_DESCRIPTOR_HANDLE sceneHandle = ctx.dxCommon->GetSceneSrvHandle();
				if (sceneHandle.ptr != 0) {
					ImGui::Image(static_cast<ImTextureID>(sceneHandle.ptr), ImVec2(drawW, drawH));
				}

				// ロード演出オーバーレイを Scene ビューポート上に重ねて描画
				if (overlayDrawer) {
					overlayDrawer(viewport);
				}
			}
		}
		else {
			viewport.isHovered = false;
			viewport.isFocused = false;
		}

		ImGui::End();
#else
		(void)ctx;
		(void)viewport;
		(void)overlayDrawer;
#endif
	}

protected:
	SceneContext ctx_;
	SceneViewportState sceneViewport_{};

	// シーンを跨いで維持するエディタ共通状態
	inline static bool showSceneViewport_ = true;
	inline static bool showDemoWindow_ = false;
	inline static bool resetDockLayout_ = false;
	inline static EditorLayoutPreset layoutPreset_ = EditorLayoutPreset::UnityDefault;
};