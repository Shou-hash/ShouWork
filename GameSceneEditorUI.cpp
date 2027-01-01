#define NOMINMAX
#include "GameSceneEditorUI.h"
#include "Boss.h"
#include "CinematicDirector.h"
#include "ExtraModelManager.h"
#include "GameCameraController.h"
#include "PalaceStage.h"
#include "Player.h"
#include "SceneLighting.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"
#include <algorithm>
#include <format>

void GameSceneEditorUI::Initialize(const std::string& resourcesDir) {
	contentBrowser_.Initialize(resourcesDir);
}

void GameSceneEditorUI::DrawFileMenu(const EditorContext& ctx) {
#ifdef USE_IMGUI
	if (ImGui::MenuItem("Save Scene", "Ctrl+S") && ctx.onSave) { ctx.onSave(); }
	if (ImGui::MenuItem("Load Scene", "Ctrl+L") && ctx.onLoad) { ctx.onLoad(); }
#else
	(void)ctx;
#endif
}

void GameSceneEditorUI::DrawWindowMenu() {
#ifdef USE_IMGUI
	ImGui::MenuItem("Toolbar", nullptr, &showToolbar_);
	ImGui::MenuItem("Hierarchy", nullptr, &showHierarchy_);
	ImGui::MenuItem("Inspector", nullptr, &showInspector_);
	ImGui::MenuItem("Content Browser", nullptr, &showContentBrowser_);
	if (auto* console = DebugConsole::GetInstance()) {
		ImGui::MenuItem("Console", nullptr, console->GetOpenPtr());
	}
#endif
}

void GameSceneEditorUI::DrawPanels(const EditorContext& ctx) {
#ifdef USE_IMGUI
	DrawToolbarPanel(ctx);
	DrawHierarchyPanel(ctx);
	DrawInspectorPanel(ctx);
	contentBrowser_.Draw(&showContentBrowser_);
	if (auto* console = DebugConsole::GetInstance()) {
		console->Draw();
	}
#else
	(void)ctx;
#endif
}

void GameSceneEditorUI::DrawToolbarPanel(const EditorContext& ctx) {
#ifdef USE_IMGUI
	if (!showToolbar_) { return; }
	if (ImGui::Begin("Toolbar", &showToolbar_)) {
		if (ImGui::Button("Save", ImVec2(60, 24)) && ctx.onSave) { ctx.onSave(); }
		ImGui::SameLine();
		if (ImGui::Button("Load", ImVec2(60, 24)) && ctx.onLoad) { ctx.onLoad(); }
		ImGui::SameLine();
		if (ImGui::Button(ctx.camera.GetModeShortLabel(), ImVec2(145, 24))) {
			ctx.camera.CycleMode(ctx.player.GetFacingYaw());
		}
		ImGui::SameLine();
		if (ImGui::Button(ctx.palace.IsFoliageTargetVisible() ? "Hide Foliage (F)" : "Grow Foliage (F)")) {
			ctx.palace.ToggleFoliage();
		}
		ImGui::SameLine();
		if (ImGui::Button("Focus Palace")) {
			ctx.camera.ResetToPalace(ctx.palace.GetTransform());
		}
		ImGui::SameLine();
		if (ImGui::Button("Reset Layout") && ctx.onResetLayout) {
			ctx.onResetLayout();
		}
		ImGui::SameLine();
		bool paused = Time::IsPaused();
		if (ImGui::Button(paused ? "Resume" : "Pause", ImVec2(68, 24))) {
			Time::SetPaused(!paused);
		}
		ImGui::SameLine();
		float timeScale = Time::GetTimeScale();
		ImGui::SetNextItemWidth(85.0f);
		if (ImGui::SliderFloat("Speed", &timeScale, 0.0f, 3.0f, "%.2fx")) {
			Time::SetTimeScale(timeScale);
		}
		ImGui::SameLine();
		ImGui::Text("FPS: %.1f", Time::GetFPS());
	}
	ImGui::End();
#else
	(void)ctx;
#endif
}

