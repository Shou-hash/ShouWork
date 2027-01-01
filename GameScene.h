#pragma once
#include "Engine/Base/BaseScene.h"
#include "Boss.h"
#include "CinematicDirector.h"
#include "ExtraModelManager.h"
#include "GameCameraController.h"
#include "GameSceneEditorUI.h"
#include "PalaceStage.h"
#include "Player.h"
#include "PlayerSkillEffects.h"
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
	void FollowPalacePlacement();   // 宮殿の大きさや位置に合わせて、判定とプレイヤーの位置を直す
	void UpdateScreenEffect();      // 照準・黒帯・速度線の値をまとめて渡す

	SceneLighting lighting_;
	GameCameraController cameraController_;
	PalaceStage palace_;
	Player player_;
	Boss boss_;
	CinematicDirector director_;
	PlayerSkillEffects skillEffects_;
	ExtraModelManager extraModels_;
	GameSceneEditorUI editorUI_;

	float leafClearRadius_ = 0.0f; // 木の周りの葉を消している半径
	uint32_t placementVersion_ = 0; // 最後に合わせた宮殿の配置
	float reticleAlpha_ = 0.0f;
	bool hasBattleStarted_ = false; // 初めてプレイヤー視点にしたとき、ボスの登場から始める

	Sound::SoundData soundData_{};
};