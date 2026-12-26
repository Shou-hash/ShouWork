#pragma once
#include <string>

class PalaceStage;
class Player;
class SceneLighting;
class GameCameraController;

class GameSceneSerializer {
public:
	static void Save(
		const std::string& filePath,
		const PalaceStage& palace,
		const Player& player,
		const SceneLighting& lighting,
		const GameCameraController& camera);

	static void Load(
		const std::string& filePath,
		PalaceStage& palace,
		Player& player,
		SceneLighting& lighting,
		GameCameraController& camera);
};