void GameSceneEditorUI::DrawHierarchyPanel(const EditorContext& ctx) {
#ifdef USE_IMGUI
	if (!showHierarchy_) { return; }
	ImGui::Begin("Hierarchy", &showHierarchy_);

	if (ImGui::CollapsingHeader("Main Scene", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Selectable("ForestCanal Palace (Static)", selectedTarget_ == GameInspectorTarget::PalaceStatic)) {
			selectedTarget_ = GameInspectorTarget::PalaceStatic;
			selectedMeshIndex_ = 0;
		}
		if (ImGui::Selectable("Foliage Growth (F Key)", selectedTarget_ == GameInspectorTarget::Foliage)) {
			selectedTarget_ = GameInspectorTarget::Foliage;
		}
		if (ImGui::Selectable("Player_v2 (GLB)", selectedTarget_ == GameInspectorTarget::PlayerV2)) {
			selectedTarget_ = GameInspectorTarget::PlayerV2;
			selectedMeshIndex_ = 0;
		}
		if (ImGui::Selectable("Boss (GLB)", selectedTarget_ == GameInspectorTarget::Boss)) {
			selectedTarget_ = GameInspectorTarget::Boss;
		}
	}

	if (ImGui::CollapsingHeader("Camera / Lights / System", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Selectable("Camera", selectedTarget_ == GameInspectorTarget::Camera)) {
			selectedTarget_ = GameInspectorTarget::Camera;
		}
		if (ImGui::Selectable("Directional Light", selectedTarget_ == GameInspectorTarget::DirectionalLight)) {
			selectedTarget_ = GameInspectorTarget::DirectionalLight;
		}
		if (ImGui::Selectable("Point Light", selectedTarget_ == GameInspectorTarget::PointLight)) {
			selectedTarget_ = GameInspectorTarget::PointLight;
		}
		if (ImGui::Selectable("Spot Light", selectedTarget_ == GameInspectorTarget::SpotLight)) {
			selectedTarget_ = GameInspectorTarget::SpotLight;
		}
		if (ImGui::Selectable("Post Process", selectedTarget_ == GameInspectorTarget::PostProcess)) {
			selectedTarget_ = GameInspectorTarget::PostProcess;
		}
		if (ImGui::Selectable("Audio (Sound)", selectedTarget_ == GameInspectorTarget::Sound)) {
			selectedTarget_ = GameInspectorTarget::Sound;
		}
	}

	if (!ctx.extraModels.IsEmpty() && ImGui::CollapsingHeader("Added Models", ImGuiTreeNodeFlags_DefaultOpen)) {
		for (int i = 0; i < ctx.extraModels.GetCount(); ++i) {
			ImGui::PushID(i);
			const bool isSelected = (selectedTarget_ == GameInspectorTarget::ExtraModel && selectedExtraModelIndex_ == i);
			std::string label = std::format("{} [{}]", ctx.extraModels.GetModel(i)->name, i);
			if (ImGui::Selectable(label.c_str(), isSelected)) {
				selectedTarget_ = GameInspectorTarget::ExtraModel;
				selectedExtraModelIndex_ = i;
				selectedMeshIndex_ = 0;
			}
			if (ImGui::BeginPopupContextItem()) {
				if (ImGui::MenuItem("Delete")) {
					ctx.extraModels.RemoveAt(i);
					if (selectedExtraModelIndex_ == i) {
						selectedTarget_ = GameInspectorTarget::None;
						selectedExtraModelIndex_ = -1;
					}
					else if (selectedExtraModelIndex_ > i) {
						selectedExtraModelIndex_--;
					}
					ImGui::EndPopup();
					ImGui::PopID();
					break;
				}
				ImGui::EndPopup();
			}
			ImGui::PopID();
		}
	}

	ImGui::Separator();
	ImGui::TextDisabled("Drop .obj / .gltf / .glb here to add");
	ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, std::max(40.0f, ImGui::GetContentRegionAvail().y)));
	if (ImGui::BeginDragDropTarget()) {
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM")) {
			std::string droppedPath(static_cast<const char*>(payload->Data));
			int newIndex = ctx.extraModels.AddFromFile(droppedPath);
			if (newIndex >= 0) {
				selectedTarget_ = GameInspectorTarget::ExtraModel;
				selectedExtraModelIndex_ = newIndex;
				selectedMeshIndex_ = 0;
			}
		}
		ImGui::EndDragDropTarget();
	}

	ImGui::End();
#else
	(void)ctx;
#endif
}

void GameSceneEditorUI::DrawInspectorPanel(const EditorContext& ctx) {
#ifdef USE_IMGUI
	if (!showInspector_) { return; }

	ImGui::Begin("Inspector", &showInspector_);

	switch (selectedTarget_) {
	case GameInspectorTarget::None:
		ImGui::TextDisabled("Select an object in Hierarchy.");
		break;

	case GameInspectorTarget::PalaceStatic:
		ctx.palace.DrawStaticInspectorImGui(selectedMeshIndex_);
		break;

	case GameInspectorTarget::Foliage:
		ctx.palace.DrawFoliageInspectorImGui();
		break;

	case GameInspectorTarget::PlayerV2:
		ctx.player.DrawImGui();
		break;

	case GameInspectorTarget::Boss:
		ctx.boss.DrawImGui();
		ctx.director.DrawImGui();
		break;

	case GameInspectorTarget::ExtraModel:
		ctx.extraModels.DrawInspectorImGui(selectedExtraModelIndex_, selectedMeshIndex_);
		break;

	case GameInspectorTarget::Camera:
		ctx.camera.DrawImGui(ctx.palace.GetTransform(), ctx.player.GetFacingYaw());
		break;

	case GameInspectorTarget::DirectionalLight:
		ctx.lighting.DrawDirectionalLightImGui();
		break;

	case GameInspectorTarget::PointLight:
		LightManger::GetInstance()->DrawPointLightImGui();
		break;

	case GameInspectorTarget::SpotLight:
		LightManger::GetInstance()->DrawSpotLightImGui();
		break;

	case GameInspectorTarget::PostProcess:
		PostProcessManager::GetInstance()->DrawImGui();
		break;

	case GameInspectorTarget::Sound:
		ImGui::Text("Audio Control");
		ImGui::Separator();
		if (ImGui::Button("Play Fanfare", ImVec2(140, 32))) {
			if (ctx.sound && ctx.soundData) {
				ctx.sound->SoundPlayWave(*ctx.soundData);
				DebugConsole::LogInfo("Play Fanfare triggered.");
			}
		}
		break;
	}

	ImGui::End();
#else
	(void)ctx;
#endif
}