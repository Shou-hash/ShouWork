#define NOMINMAX
#include "PlayerSkillEffects.h"
#include "Engine/3d/EffectRenderer.h"
#include "Engine/3d/SceneEnvironment.h"
#include <algorithm>
#include <cmath>

namespace {
	const Vector3 kLifeColor = { 0.42f, 1.0f, 0.34f };   // 若葉の光
	const Vector3 kPollenColor = { 1.0f, 0.86f, 0.38f }; // 花粉の金色
	const Vector3 kLeafColor = { 0.10f, 0.27f, 0.055f };
	constexpr float kBodyHeight = 0.55f;

	Vector3 Add(const Vector3& a, const Vector3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
	Vector3 Sub(const Vector3& a, const Vector3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	Vector3 Mul(const Vector3& v, float s) { return { v.x * s, v.y * s, v.z * s }; }
	float Length(const Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

	uint32_t Emit(EffectType type, const Vector3& position, float size, const Vector3& color,
		float duration = 0.0f, float strength = 1.0f, const Vector3& direction = { 0.0f, 0.0f, 0.0f })
	{
		EffectData data;
		data.type = type;
		data.position = position;
		data.size = size;
		data.color = color;
		data.duration = duration;
		data.strength = strength;
		data.direction = direction;
		return EffectRenderer::GetInstance()->Emit(data);
	}

	void StopEffect(uint32_t& id) {
		EffectRenderer::GetInstance()->Stop(id);
		id = 0;
	}
}

void PlayerSkillEffects::Reset() {
	*this = {};
}

void PlayerSkillEffects::OnPlantSeeds(const Vector3& position, float stageScale) {
	auto* environment = SceneEnvironment::GetInstance();
	const Vector3 ground = Add(position, { 0.0f, 0.05f, 0.0f });
	// 地面を走る命の波。通った所の草木と水面が光る
	environment->StartLifeWave(ground, 17.0f * stageScale, 44.0f * stageScale);
	Emit(EffectType::Sprouts, ground, 1.0f, kLifeColor);
	Emit(EffectType::LifeMotes, ground, 7.0f * stageScale, kPollenColor, 2.6f);
	Emit(EffectType::WindRing, Add(ground, { 0.0f, 0.15f, 0.0f }), 2.6f, kLifeColor, 0.0f, 1.0f, { 0.0f, 1.0f, 0.0f });
	Emit(EffectType::Flash, Add(ground, { 0.0f, 0.3f, 0.0f }), 1.0f, Mul(kLifeColor, 0.5f));
	environment->AddLight(Add(ground, { 0.0f, 1.0f, 0.0f }), 8.0f, { 0.60f, 1.30f, 0.42f }, 1.4f);
	environment->AddShockwave(ground, 0.5f, 17.0f * stageScale, 30.0f * stageScale, 0.8f * stageScale);
	lifeGlow_ = 1.0f;
}

void PlayerSkillEffects::BeginPhase(PlayerSkillPhase phase, PlayerSkillPhase previous, const Player& player) {
	auto* environment = SceneEnvironment::GetInstance();
	const Vector3 feet = player.GetPosition();
	const Vector3 body = Add(feet, { 0.0f, kBodyHeight, 0.0f });
	StopEffect(gatherEffect_);
	if (phase != PlayerSkillPhase::PullToTree) { StopEffect(vineEffect_); }
	if (phase != PlayerSkillPhase::DashFall) {
		StopEffect(spiralEffect_);
		StopEffect(trailEffect_);
	}

	switch (phase) {
	case PlayerSkillPhase::PlantSeeds:
		// 周りの力を手元へ集める
		gatherEffect_ = Emit(EffectType::Gather, body, 1.5f, Mul(kLifeColor, 0.55f), 0.9f, 1.0f);
		Emit(EffectType::LeafSpiral, body, 1.1f, kLeafColor, 1.1f, 0.7f, { 0.0f, -0.35f, 0.0f });
		break;

	case PlayerSkillPhase::ExtendVine: {
		const Vector3 root = player.GetVinePosition();
		vineEffect_ = Emit(EffectType::Vine, root, 1.0f, kLifeColor, 10.0f, 0.0f, Sub(player.GetGrappleTarget(), root));
		Emit(EffectType::Sparks, root, 0.3f, Mul(kLifeColor, 0.6f));
		environment->AddLight(root, 4.0f, { 0.35f, 0.8f, 0.28f }, 0.4f);
		break;
	}

	case PlayerSkillPhase::PullToTree:
		// 踏み切り: 足元の空気と水を蹴る
		Emit(EffectType::WindRing, body, 1.5f, kLifeColor, 0.0f, 0.9f, Sub(player.GetGrappleTarget(), feet));
		Emit(EffectType::Dust, feet, 0.45f, { 0.55f, 0.62f, 0.52f }, 0.0f, 0.5f);
		Emit(EffectType::LeafBurst, Add(player.GetGrappleTarget(), { 0.0f, kBodyHeight, 0.0f }), 0.6f, kLeafColor);
		spiralEffect_ = Emit(EffectType::LeafSpiral, body, 0.8f, kLeafColor, 10.0f);
		break;

	case PlayerSkillPhase::Cling:
		// 幹に着地: 葉が舞い散る
		Emit(EffectType::LeafBurst, body, 0.9f, kLeafColor);
		Emit(EffectType::WindRing, body, 1.1f, kLifeColor, 0.0f, 0.6f, { 0.0f, 1.0f, 0.0f });
		environment->AddLight(body, 5.0f, { 0.25f, 0.55f, 0.2f }, 0.5f);
		break;

	case PlayerSkillPhase::Dash: {
		const Vector3 direction = player.GetDashDirection();
		dashStart_ = body;
		ringTimer_ = 0.0f;
		Emit(EffectType::WindRing, body, 2.4f, kLifeColor, 0.0f, 1.3f, direction);
		Emit(EffectType::Flash, body, 1.0f, Mul(kLifeColor, 0.5f));
		Emit(EffectType::LeafBurst, body, 1.9f, kLeafColor, 0.0f, 1.0f, Mul(direction, -1.0f));
		spiralEffect_ = Emit(EffectType::LeafSpiral, body, 0.75f, kLeafColor, 10.0f, 1.4f);
		trailEffect_ = Emit(EffectType::Trail, body, 0.5f, kLifeColor, 10.0f, 1.0f, player.GetVelocity());
		environment->AddLight(body, 5.0f, { 0.40f, 0.9f, 0.3f }, 0.4f);
		break;
	}

	case PlayerSkillPhase::DashFall:
		StopEffect(spiralEffect_);
		StopEffect(trailEffect_);
		break;

	case PlayerSkillPhase::None:
		if (previous == PlayerSkillPhase::DashFall && player.IsGrounded()) {
			Emit(EffectType::WindRing, Add(feet, { 0.0f, 0.1f, 0.0f }), 1.6f, kLifeColor, 0.0f, 0.6f, { 0.0f, 1.0f, 0.0f });
			Emit(EffectType::Dust, feet, 0.5f, { 0.55f, 0.62f, 0.52f }, 0.0f, 0.5f);
		}
		break;
	}
}

void PlayerSkillEffects::Update(float dt, const Player& player, float stageScale) {
	auto* effects = EffectRenderer::GetInstance();
	auto* environment = SceneEnvironment::GetInstance();
	const PlayerSkillPhase phase = player.GetSkillPhase();
	if (phase != phase_) {
		BeginPhase(phase, phase_, player);
		phase_ = phase;
	}

	const Vector3 feet = player.GetPosition();
	const Vector3 body = Add(feet, { 0.0f, kBodyHeight, 0.0f });
	const Vector3 velocity = player.GetVelocity();
	float speedTarget = 0.0f;
	float lifeTarget = 0.0f;

	switch (phase) {
	case PlayerSkillPhase::PlantSeeds: {
		const float charge = std::min(player.GetSkillProgress() / player.GetSkill1TriggerRatio(), 1.0f);
		lifeTarget = 0.35f * charge;
		if (player.GetSkillProgress() < player.GetSkill1TriggerRatio()) {
			environment->AddLight(body, 5.0f, Mul({ 0.22f, 0.5f, 0.16f }, charge));
		}
		break;
	}
	case PlayerSkillPhase::ExtendVine:
	case PlayerSkillPhase::PullToTree: {
		const bool isFlying = (phase == PlayerSkillPhase::PullToTree);
		const Vector3 root = player.GetVinePosition();
		const Vector3 target = Add(player.GetGrappleTarget(), { 0.0f, kBodyHeight * 1.4f, 0.0f });
		effects->Move(vineEffect_, root, Sub(target, root));
		effects->SetStrength(vineEffect_, isFlying ? 1.0f : player.GetSkillProgress());
		effects->Move(spiralEffect_, body, Mul(Sub(target, body), 1.0f / std::max(Length(Sub(target, body)), 0.1f)));
		environment->AddLight(body, 3.5f, { 0.14f, 0.34f, 0.11f });
		speedTarget = isFlying ? 0.55f : 0.0f;
		break;
	}
	case PlayerSkillPhase::Dash: {
		const Vector3 direction = player.GetDashDirection();
		effects->Move(spiralEffect_, body, direction);
		effects->Move(trailEffect_, body, velocity);
		environment->AddLight(body, 4.0f, { 0.20f, 0.46f, 0.15f });
		ringTimer_ -= dt;
		if (ringTimer_ <= 0.0f) {
			ringTimer_ = 0.13f;
			Emit(EffectType::WindRing, body, 1.3f, kLifeColor, 0.0f, 0.8f, direction);
		}
		speedTarget = 1.0f;
		break;
	}
	default:
		break;
	}

	// 飛ぶ勢いで下の水面が裂け、しぶきが上がる
	const bool isRushing = (phase == PlayerSkillPhase::Dash || phase == PlayerSkillPhase::PullToTree);
	if (phase == PlayerSkillPhase::Dash) { environment->SetWake(dashStart_, body, 1.0f, 0.55f * stageScale); }
	else { environment->FadeWake(); }
	splashTimer_ -= dt;
	if (isRushing && splashTimer_ <= 0.0f && feet.y - environment->GetWaterLevel() < 2.2f * stageScale && feet.y > environment->GetWaterLevel() - 0.5f) {
		splashTimer_ = 0.06f;
		const Vector3 water = { feet.x, environment->GetWaterLevel(), feet.z };
		if (player.IsOverWater()) {
			environment->AddSplash(water, Mul(velocity, 0.25f), 0.7f);
			environment->AddRipple(water, 1.0f);
		}
	}

	speedLines_ += (speedTarget - speedLines_) * (1.0f - std::exp(-(speedTarget > speedLines_ ? 14.0f : 5.0f) * dt));
	lifeGlow_ += (lifeTarget - lifeGlow_) * (1.0f - std::exp(-(lifeTarget > lifeGlow_ ? 6.0f : 1.6f) * dt));
}
