#pragma once
#include "Engine/Base/Common.h"
#include "Engine/2d/ContentBrowserPanel.h"
#include <functional>
#include <string>

class PalaceStage;
class Player;
class Boss;
class CinematicDirector;
class GameCameraController;
class SceneLighting;
class ExtraModelManager;

enum class GameInspectorTarget {
	None,
	PalaceStatic,
	Foliage,
	PlayerV2,
	Boss,
	ExtraModel,
	Camera,
	DirectionalLight,
	PointLight,
	SpotLight,
	PostProcess,
	Sound
};

class GameSceneEditorUI {
public:
	struct EditorContext {
		PalaceStage& palace;
		Player& player;
		Boss& boss;
		CinematicDirector& director;
		GameCameraController& camera;
		SceneLighting& lighting;
		ExtraModelManager& extraModels;
		Sound* sound = nullptr;
		const Sound::SoundData* soundData = nullptr;
		std::function<void()> onSave;
		std::function<void()> onLoad;
		std::function<void()> onResetLayout;
	};

	void Initialize(const std::string& resourcesDir = "Resources");
	void DrawFileMenu(const EditorContext& ctx);
	void DrawWindowMenu();
	void DrawPanels(const EditorContext& ctx);

private:
	void DrawToolbarPanel(const EditorContext& ctx);
	void DrawHierarchyPanel(const EditorContext& ctx);
	void DrawInspectorPanel(const EditorContext& ctx);

	ContentBrowserPanel contentBrowser_;

	GameInspectorTarget selectedTarget_ = GameInspectorTarget::Foliage;
	int selectedExtraModelIndex_ = -1;
	int selectedMeshIndex_ = 0;

	bool showToolbar_ = true;
	bool showHierarchy_ = true;
	bool showInspector_ = true;
	bool showContentBrowser_ = true;
};