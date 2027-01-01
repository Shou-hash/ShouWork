#pragma once
#include "Engine/Base/Common.h"
#include "Player.h"
#include <cstdint>

// プレイヤーの技の見た目。粒・光・水面や地面への影響を、技の段階に合わせて出す
class PlayerSkillEffects {
public:
	void Reset();
	// stageScale: 宮殿が既定の何倍か。広がる範囲や速さに掛ける
	void Update(float dt, const Player& player, float stageScale);
	// Skill1 で種を植えた瞬間に呼ぶ
	void OnPlantSeeds(const Vector3& position, float stageScale);
	// 画面の縁に出す、突進の速度線の強さ (0〜1)
	float GetSpeedLines() const { return speedLines_; }
	// 画面の縁に出す、森の力の強さ (0〜1)
	float GetLifeGlow() const { return lifeGlow_; }

private:
	void BeginPhase(PlayerSkillPhase phase, PlayerSkillPhase previous, const Player& player);

	PlayerSkillPhase phase_ = PlayerSkillPhase::None;
	uint32_t gatherEffect_ = 0;
	uint32_t vineEffect_ = 0;
	uint32_t spiralEffect_ = 0;
	uint32_t trailEffect_ = 0;
	float ringTimer_ = 0.0f;
	float splashTimer_ = 0.0f;
	float speedLines_ = 0.0f;
	float lifeGlow_ = 0.0f;
	Vector3 dashStart_ = { 0.0f, 0.0f, 0.0f };
};
