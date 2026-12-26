#define NOMINMAX
#include "GameSceneSerializer.h"
#include "GameCameraController.h"
#include "PalaceStage.h"
#include "Player.h"
#include "SceneLighting.h"
#include "Engine/2d/DebugConsole.h"
#include <fstream>
#include <vector>

void GameSceneSerializer::Save(
	const std::string& filePath,
	const PalaceStage& palace,
	const Player& player,
	const SceneLighting& lighting,
	const GameCameraController& camera)
{
	json j;
	j["palaceTransform"] = palace.GetTransform();
	j["playerTransform"] = player.GetTransform();

	const auto lightDir = lighting.GetUiLightDirection();
	j["uiLightDirection"] = { lightDir[0], lightDir[1], lightDir[2] };

	if (const DirectionalLight* lightData = lighting.GetDirectionalLightData()) {
		j["lightColor"] = Vector4{ lightData->color.x, lightData->color.y, lightData->color.z, lightData->color.w };
		j["lightIntensity"] = lightData->intensity;
	}

	j["foliageDuration"] = palace.GetFoliage().GetTotalDuration();
	j["foliageWaveSpread"] = palace.GetFoliage().GetWaveSpread();
	j["cameraTranslate"] = camera.GetCamera().GetTranslate();
	j["cameraRotate"] = camera.GetCamera().GetRotate();
	j["cameraFarClip"] = camera.GetCamera().GetFarClip();
	j["debugCamMoveSpeed"] = camera.GetDebugCamera().GetMoveSpeed();

	std::ofstream file(filePath);
	if (file.is_open()) {
		file << j.dump(4);
		DebugConsole::LogInfo("Saved scene data: " + filePath);
	}
	else {
		DebugConsole::LogError("Failed to save scene data: " + filePath);
	}
}

void GameSceneSerializer::Load(
	const std::string& filePath,
	PalaceStage& palace,
	Player& player,
	SceneLighting& lighting,
	GameCameraController& camera)
{
	std::ifstream file(filePath);
	if (!file.is_open()) {
		DebugConsole::LogWarning("Save file not found: " + filePath);
		return;
	}

	json j;
	file >> j;

	if (j.contains("palaceTransform")) { palace.SetTransform(j["palaceTransform"].get<struct Transform>()); }
	if (j.contains("playerTransform")) { player.SetTransform(j["playerTransform"].get<struct Transform>()); }
	if (j.contains("uiLightDirection")) {
		auto v = j["uiLightDirection"].get<std::vector<float>>();
		if (v.size() >= 3) {
			lighting.SetUiLightDirection(v[0], v[1], v[2]);
		}
	}
	if (j.contains("lightColor")) {
		lighting.SetLightColor(j["lightColor"].get<Vector4>());
	}
	if (j.contains("lightIntensity")) {
		lighting.SetLightIntensity(j["lightIntensity"].get<float>());
	}
	if (j.contains("foliageDuration")) {
		palace.GetFoliage().SetTotalDuration(j["foliageDuration"].get<float>());
	}
	if (j.contains("foliageWaveSpread")) {
		palace.GetFoliage().SetWaveSpread(j["foliageWaveSpread"].get<float>());
	}
	if (j.contains("cameraTranslate")) {
		camera.GetCamera().SetTranslate(j["cameraTranslate"].get<Vector3>());
	}
	if (j.contains("cameraRotate")) {
		camera.GetCamera().SetRotate(j["cameraRotate"].get<Vector3>());
	}
	if (j.contains("cameraFarClip")) {
		camera.SetFarClip(j["cameraFarClip"].get<float>());
	}
	if (j.contains("debugCamMoveSpeed")) {
		camera.GetDebugCamera().SetMoveSpeed(j["debugCamMoveSpeed"].get<float>());
	}

	DebugConsole::LogInfo("Loaded scene data: " + filePath);
}