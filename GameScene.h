#pragma once
#include "Engine/Base/BaseScene.h"
#include "ExtraModelManager.h"
#include "GameCameraController.h"
#include "GameSceneEditorUI.h"
#include "PalaceStage.h"
#include "Player.h"
#include "SceneLighting.h"
#include <string>

class GameScene : public BaseScene {
public:
	using BaseScene::BaseScene;

	void Initialize() override;
	void Finalize() override;
	void Update() override;
	void Draw() override;

	// ImGui描画
	void OnDrawFileMenu() override;
	void OnDrawWindowMenu() override;
	void OnDrawEditorPanels() override;

	// セーブ＆ロード処理
	void SaveGameData(const std::string& filePath = "save_data.json");
	void LoadGameData(const std::string& filePath = "save_data.json");

private:
	GameSceneEditorUI::EditorContext BuildEditorContext();
	void HandleSceneShortcuts(bool blockGameKeyboard);
	void UpdateLeafClearing(float dt);

	SceneLighting lighting_;
	GameCameraController cameraController_;
	PalaceStage palace_;
	Player player_;
	ExtraModelManager extraModels_;
	GameSceneEditorUI editorUI_;

	float leafClearRadius_ = 0.0f; // 木の周りの葉を消している半径

	Sound::SoundData soundData_{};
};