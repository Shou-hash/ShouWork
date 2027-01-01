#define NOMINMAX
#include "Boss.h"
#include "GameCameraController.h"
#include "PalaceStage.h"
#include "Player.h"
#include "SkinWeightCleaner.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/3d/DebugDraw.h"
#include "Engine/3d/EffectRenderer.h"
#include "Engine/3d/ModelDraw.h"
#include "Engine/3d/SceneEnvironment.h"
#include "Engine/3d/SkeletonPose.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <numbers>
#include <random>

namespace {
	constexpr float kPi = std::numbers::pi_v<float>;
	constexpr float kWaterHeight = -9.56f;   // 運河の水面（宮殿モデルの座標）
	constexpr float kAwakenHp = 50.0f;       // これ以下で覚醒する
	constexpr float kAppearSpeed = 1.25f;    // 登場は沈む動きを少し速く逆再生する
	constexpr float kTurnThreshold = 1.05f;  // これ以上ずれたら振り向きの動作を使う（約60度）

	// 行動できる範囲（宮殿モデルの座標）。橋と橋の間の、頭上が開けた水面に収める
	struct CanalArea { float halfWidth, minZ, maxZ; };
	constexpr CanalArea kCanalAreas[] = {
		{ 80.0f, 40.0f, 350.0f },  // 覚醒前
		{ 50.0f, 75.0f, 295.0f }   // 覚醒後（体の幅が広い分だけ狭める）
	};

	// 体の大きさ（モデルの単位）
	struct BodySize { float headRadius, headUp, chestRadius, hipsRadius, pushRadius, height, armRadius, legRadius, frameRadius; };
	constexpr BodySize kBodySizes[] = {
		{ 31.0f, 25.0f, 27.0f, 29.0f, 33.0f, 140.0f, 11.0f, 13.0f, 80.0f },
		{ 46.0f, 31.0f, 50.0f, 50.0f, 60.0f, 120.0f, 20.0f, 0.0f, 92.0f }
	};

	struct ActionInfo {
		const char* label;
		const char* clips[2]; // 覚醒前 / 覚醒後。nullptr ならその形態では使えない
	};
	constexpr ActionInfo kActionInfos[static_cast<size_t>(BossAction::Count)] = {
		{ "Hidden",         { nullptr, nullptr } },
		{ "Appear",         { "Awaken_Sink", "Awaken_Rise" } },
		{ "Idle",           { "Idle", "Idle" } },
		{ "Turn",           { "Turn_ToPlayer", "Turn_ToPlayer" } },
		{ "One Hand",       { "Attack_OneHand", "Attack_OneHand" } },
		{ "Two Hands",      { "Attack_TwoHands", "Attack_TwoHands" } },
		{ "Palm Shot",      { "Attack_PalmShot", "Attack_PalmShot" } },
		{ "Desert",         { "Skill_DesertTransform", "Skill_DesertTransform" } },
		{ "Sandstorm",      { "Skill_Sandstorm", "Skill_Sandstorm" } },
		{ "Jump",           { "Jump", nullptr } },
		{ "Hit Head",       { "Hit_Head", "Hit_Head" } },
		{ "Hit Chest",      { "Hit_Chest", "Hit_Chest" } },
		{ "Awaken",         { "Awaken_Sink", nullptr } },
		{ "Awaken Rise",    { nullptr, "Awaken_Rise" } },
		{ "Victory",        { "Victory", "Victory" } },
		{ "Death",          { "Death", "Death" } },
	};

	Vector3 Add(const Vector3& a, const Vector3& b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
	Vector3 Sub(const Vector3& a, const Vector3& b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
	Vector3 Mul(const Vector3& v, float s) { return { v.x * s, v.y * s, v.z * s }; }
	float Dot(const Vector3& a, const Vector3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	float Length(const Vector3& v) { return std::sqrt(Dot(v, v)); }
	float LengthXZ(const Vector3& v) { return std::sqrt(v.x * v.x + v.z * v.z); }
	Vector3 Normalize(const Vector3& v, const Vector3& fallback) {
		const float length = Length(v);
		return (length > 1e-5f) ? Mul(v, 1.0f / length) : fallback;
	}
	Vector3 Mix(const Vector3& a, const Vector3& b, float t) { return Add(a, Mul(Sub(b, a), t)); }
	float WrapAngle(float angle) { return std::remainder(angle, 2.0f * kPi); }
	float SmoothStep(float edge0, float edge1, float x) {
		const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}
	float RandomRange(float minValue, float maxValue) {
		static std::mt19937 engine{ std::random_device{}() };
		return std::uniform_real_distribution<float>(minValue, maxValue)(engine);
	}

	// 基準の姿勢 base から見た、Y軸まわりの回転角
	float ExtractYaw(const Quaternion& rotation, const Quaternion& base) {
		// rotation * conjugate(base) の y と w
		const float y = -rotation.w * base.y + rotation.y * base.w - rotation.z * base.x + rotation.x * base.z;
		const float w = rotation.w * base.w + rotation.x * base.x + rotation.y * base.y + rotation.z * base.z;
		return WrapAngle(2.0f * std::atan2(y, w));
	}

	uint32_t Emit(EffectType type, const Vector3& position, float size, const Vector3& color = { 1.0f, 1.0f, 1.0f },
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

	const Vector3 kUp = { 0.0f, 1.0f, 0.0f };
	const Vector3 kWaterMist = { 0.85f, 0.93f, 1.0f };
	const Vector3 kSandDust = { 0.52f, 0.33f, 0.18f };
	const Vector3 kCottonColor = { 1.0f, 0.97f, 0.90f };
}

// ---------------------------------------------------------
// 読み込みと形態
// ---------------------------------------------------------
void Boss::Initialize(const std::string& bossDir) {
	LoadForm(BossForm::Normal, bossDir + "Boss_Normal.glb");
	LoadForm(BossForm::Awakened, bossDir + "Boss_Awakened.glb");
	Restart();
}

void Boss::Finalize() {
	PostProcessManager::GetInstance()->GetParams().radialBlurStrength -= appliedBlur_;
	appliedBlur_ = 0.0f;
	EffectRenderer::GetInstance()->Clear();
	SceneEnvironment::GetInstance()->ClearBossEffects();
	forms_ = {};
	action_ = BossAction::Hidden;
}

void Boss::LoadForm(BossForm form, const std::string& path) {
	FormData& data = forms_[static_cast<size_t>(form)];
	data.model = Model::CreateFromFile(path);
	if (!data.model || data.model->animations.empty()) {
		DebugConsole::LogError("Boss model could not be loaded: " + path);
		data.model.reset();
		return;
	}
	data.model->SetRenderState(kBlendModeNone, true, true);
	// 腕の毛束の一部が脚や腰の骨にも付いていて、腕を上げると糸のように伸びるため直す
	std::vector<std::string> armJoints = { "forearm", "hand", "palm", "fingers", "thumb" };
	std::vector<std::string> bodyJoints = { "thigh", "shin", "foot", "toes", "hips", "tail" };
	if (form == BossForm::Awakened) {
		// 腕が太い覚醒後は、上腕の毛束も胴に引っ張られている
		armJoints.push_back("upper_arm");
		bodyJoints.push_back("spine");
	}
	const size_t count = SkinWeightCleaner::Separate(*data.model, armJoints, bodyJoints);
	DebugConsole::LogInfo(std::format("Boss: separated skin weights of {} vertices.", count));
	for (auto& inst : data.model->instances) {
		if (inst.materialData) { inst.materialData->surfaceType = 1.0f; }
	}

	for (size_t i = 0; i < data.clips.size(); ++i) {
		const char* name = kActionInfos[i].clips[static_cast<size_t>(form)];
		if (!name) { continue; }
		for (const Animation& animation : data.model->animations) {
			if (animation.name == name) { data.clips[i] = &animation; }
		}
		if (!data.clips[i]) {
			DebugConsole::LogWarning(std::format("Boss animation not found: {} in {}", name, path));
		}
	}

	const auto& joints = data.model->skeleton.jointMap;
	auto find = [&joints](const char* name) {
		const auto it = joints.find(name);
		return (it != joints.end()) ? it->second : -1;
		};
	data.root = find("root");
	data.head = find("head");
	data.chest = find("chest");
	data.hips = find("hips");
	data.palm[0] = find("palm.L");
	data.palm[1] = find("palm.R");
	data.foot[0] = find("foot.L");
	data.foot[1] = find("foot.R");
	data.upperArm[0] = find("upper_arm.L");
	data.upperArm[1] = find("upper_arm.R");
	data.forearm[0] = find("forearm.L");
	data.forearm[1] = find("forearm.R");
	data.thigh[0] = find("thigh.L");
	data.thigh[1] = find("thigh.R");
	data.shin[0] = find("shin.L");
	data.shin[1] = find("shin.R");
}

void Boss::ChangeForm(BossForm form) {
	form_ = form;
	pose_.clear();
	MoveWithinCanal(position_);
}

void Boss::Restart() {
	StopActionEffects();
	projectiles_.clear();
	damageWaves_.clear();
	EffectRenderer::GetInstance()->Clear();
	SceneEnvironment::GetInstance()->ClearBossEffects();
	hp_ = kMaxHp;
	isAwakenPending_ = false;
	hasCelebrated_ = false;
	dissolve_ = 0.0f;
	flash_ = 0.0f;
	glow_ = 0.0f;
	whirlpool_ = 0.0f;
	desertCooldown_ = 0.0f;
	stormCooldown_ = 0.0f;
	lastAttack_ = BossAction::Idle;
	position_ = { 0.0f, kWaterHeight, 150.0f };
	yaw_ = kPi; // 開始位置のプレイヤーの方を向く
	ChangeForm(BossForm::Normal);
	BeginAction(Current().model ? BossAction::Appear : BossAction::Hidden, 0.0f);
}

bool Boss::StartAction(BossAction action) {
	if (action == BossAction::Hidden || !Current().model || !Current().clips[static_cast<size_t>(action)]) { return false; }
	if (action_ == BossAction::Hidden) { dissolve_ = 0.0f; }
	if (action == BossAction::Turn) {
		turnStartYaw_ = yaw_;
		turnTargetYaw_ = aimYaw_;
	}
	if (action == BossAction::Jump) { jumpStart_ = jumpTarget_ = position_; }
	BeginAction(action, 0.18f);
	return true;
}

void Boss::BeginAction(BossAction action, float blendDuration) {
	StopActionEffects();
	if (action != BossAction::AwakenRise) { SceneEnvironment::GetInstance()->SetDarkness(0.0f); }
	action_ = action;
	++actionSerial_;
	actionSpeed_ = 1.0f;
	actionTime_ = 0.0f;
	previousActionTime_ = -1.0f;
	blendFromPose_ = pose_;
	blendElapsed_ = 0.0f;
	blendDuration_ = pose_.empty() ? 0.0f : blendDuration;
}

void Boss::FinishAction(const UpdateContext& context) {
	idleTimer_ = IsAwakened() ? RandomRange(0.5f, 1.1f) : RandomRange(0.9f, 1.6f);
	switch (action_) {
	case BossAction::AwakenSink:
		ChangeForm(BossForm::Awakened);
		BeginAction(BossAction::AwakenRise, 0.0f);
		break;
	case BossAction::Death:
		BeginAction(BossAction::Hidden, 0.0f);
		if (context.isFighting && !context.player.IsDefeated()) { context.player.TriggerVictory(); }
		DebugConsole::LogInfo("Boss defeated. Press B to fight again.");
		break;
	default:
		BeginAction(BossAction::Idle, 0.25f);
		break;
	}
}

// ---------------------------------------------------------
// 毎フレームの更新
// ---------------------------------------------------------
void Boss::Update(float deltaTime, const UpdateContext& context) {
	const float realDt = std::clamp(deltaTime, 0.0f, 0.05f);
	const float dt = context.isPaused ? 0.0f : realDt * actionSpeed_;
	time_ += dt;
	canalToWorld_ = MakeAffineMatrix(
		context.palace.GetTransform().scale, context.palace.GetTransform().rotate, context.palace.GetTransform().translate);
	unit_ = context.palace.GetSizeRatio() * bodyScale_;
	speedUnit_ = std::sqrt(unit_);

	playerCanalPosition_ = ::Transform(context.player.GetPosition(), Inverse(canalToWorld_));
	const Vector3 toPlayer = Sub(playerCanalPosition_, position_);
	aimDistance_ = LengthXZ(toPlayer);
	if (aimDistance_ > 1.0f) { aimYaw_ = std::atan2(toPlayer.x, toPlayer.z); }

	desertCooldown_ = std::max(desertCooldown_ - dt, 0.0f);
	stormCooldown_ = std::max(stormCooldown_ - dt, 0.0f);

	if (Current().model && action_ != BossAction::Hidden) {
		previousActionTime_ = actionTime_ > 0.0f ? actionTime_ : previousActionTime_;
		actionTime_ += dt;
		UpdateAction(dt, context);
		UpdateSkeleton(dt);
		UpdateWorldTransform(context.palace);
		UpdateWaterContacts(dt);
		UpdatePlayerContact(realDt, context); // 止まっている間も突進は当たる
		if (showHitAreas_) { DrawHitAreas(); }
	}
	else {
		for (uint32_t i = 0; i < EnvironmentData::kMaxWaterContacts; ++i) {
			SceneEnvironment::GetInstance()->SetWaterContact(i, { 0.0f, 0.0f, 0.0f }, 0.0f, 0.0f);
		}
	}
	UpdateProjectiles(dt, context);
	UpdateDamageWaves(dt, context);
	UpdatePresentation(dt, realDt);
	const float playerDistance = LengthXZ(Sub(context.player.GetPosition(), CanalToWorld(position_)));
	context.camera.SetWideView(
		(context.isFighting && action_ != BossAction::Hidden) ? 1.0f - SmoothStep(10.0f * unit_, 22.0f * unit_, playerDistance) : 0.0f);

	// 砂嵐の風: 渦の向きへ押し流す
	auto* environment = SceneEnvironment::GetInstance();
	const float storm = environment->GetStormStrength();
	if (storm > 0.05f) {
		environment->SetStormCenter(CanalToWorld(position_));
		if (context.isFighting && !context.player.IsUsingTreeSkill() && !context.player.IsProtected() && !context.player.IsDefeated()) {
			const float windSpeed = 2.6f * context.palace.GetSizeRatio();
			const Vector3 rel = Sub(context.player.GetPosition(), CanalToWorld(position_));
			const Vector3 inward = Normalize({ -rel.x, 0.0f, -rel.z }, { 0.0f, 0.0f, 1.0f });
			const Vector3 wind = { -inward.z + inward.x * 0.3f, 0.0f, inward.x + inward.z * 0.3f };
			context.player.Push(Mul(wind, windSpeed * storm * dt));
		}
	}
}

void Boss::ChooseNextAction(const UpdateContext& context) {
	if (isAwakenPending_ && !IsAwakened()) {
		isAwakenPending_ = false;
		StartAction(BossAction::AwakenSink);
		return;
	}
	if (context.player.IsDefeated()) {
		if (!hasCelebrated_) {
			hasCelebrated_ = true;
			StartAction(BossAction::Victory);
		}
		return;
	}
	hasCelebrated_ = false;

	if (std::abs(WrapAngle(aimYaw_ - yaw_)) > kTurnThreshold) {
		StartAction(BossAction::Turn);
		return;
	}

	BossAction next = BossAction::AttackPalmShot;
	const bool isDesert = SceneEnvironment::GetInstance()->IsDesert();
	const float nearRange = IsAwakened() ? 165.0f : 85.0f; // 手が届く距離
	if (!isDesert && desertCooldown_ <= 0.0f && (IsAwakened() || hp_ <= 75.0f)) {
		next = BossAction::SkillDesert;
	}
	else if (isDesert && stormCooldown_ <= 0.0f) {
		next = BossAction::SkillSandstorm;
	}
	else if (aimDistance_ < nearRange) {
		next = (lastAttack_ == BossAction::AttackOneHand) ? BossAction::AttackTwoHands : BossAction::AttackOneHand;
	}
	else if (!IsAwakened() && lastAttack_ != BossAction::Jump) {
		next = (RandomRange(0.0f, 1.0f) < 0.6f) ? BossAction::Jump : BossAction::AttackPalmShot;
	}
	lastAttack_ = next;
	StartAction(next);
}

void Boss::UpdateIdle(float dt, const UpdateContext& context) {
	if (!context.isFighting || !isAiEnabled_ || dt <= 0.0f) { return; }
	if (!context.player.IsDefeated()) {
		if (std::abs(WrapAngle(aimYaw_ - yaw_)) <= kTurnThreshold) { TurnToward(aimYaw_, 0.9f, dt); }
		// 覚醒後は水面を滑って間合いを詰める
		constexpr float kGlideSpeed = 34.0f;
		constexpr float kGlideDistance = 135.0f;
		if (IsAwakened() && aimDistance_ > kGlideDistance) {
			MoveWithinCanal(Add(position_, { std::sin(aimYaw_) * kGlideSpeed * dt, 0.0f, std::cos(aimYaw_) * kGlideSpeed * dt }));
		}
	}
	idleTimer_ -= dt;
	if (idleTimer_ <= 0.0f || isAwakenPending_) { ChooseNextAction(context); }
}

void Boss::TurnToward(float targetYaw, float maxSpeed, float dt) {
	const float difference = WrapAngle(targetYaw - yaw_);
	yaw_ = WrapAngle(yaw_ + std::clamp(difference, -maxSpeed * dt, maxSpeed * dt));
}

void Boss::MoveWithinCanal(const Vector3& position) {
	const CanalArea& area = kCanalAreas[static_cast<size_t>(form_)];
	position_ = {
		std::clamp(position.x, -area.halfWidth, area.halfWidth),
		kWaterHeight,
		std::clamp(position.z, area.minZ, area.maxZ)
	};
}

void Boss::UpdateAction(float dt, const UpdateContext& context) {
	auto* environment = SceneEnvironment::GetInstance();
	auto* effects = EffectRenderer::GetInstance();
	const Vector3 center = OnWater(CanalToWorld(position_));
	const Vector3 energy = EnergyColor();
	const float u = unit_;
	float glowTarget = IsAwakened() ? 1.5f : 0.4f;

	switch (action_) {
	case BossAction::Idle:
		UpdateIdle(dt, context);
		break;

	case BossAction::Turn:
		if (Passed(0.35f) || Passed(0.8f) || Passed(1.25f)) { environment->AddRipple(center, 1.2f); }
		break;

	case BossAction::Appear:
		// 沈む動きの逆再生。渦から頭が出る瞬間に水柱を上げる
		whirlpool_ = 1.0f - SmoothStep(1.2f, 2.6f, actionTime_);
		if (Passed(0.0f)) { Emit(EffectType::Bubbles, center, 2.2f * u, { 1.0f, 1.0f, 1.0f }, 1.3f); }
		if (Passed(1.0f)) {
			Emit(EffectType::WaterColumn, center, 1.5f * u);
			Emit(EffectType::Dust, center, 1.3f * u, kWaterMist, 0.0f, 0.3f);
			environment->AddShockwave(center, 1.0f, 7.0f * speedUnit_, 15.0f * u, 0.9f * u);
			AddShake(context, center, 0.8f);
		}
		break;

	case BossAction::AttackOneHand: {
		glowTarget += 1.2f * SmoothStep(0.2f, 0.9f, actionTime_);
		// 右手が当たる向きになるよう、体を少し左へずらして狙う
		if (actionTime_ < 0.72f) { TurnToward(aimYaw_ + (IsAwakened() ? 0.40f : 0.85f), 2.2f, dt); }
		const Vector3 hand = PalmPosition(1);
		if (Passed(0.25f)) {
			chargeEffect_ = Emit(EffectType::Trail, hand, 1.1f * u, energy, 0.75f);
			KeepEffect(chargeEffect_);
		}
		effects->Move(chargeEffect_, hand);
		if (Passed(0.93f)) {
			Slam(hand, 2.3f * u, 12.0f, IsAwakened() ? 0.95f : 0.65f, context);
			if (IsAwakened()) { EmitDamageWave(OnWater(hand), 9.0f * u, 8.0f, 8.0f, 0.55f * u); }
		}
		break;
	}

	case BossAction::AttackTwoHands: {
		glowTarget += 2.0f * SmoothStep(0.2f, 1.1f, actionTime_);
		if (actionTime_ < 0.9f) { TurnToward(aimYaw_, 2.0f, dt); }
		const Vector3 hands = Mix(PalmPosition(0), PalmPosition(1), 0.5f);
		if (Passed(0.3f)) {
			chargeEffect_ = Emit(EffectType::Gather, hands, 2.6f * u, energy, 0.75f);
			KeepEffect(chargeEffect_);
		}
		effects->Move(chargeEffect_, hands);
		if (Passed(1.22f)) {
			for (int side = 0; side < 2; ++side) {
				Emit(EffectType::WaterColumn, OnWater(PalmPosition(side)), 0.9f * u);
			}
			Slam(hands, 3.0f * u, 18.0f, 1.3f, context);
			EmitDamageWave(OnWater(hands), 15.0f * u, 9.0f, 12.0f, 1.0f * u);
			blur_ = 0.10f;
		}
		break;
	}

	case BossAction::AttackPalmShot: {
		const float charge = SmoothStep(0.35f, 1.05f, actionTime_);
		glowTarget += 2.0f * charge;
		if (actionTime_ < 1.0f) { TurnToward(aimYaw_, 2.4f, dt); }
		const Vector3 palm = PalmPosition(1);
		if (Passed(0.35f)) {
			chargeEffect_ = Emit(EffectType::Gather, palm, 1.7f * u, energy, 0.65f);
			chargeOrbEffect_ = Emit(EffectType::Orb, palm, 0.05f, energy, 0.75f);
			KeepEffect(chargeEffect_);
			KeepEffect(chargeOrbEffect_);
		}
		effects->Move(chargeEffect_, palm);
		effects->Move(chargeOrbEffect_, palm);
		effects->SetSize(chargeOrbEffect_, std::max(0.48f * charge * u, 0.02f));
		if (actionTime_ > 0.35f && actionTime_ < 1.1f) {
			const float flicker = 0.85f + 0.15f * std::sin(time_ * 40.0f);
			environment->AddLight(palm, 8.0f * u, Mul(energy, 2.8f * charge * flicker));
		}
		if (Passed(1.1f)) { FireProjectiles(context); }
		break;
	}

	case BossAction::SkillDesert: {
		const float charge = SmoothStep(0.3f, 1.8f, actionTime_) * (1.0f - SmoothStep(2.0f, 2.8f, actionTime_));
		glowTarget += 2.0f * charge;
		environment->SetDarkness(0.75f * charge);
		if (Passed(0.3f)) { KeepEffect(Emit(EffectType::Aura, center, 2.8f * u, { 1.0f, 0.55f, 0.15f }, 1.6f, 1.4f)); }
		if (charge > 0.0f) {
			environment->AddLight(Add(center, { 0.0f, 3.0f * u, 0.0f }), 12.0f * u, Mul({ 1.0f, 0.50f, 0.14f }, 3.5f * charge));
		}
		if (Passed(2.0f)) {
			// 叩きつけた所から砂漠が広がる
			environment->StartDesert(center);
			Slam(Mix(PalmPosition(0), PalmPosition(1), 0.5f), 3.0f * u, 10.0f, 1.2f, context);
			Emit(EffectType::Dust, center, 2.6f * u, kSandDust, 0.0f, 1.5f);
			Emit(EffectType::WaterWall, center, 1.4f * u, { 0.9f, 0.55f, 0.2f }, 0.0f, 1.0f, { 15.0f * speedUnit_, 38.0f * u, 0.0f });
			Emit(EffectType::Leaves, center, 1.0f, { 1.0f, 1.0f, 1.0f }, 6.0f);
			environment->AddShockwave(center, 1.3f, 15.0f * speedUnit_, 38.0f * u, 1.6f * u);
			environment->AddLight(Add(center, { 0.0f, 2.0f * u, 0.0f }), 20.0f * u, { 9.0f, 4.5f, 1.4f }, 0.9f);
			blur_ = 0.16f;
			desertCooldown_ = 30.0f;
		}
		break;
	}

	case BossAction::SkillSandstorm: {
		constexpr float kStormDuration = 12.0f;
		glowTarget += 2.0f * SmoothStep(0.3f, 1.4f, actionTime_);
		if (Passed(0.5f)) {
			KeepEffect(Emit(EffectType::Aura, center, 3.4f * u, { 1.0f, 0.62f, 0.25f }, 2.0f, 1.2f));
			Emit(EffectType::Dust, center, 2.0f * u, kSandDust, 0.0f, 1.4f);
		}
		if (Passed(1.2f)) {
			environment->StartSandstorm(center, kStormDuration);
			Emit(EffectType::SandWind, center, 1.0f, kSandDust, kStormDuration + 1.5f);
			stormCooldown_ = kStormDuration + 12.0f;
		}
		if (Passed(2.2f)) {
			Emit(EffectType::Dust, center, 3.2f * u, kSandDust, 0.0f, 1.5f);
			AddShake(context, center, 0.6f);
			blur_ = 0.10f;
		}
		break;
	}

	case BossAction::Jump: {
		// 上下の動きはクリップが持つ。コードでは踏み切りから着地まで水平に運ぶ
		constexpr float kTakeOff = 0.5f;
		constexpr float kLanding = 1.42f;
		if (actionTime_ < kTakeOff) { TurnToward(aimYaw_, 2.6f, dt); }
		if (Passed(0.38f) && context.isFighting) {
			constexpr float kMaxJump = 190.0f;
			constexpr float kLandingGap = 42.0f; // プレイヤーの少し手前へ降りる
			const float distance = std::clamp(aimDistance_ - kLandingGap, 0.0f, kMaxJump);
			const CanalArea& area = kCanalAreas[static_cast<size_t>(form_)];
			jumpStart_ = position_;
			jumpTarget_ = {
				std::clamp(position_.x + std::sin(aimYaw_) * distance, -area.halfWidth, area.halfWidth),
				kWaterHeight,
				std::clamp(position_.z + std::cos(aimYaw_) * distance, area.minZ, area.maxZ)
			};
		}
		if (Passed(kTakeOff)) {
			Emit(EffectType::WaterColumn, center, 0.7f * u);
			environment->AddShockwave(center, 0.6f, 6.0f * speedUnit_, 8.0f * u, 0.6f * u);
		}
		if (actionTime_ > kTakeOff) {
			MoveWithinCanal(Mix(jumpStart_, jumpTarget_, std::clamp((actionTime_ - kTakeOff) / (kLanding - kTakeOff), 0.0f, 1.0f)));
		}
		if (Passed(kLanding)) {
			Slam(center, 3.0f * u, 16.0f, 1.5f, context);
			Emit(EffectType::WaterColumn, center, 1.5f * u);
			EmitDamageWave(center, 13.0f * u, 9.0f, 10.0f, 0.9f * u);
			blur_ = 0.10f;
		}
		break;
	}

	case BossAction::AwakenSink: {
		const float struggle = SmoothStep(0.2f, 1.4f, actionTime_);
		glowTarget += 3.0f * struggle;
		environment->SetDarkness(struggle);
		whirlpool_ = SmoothStep(0.6f, 1.8f, actionTime_);
		if (Passed(0.2f)) {
			KeepEffect(Emit(EffectType::Aura, center, 2.6f * u, { 1.0f, 0.06f, 0.16f }, 3.4f, 1.8f));
			KeepEffect(Emit(EffectType::Bubbles, center, 3.0f * u, { 1.0f, 1.0f, 1.0f }, 4.0f));
			DebugConsole::LogInfo("Boss is awakening.");
		}
		for (const float burst : { 0.6f, 1.0f, 1.4f, 1.8f }) {
			// 縫い目が裂けて綿が飛び出す
			if (Passed(burst)) {
				const Vector3 seam = Add(JointPosition(Current().chest), { RandomRange(-1.0f, 1.0f) * u, RandomRange(-0.5f, 1.5f) * u, RandomRange(-1.0f, 1.0f) * u });
				Emit(EffectType::Cotton, seam, 1.0f * u, kCottonColor, 0.0f, 1.0f, kUp);
				Emit(EffectType::Sparks, seam, 0.8f * u, { 1.0f, 0.06f, 0.16f });
				environment->AddLight(seam, 9.0f * u, { 4.0f, 0.3f, 0.7f }, 0.35f);
				AddShake(context, center, 0.35f);
			}
		}
		if (Passed(2.4f)) {
			Emit(EffectType::WaterColumn, center, 1.3f * u);
			environment->AddShockwave(center, 1.0f, 6.0f * speedUnit_, 14.0f * u, 0.9f * u);
			AddShake(context, center, 0.5f);
		}
		// 沈んだ後も、水の底から赤い光が漏れる
		if (actionTime_ > 1.6f) {
			environment->AddLight(Add(center, { 0.0f, 0.4f, 0.0f }), 11.0f * u, Mul({ 1.0f, 0.06f, 0.16f }, 1.3f + 0.7f * std::sin(time_ * 9.0f)));
		}
		break;
	}

	case BossAction::AwakenRise:
		glowTarget = 1.5f + 2.5f * (1.0f - SmoothStep(2.8f, 4.0f, actionTime_));
		whirlpool_ = 1.0f - SmoothStep(1.3f, 2.4f, actionTime_);
		environment->SetDarkness(1.0f - SmoothStep(2.9f, 3.9f, actionTime_));
		if (Passed(0.0f)) { Emit(EffectType::Bubbles, center, 3.8f * u, { 1.0f, 1.0f, 1.0f }, 1.5f); }
		if (actionTime_ < 1.6f) {
			environment->AddLight(Add(center, { 0.0f, 0.4f, 0.0f }), 14.0f * u, Mul({ 1.0f, 0.06f, 0.16f }, 1.2f + 1.2f * actionTime_));
		}
		if (Passed(1.5f)) {
			Emit(EffectType::WaterColumn, center, 2.6f * u);
			Emit(EffectType::Dust, center, 2.4f * u, kWaterMist, 0.0f, 0.4f);
			KeepEffect(Emit(EffectType::Aura, center, 4.2f * u, { 1.0f, 0.06f, 0.16f }, 2.0f, 2.0f));
			Slam(center, 4.2f * u, 8.0f, 1.6f, context);
			EmitDamageWave(center, 20.0f * u, 10.0f, 8.0f, 1.3f * u);
		}
		if (Passed(2.4f)) {
			// 咆哮
			const Vector3 head = JointPosition(Current().head, 30.0f);
			Emit(EffectType::Flash, head, 4.5f * u, { 1.0f, 0.06f, 0.16f });
			Emit(EffectType::Sparks, head, 2.0f * u, { 1.0f, 0.06f, 0.16f });
			environment->AddLight(head, 22.0f * u, { 5.0f, 0.35f, 0.9f }, 0.9f);
			environment->AddShockwave(center, 1.3f, 16.0f * speedUnit_, 30.0f * u, 1.4f * u);
			AddShake(context, center, 1.2f);
			blur_ = 0.26f;
		}
		break;

	case BossAction::Victory:
		glowTarget += 2.0f;
		for (const float beat : { 0.8f, 1.35f, 1.9f }) {
			if (!Passed(beat)) { continue; }
			for (int side = 0; side < 2; ++side) {
				const Vector3 palm = PalmPosition(side);
				Emit(EffectType::Sparks, palm, 1.2f * u, energy, 0.0f, 1.0f, kUp);
				Emit(EffectType::Flash, palm, 1.5f * u, energy);
				environment->AddLight(palm, 9.0f * u, Mul(energy, 5.0f), 0.4f);
			}
			environment->AddShockwave(center, 0.7f, 6.0f * speedUnit_, 10.0f * u, 0.7f * u);
		}
		break;

	case BossAction::Death: {
		const float duration = GetDuration();
		glowTarget = 4.0f * (1.0f - SmoothStep(0.5f, 2.5f, actionTime_));
		dissolve_ = SmoothStep(duration * 0.42f, duration * 0.96f, actionTime_);
		if (Passed(0.6f)) {
			KeepEffect(Emit(EffectType::Embers, center, 2.4f * u, { 1.0f, 0.42f, 0.12f }, duration - 1.2f, 1.2f));
			KeepEffect(Emit(EffectType::Bubbles, center, 2.8f * u, { 1.0f, 1.0f, 1.0f }, duration - 1.0f));
		}
		for (const float burst : { 0.15f, 0.7f, 1.3f, 1.9f, 2.6f, 3.3f }) {
			if (!Passed(burst)) { continue; }
			const Vector3 seam = Add(JointPosition(Current().chest, 10.0f), Mul({ RandomRange(-1.0f, 1.0f), RandomRange(-0.6f, 1.2f), RandomRange(-1.0f, 1.0f) }, 1.2f * u));
			Emit(EffectType::Cotton, seam, 1.3f * u, kCottonColor, 0.0f, 1.0f, kUp);
			Emit(EffectType::Flash, seam, 1.6f * u, energy);
			environment->AddLight(seam, 9.0f * u, Mul(energy, 5.0f), 0.35f);
			AddShake(context, center, 0.3f);
		}
		if (Passed(IsAwakened() ? 2.4f : 2.2f)) {
			Emit(EffectType::WaterColumn, center, 1.7f * u);
			environment->AddShockwave(center, 1.2f, 7.0f * speedUnit_, 18.0f * u, 1.0f * u);
			AddShake(context, center, 0.7f);
			RestoreForest(center); // ボスの力が消え、森が戻る
		}
		break;
	}

	default:
		break;
	}

	const float speed = (glowTarget > glow_) ? 7.0f : 2.5f;
	glow_ += (glowTarget - glow_) * (1.0f - std::exp(-speed * dt));

	if (action_ != BossAction::Idle && action_ != BossAction::Hidden && actionTime_ >= GetDuration()) {
		FinishAction(context);
	}
}

// ---------------------------------------------------------
// 姿勢
// ---------------------------------------------------------
float Boss::GetDuration() const {
	const Animation* clip = Current().clips[static_cast<size_t>(action_)];
	if (!clip) { return 0.0f; }
	return (action_ == BossAction::Appear) ? clip->duration / kAppearSpeed : clip->duration;
}

float Boss::GetClipTime() const {
	const Animation* clip = Current().clips[static_cast<size_t>(action_)];
	if (!clip) { return 0.0f; }
	if (action_ == BossAction::Idle) { return std::fmod(actionTime_, std::max(clip->duration, 0.01f)); }
	if (action_ == BossAction::Appear && !IsAwakened()) { return std::max(clip->duration - actionTime_ * kAppearSpeed, 0.0f); }
	return std::min(actionTime_, clip->duration);
}

void Boss::UpdateSkeleton(float dt) {
	FormData& data = Current();
	if (!data.model || action_ == BossAction::Hidden) { return; }
	const Skeleton& skeleton = data.model->skeleton;
	SkeletonPose::Evaluate(skeleton, data.clips[static_cast<size_t>(action_)], GetClipTime(), targetPose_);

	if (action_ == BossAction::Turn && data.root >= 0) {
		// 振り向きのクリップは root を 180度→0度 と回す。その進み具合だけを使い、実際に必要な角度を回る
		static std::vector<QuaternionTransform> idlePose;
		SkeletonPose::Evaluate(skeleton, data.clips[static_cast<size_t>(BossAction::Idle)], 0.0f, idlePose);
		const Quaternion facing = idlePose[data.root].rotate;
		const float remaining = std::abs(ExtractYaw(targetPose_[data.root].rotate, facing)) / kPi;
		targetPose_[data.root].rotate = facing;
		yaw_ = WrapAngle(turnStartYaw_ + WrapAngle(turnTargetYaw_ - turnStartYaw_) * (1.0f - remaining));
	}

	if (blendElapsed_ < blendDuration_ && blendFromPose_.size() == targetPose_.size()) {
		blendElapsed_ += dt;
		SkeletonPose::Blend(blendFromPose_, targetPose_, SmoothStep(0.0f, blendDuration_, blendElapsed_), pose_);
	}
	else {
		pose_ = targetPose_;
	}
	SkeletonPose::Apply(*data.model, pose_);
}

void Boss::UpdateWorldTransform(const PalaceStage& palace) {
	const struct Transform& base = palace.GetTransform();
	worldTransform_.scale = Mul(base.scale, bodyScale_);
	// 呼吸と、力が満ちたときの膨らみ。横へ大きく、縦へは控えめに膨らませる
	const float breath = IsAwakened() ? 0.014f * std::sin(time_ * 2.1f) : 0.007f * std::sin(time_ * 2.6f);
	const float swell = std::max(glow_ - 2.0f, 0.0f) * 0.018f * (1.0f + 0.5f * std::sin(time_ * 18.0f));
	worldTransform_.scale.x *= 1.0f + breath + swell;
	worldTransform_.scale.y *= 1.0f + (breath + swell) * 0.5f;
	worldTransform_.scale.z *= 1.0f + breath + swell;
	worldTransform_.rotate = { base.rotate.x, base.rotate.y + yaw_, base.rotate.z };
	worldTransform_.translate = CanalToWorld(position_);
	worldMatrix_ = MakeAffineMatrix(worldTransform_.scale, worldTransform_.rotate, worldTransform_.translate);
}

Vector3 Boss::CanalToWorld(const Vector3& position) const {
	return ::Transform(position, canalToWorld_);
}

Vector3 Boss::OnWater(const Vector3& worldPosition) const {
	return { worldPosition.x, CanalToWorld({ position_.x, kWaterHeight, position_.z }).y, worldPosition.z };
}

Vector3 Boss::JointPosition(int32_t joint, float alongBone) const {
	const Model* model = Current().model.get();
	if (!model || joint < 0 || static_cast<size_t>(joint) >= model->skeleton.joints.size()) {
		return CanalToWorld(position_);
	}
	const Matrix4x4& m = model->skeleton.joints[joint].skeletonSpaceMatrix;
	return ::Transform({
		m.m[3][0] + m.m[1][0] * alongBone,
		m.m[3][1] + m.m[1][1] * alongBone,
		m.m[3][2] + m.m[1][2] * alongBone
		}, worldMatrix_);
}

Vector3 Boss::PalmPosition(int side) const {
	return JointPosition(Current().palm[side], IsAwakened() ? 14.0f : 7.0f);
}

std::vector<Boss::HitCapsule> Boss::GetHitCapsules() const {
	const FormData& data = Current();
	const BodySize& size = kBodySizes[static_cast<size_t>(form_)];
	const float scale = worldTransform_.scale.x;
	const Vector3 head = JointPosition(data.head, size.headUp);
	const Vector3 chest = JointPosition(data.chest);
	const Vector3 hips = JointPosition(data.hips);
	// 頭を先に調べ、首の近くに当たったときは頭を優先する
	std::vector<HitCapsule> capsules = {
		{ head, head, size.headRadius * scale, true },
		{ chest, Mix(chest, head, 0.35f), size.chestRadius * scale, false },
		{ chest, hips, std::max(size.chestRadius, size.hipsRadius) * scale, false }
	};
	for (int side = 0; side < 2; ++side) {
		if (data.upperArm[side] >= 0 && data.forearm[side] >= 0) {
			const Vector3 elbow = JointPosition(data.forearm[side]);
			capsules.push_back({ JointPosition(data.upperArm[side]), elbow, size.armRadius * scale, false });
			capsules.push_back({ elbow, PalmPosition(side), size.armRadius * 1.2f * scale, false });
		}
		if (data.thigh[side] >= 0 && data.shin[side] >= 0 && data.foot[side] >= 0) {
			const Vector3 knee = JointPosition(data.shin[side]);
			capsules.push_back({ JointPosition(data.thigh[side]), knee, size.legRadius * scale, false });
			capsules.push_back({ knee, JointPosition(data.foot[side]), size.legRadius * scale, false });
		}
	}
	return capsules;
}

bool Boss::IsVulnerable() const {
	// 沈んでいる間と登場中は触れない
	return Current().model && action_ != BossAction::Hidden && action_ != BossAction::Appear && action_ != BossAction::AwakenSink
		&& action_ != BossAction::AwakenRise && action_ != BossAction::Death;
}

std::vector<Boss::WeakPoint> Boss::GetWeakPoints() const {
	if (!IsVulnerable()) { return {}; }
	const std::vector<HitSphere> spheres = GetHitSpheres();
	return {
		{ spheres[0].center, spheres[0].radius, true },
		{ spheres[1].center, spheres[1].radius, false }
	};
}

Boss::Framing Boss::GetFraming() const {
	const BodySize& size = kBodySizes[static_cast<size_t>(form_)];
	const float scale = worldTransform_.scale.y;
	const Vector3 hips = JointPosition(Current().hips);
	const Vector3 water = OnWater(hips);
	// 沈んでいる間は立ったときの位置を、跳んでいる間は体を追う
	constexpr float kHipsHeight = 62.0f;
	const float lift = std::max(hips.y - water.y - kHipsHeight * scale, 0.0f);
	return { { hips.x, water.y + size.height * 0.5f * scale + lift, hips.z }, size.frameRadius * scale, size.height * 0.5f * scale, worldTransform_.rotate.y };
}

void Boss::DrawHitAreas() const {
	auto* debugDraw = DebugDraw::GetInstance();
	for (const HitCapsule& capsule : GetHitCapsules()) {
		const Vector4 color = capsule.isHead ? Vector4{ 1.0f, 0.35f, 0.2f, 1.0f } : Vector4{ 0.3f, 0.9f, 1.0f, 1.0f };
		debugDraw->DrawSphere(capsule.a, capsule.radius, color);
		debugDraw->DrawSphere(capsule.b, capsule.radius, color);
		debugDraw->DrawLine(capsule.a, capsule.b, color);
	}
}

std::vector<Boss::HitSphere> Boss::GetHitSpheres() const {
	const BodySize& size = kBodySizes[static_cast<size_t>(form_)];
	const float scale = worldTransform_.scale.x;
	return {
		{ JointPosition(Current().head, size.headUp), size.headRadius * scale, true },
		{ JointPosition(Current().chest), size.chestRadius * scale, false },
		{ JointPosition(Current().hips), size.hipsRadius * scale, false }
	};
}

bool Boss::RaycastBody(const Vector3& from, const Vector3& to, float& outT) const {
	if (!Current().model || action_ == BossAction::Hidden) { return false; }
	const Vector3 ray = Sub(to, from);
	const float a = Dot(ray, ray);
	if (a < 1e-6f) { return false; }
	bool hit = false;
	for (const HitSphere& sphere : GetHitSpheres()) {
		const Vector3 rel = Sub(from, sphere.center);
		const float c = Dot(rel, rel) - sphere.radius * sphere.radius;
		if (c <= 0.0f) { continue; } // 中から始まる線は遮らない
		const float b = Dot(rel, ray);
		const float discriminant = b * b - a * c;
		if (discriminant < 0.0f) { continue; }
		const float t = (-b - std::sqrt(discriminant)) / a;
		if (t >= 0.0f && t <= 1.0f && (!hit || t < outT)) {
			outT = t;
			hit = true;
		}
	}
	return hit;
}

// ---------------------------------------------------------
// 攻撃
// ---------------------------------------------------------
Vector3 Boss::EnergyColor() const {
	return IsAwakened() ? Vector3{ 1.0f, 0.05f, 0.13f } : Vector3{ 1.0f, 0.30f, 0.07f };
}

void Boss::AddShake(const UpdateContext& context, const Vector3& position, float strength) const {
	const float distance = Length(Sub(context.player.GetPosition(), position));
	context.camera.AddShake(strength / (1.0f + distance / unit_ * 0.06f));
}

bool Boss::DamagePlayer(float damage, const Vector3& from, const UpdateContext& context) {
	if (!context.isFighting) { return false; }
	const Vector3 position = context.player.GetPosition();
	const Vector3 away = Normalize({ position.x - from.x, 0.0f, position.z - from.z }, { 0.0f, 0.0f, -1.0f });
	if (!context.player.TakeDamage(damage, Mul({ away.x * 9.0f, 6.5f, away.z * 9.0f }, speedUnit_))) { return false; }
	Emit(EffectType::Sparks, Add(position, { 0.0f, 0.6f, 0.0f }), 0.6f, EnergyColor());
	context.camera.AddShake(0.5f);
	return true;
}

void Boss::Slam(const Vector3& center, float radius, float damage, float power, const UpdateContext& context) {
	auto* environment = SceneEnvironment::GetInstance();
	const Vector3 impact = OnWater(center);
	const Vector3 energy = EnergyColor();
	Emit(EffectType::WaterColumn, impact, power * unit_);
	Emit(EffectType::Dust, impact, 0.9f * power * unit_, environment->IsDesertAt(impact) ? kSandDust : kWaterMist, 0.0f, environment->IsDesertAt(impact) ? 0.9f : 0.3f);
	Emit(EffectType::Sparks, Add(impact, { 0.0f, 0.3f, 0.0f }), 1.2f * power * unit_, energy, 0.0f, 1.0f, kUp);
	Emit(EffectType::Flash, Add(impact, { 0.0f, 0.3f, 0.0f }), 1.8f * power * unit_, energy);
	environment->AddShockwave(impact, power * 0.8f, 7.0f * speedUnit_, 10.0f * power * unit_, 0.7f * unit_);
	environment->AddLight(Add(impact, { 0.0f, 0.8f * unit_, 0.0f }), 11.0f * power * unit_, Mul(energy, 4.5f), 0.45f);
	AddShake(context, impact, 0.6f * power);
	handSplashWait_[0] = handSplashWait_[1] = 0.5f;

	const Vector3 rel = Sub(context.player.GetPosition(), impact);
	if (LengthXZ(rel) < radius && rel.y < 1.6f * unit_) { DamagePlayer(damage, impact, context); }
}

void Boss::EmitDamageWave(const Vector3& center, float maxRadius, float speed, float damage, float height) {
	speed *= speedUnit_;
	damageWaves_.push_back({ center, 0.0f, speed, maxRadius, damage, false });
	Emit(EffectType::WaterWall, center, height, EnergyColor(), 0.0f, 1.0f, { speed, maxRadius, 0.0f });
	SceneEnvironment::GetInstance()->AddShockwave(center, 1.0f, speed, maxRadius, 0.6f * unit_);
}

void Boss::UpdateDamageWaves(float dt, const UpdateContext& context) {
	for (DamageWave& wave : damageWaves_) {
		wave.radius += wave.speed * dt;
		const Vector3 rel = Sub(context.player.GetPosition(), wave.center);
		const float halfWidth = 0.55f * speedUnit_; // 輪の通り過ぎる時間を、どの大きさでも同じにする
		const float safeHeight = 0.75f * unit_;     // 足がこの高さより上ならジャンプで避けたとみなす
		if (!wave.hasHit && std::abs(LengthXZ(rel) - wave.radius) < halfWidth && rel.y < safeHeight && rel.y > -1.0f * unit_) {
			wave.hasHit = DamagePlayer(wave.damage, wave.center, context);
		}
	}
	std::erase_if(damageWaves_, [](const DamageWave& wave) { return wave.radius >= wave.maxRadius; });
}

void Boss::FireProjectiles(const UpdateContext& context) {
	const float shotSpeed = 11.0f * speedUnit_;
	constexpr float kSpread = 0.24f; // 覚醒後は左右にも1発ずつ撃つ
	const Vector3 muzzle = PalmPosition(1);
	const Vector3 energy = EnergyColor();
	const Vector3 target = Add(context.player.GetPosition(), { 0.0f, 0.6f, 0.0f });
	const Vector3 forward = { std::sin(worldTransform_.rotate.y), 0.0f, std::cos(worldTransform_.rotate.y) };
	Vector3 direction = Normalize(Sub(target, muzzle), forward);
	if (Dot(direction, forward) < 0.3f) { direction = forward; } // 真後ろへは撃たない

	const int sideShots = IsAwakened() ? 1 : 0;
	for (int i = -sideShots; i <= sideShots; ++i) {
		const float s = std::sin(kSpread * i), c = std::cos(kSpread * i);
		const Vector3 velocity = Mul({ direction.x * c + direction.z * s, direction.y, direction.z * c - direction.x * s }, shotSpeed);
		projectiles_.push_back({
			muzzle, velocity, 0.0f,
			Emit(EffectType::Orb, muzzle, 0.42f * unit_, energy, 10.0f),
			Emit(EffectType::Trail, muzzle, 0.55f * unit_, energy, 10.0f, 1.0f, velocity)
			});
	}
	Emit(EffectType::Flash, muzzle, 2.0f * unit_, energy);
	Emit(EffectType::Sparks, muzzle, 1.0f * unit_, energy, 0.0f, 1.0f, direction);
	SceneEnvironment::GetInstance()->AddLight(muzzle, 12.0f * unit_, Mul(energy, 5.0f), 0.3f);
	AddShake(context, muzzle, 0.35f);
}

void Boss::UpdateProjectiles(float dt, const UpdateContext& context) {
	constexpr float kHomingTime = 1.3f;
	constexpr float kHomingRate = 1.1f; // rad/s
	const float lifeTime = 5.0f * speedUnit_; // 宮殿が大きいほど遠くまで飛ばす
	const float hitRadius = 0.43f + 0.42f * unit_; // プレイヤーの体 + 弾の大きさ
	auto* environment = SceneEnvironment::GetInstance();
	auto* effects = EffectRenderer::GetInstance();
	const Vector3 target = Add(context.player.GetPosition(), { 0.0f, 0.6f, 0.0f });
	const float waterY = OnWater(target).y;

	for (Projectile& shot : projectiles_) {
		shot.age += dt;
		if (shot.age < kHomingTime) {
			const float speed = Length(shot.velocity);
			const Vector3 current = Mul(shot.velocity, 1.0f / speed);
			const Vector3 wanted = Normalize(Sub(target, shot.position), current);
			const float angle = std::acos(std::clamp(Dot(current, wanted), -1.0f, 1.0f));
			if (angle > 1e-3f) {
				shot.velocity = Mul(Normalize(Mix(current, wanted, std::min(kHomingRate * dt / angle, 1.0f)), current), speed);
			}
		}
		const Vector3 next = Add(shot.position, Mul(shot.velocity, dt));
		float t = 0.0f;
		bool hasHit = shot.age > lifeTime;
		if (context.palace.GetCollision().Raycast(shot.position, next, t)) {
			shot.position = Mix(shot.position, next, t * 0.9f);
			hasHit = true;
		}
		else {
			shot.position = next;
		}
		if (shot.position.y < waterY + 0.1f) {
			shot.position.y = waterY + 0.1f;
			hasHit = true;
		}
		if (context.isFighting && Length(Sub(shot.position, target)) < hitRadius) {
			hasHit = DamagePlayer(12.0f, Sub(shot.position, shot.velocity), context) || hasHit;
		}

		effects->Move(shot.orbEffect, shot.position);
		effects->Move(shot.trailEffect, shot.position, shot.velocity);
		if (hasHit) {
			effects->Stop(shot.orbEffect);
			effects->Stop(shot.trailEffect);
			Explode(shot.position, context);
			shot.age = -1.0f; // 消す印
		}
		else {
			environment->AddLight(shot.position, 7.0f * unit_, Mul(EnergyColor(), 3.2f));
		}
	}
	std::erase_if(projectiles_, [](const Projectile& shot) { return shot.age < 0.0f; });
}

void Boss::Explode(const Vector3& position, const UpdateContext& context) {
	auto* environment = SceneEnvironment::GetInstance();
	const Vector3 energy = EnergyColor();
	Emit(EffectType::Flash, position, 2.4f * unit_, energy);
	Emit(EffectType::Sparks, position, 1.3f * unit_, energy);
	Emit(EffectType::Dust, position, 0.55f * unit_, { 0.25f, 0.20f, 0.20f }, 0.0f, 0.8f);
	environment->AddLight(position, 11.0f * unit_, Mul(energy, 5.5f), 0.4f);
	const Vector3 water = OnWater(position);
	if (position.y - water.y < 0.8f * unit_) {
		Emit(EffectType::WaterColumn, water, 0.55f * unit_);
		environment->AddShockwave(water, 0.7f, 5.0f * speedUnit_, 6.0f * unit_, 0.45f * unit_);
	}
	AddShake(context, position, 0.45f);
}

// ---------------------------------------------------------
// プレイヤーとの接触
// ---------------------------------------------------------
void Boss::UpdatePlayerContact(float dt, const UpdateContext& context) {
	if (!context.isFighting || dt <= 0.0f || action_ == BossAction::Death) { return; }
	Player& player = context.player;
	const Vector3 position = player.GetPosition();
	const Vector3 body = Add(position, { 0.0f, 0.55f, 0.0f });
	const Vector3 previousBody = previousPlayerBody_;
	previousPlayerBody_ = body;

	const bool isVulnerable = IsVulnerable();
	if (player.IsDashing() && isVulnerable) {
		// 体の大きさに、毛の厚みと狙いの甘さを許す余白を足す。余白も宮殿の大きさに合わせる
		const float margin = 0.25f + 0.35f * unit_;
		const Vector3 path = Sub(body, previousBody);
		const bool isContinuous = Length(path) < 3.0f * unit_; // 瞬間移動した直後は今の位置だけ調べる
		const int steps = isContinuous ? std::clamp(static_cast<int>(Length(path) / (0.3f * unit_)) + 1, 1, 8) : 1;
		const std::vector<HitCapsule> capsules = GetHitCapsules();
		for (int i = 1; i <= steps; ++i) {
			const Vector3 point = isContinuous ? Add(previousBody, Mul(path, static_cast<float>(i) / steps)) : body;
			for (const HitCapsule& capsule : capsules) {
				const Vector3 axis = Sub(capsule.b, capsule.a);
				const float t = std::clamp(Dot(Sub(point, capsule.a), axis) / std::max(Dot(axis, axis), 1e-6f), 0.0f, 1.0f);
				const Vector3 nearest = Add(capsule.a, Mul(axis, t));
				const Vector3 rel = Sub(point, nearest);
				if (Length(rel) > capsule.radius + margin) { continue; }
				const Vector3 direction = Normalize(rel, kUp);
				TakeHit(capsule.isHead, Add(nearest, Mul(direction, capsule.radius)), direction, context);
				const Vector3 away = Normalize({ direction.x, 0.0f, direction.z }, { 0.0f, 0.0f, -1.0f });
				player.BounceBack(Mul({ away.x * 10.0f, 7.5f, away.z * 10.0f }, speedUnit_));
				return;
			}
		}
	}

	// 体にめり込んだら外へ押し出す
	if (!isVulnerable || player.IsUsingTreeSkill() || player.IsProtected()) { return; }
	const BodySize& size = kBodySizes[static_cast<size_t>(form_)];
	const float scale = worldTransform_.scale.x;
	const Vector3 foot = OnWater(JointPosition(Current().hips));
	const Vector3 rel = Sub(position, foot);
	const float distance = LengthXZ(rel);
	const float limit = size.pushRadius * scale + 0.3f;
	const float bottom = (JointPosition(Current().hips).y - foot.y) - size.hipsRadius * 1.6f * scale; // ジャンプ中は足の下をくぐれる
	if (distance < limit && rel.y < size.height * scale && rel.y + 1.0f > bottom) {
		const Vector3 away = (distance > 1e-3f) ? Vector3{ rel.x / distance, 0.0f, rel.z / distance } : Vector3{ 0.0f, 0.0f, -1.0f };
		player.Push(Mul(away, std::min(limit - distance, 8.0f * speedUnit_ * dt)));
	}
}

void Boss::TakeHit(bool isHead, const Vector3& hitPosition, const Vector3& direction, const UpdateContext& context) {
	constexpr float kHeadDamage = 16.0f;
	constexpr float kChestDamage = 10.0f;
	hp_ = std::max(hp_ - (isHead ? kHeadDamage : kChestDamage), 0.0f);
	flash_ = 0.45f;
	++hitSerial_;
	Emit(EffectType::Cotton, hitPosition, 1.2f * unit_, kCottonColor, 0.0f, 1.0f, direction);
	Emit(EffectType::Sparks, hitPosition, 1.0f * unit_, { 0.55f, 1.0f, 0.45f }, 0.0f, 1.0f, direction);
	Emit(EffectType::Flash, hitPosition, 0.9f * unit_, { 0.40f, 0.75f, 0.30f });
	SceneEnvironment::GetInstance()->AddLight(hitPosition, 9.0f * unit_, { 1.2f, 2.4f, 1.0f }, 0.35f);
	context.camera.AddShake(isHead ? 0.8f : 0.55f);
	blur_ = std::max(blur_, 0.06f);
	DebugConsole::LogInfo(std::format("Boss hit ({}): HP {:.0f}", isHead ? "head" : "chest", hp_));

	if (hp_ <= 0.0f) {
		SceneEnvironment::GetInstance()->StopSandstorm();
		StartAction(BossAction::Death);
		return;
	}
	if (!IsAwakened() && hp_ <= kAwakenHp) { isAwakenPending_ = true; }

	// 大技の途中では怯まない。弾を撃つ前なら当てて止められる
	const bool canStagger = action_ == BossAction::Idle || action_ == BossAction::Turn
		|| action_ == BossAction::HitHead || action_ == BossAction::HitChest
		|| (action_ == BossAction::AttackPalmShot && actionTime_ < 1.1f);
	if (canStagger) { StartAction(isHead ? BossAction::HitHead : BossAction::HitChest); }
}

// ---------------------------------------------------------
// 演出
// ---------------------------------------------------------
void Boss::RestoreForest(const Vector3& center) {
	auto* environment = SceneEnvironment::GetInstance();
	if (!environment->IsDesert()) { return; }
	environment->RestoreForest(center);
	environment->StopSandstorm();
	desertCooldown_ = std::max(desertCooldown_, 18.0f);
}

void Boss::StopActionEffects() {
	for (const uint32_t id : actionEffects_) { EffectRenderer::GetInstance()->Stop(id); }
	actionEffects_.clear();
	chargeEffect_ = 0;
	chargeOrbEffect_ = 0;
	whirlpool_ = 0.0f;
}

void Boss::UpdateWaterContacts(float dt) {
	auto* environment = SceneEnvironment::GetInstance();
	const Vector3 body = OnWater(JointPosition(Current().hips));
	const float scale = worldTransform_.scale.x;
	const bool isBodyInWater = JointPosition(Current().head).y > body.y; // 頭まで沈んだら体の輪を消す

	environment->SetWaterContact(0, body, 54.0f * scale, (IsAwakened() && isBodyInWater) ? 1.0f : 0.0f);
	for (int side = 0; side < 2; ++side) {
		const Vector3 foot = JointPosition(Current().foot[side], 8.0f);
		const bool isFootInWater = !IsAwakened() && isBodyInWater && foot.y - body.y < 14.0f * scale;
		const Vector3 palm = PalmPosition(side);
		const float height = (palm.y - body.y) / scale;
		if (IsAwakened()) {
			const float touch = 1.0f - SmoothStep(14.0f, 26.0f, std::abs(height));
			environment->SetWaterContact(1 + side, OnWater(palm), 27.0f * scale, touch);
		}
		else {
			environment->SetWaterContact(1 + side, OnWater(foot), 19.0f * scale, isFootInWater ? 1.0f : 0.0f);
		}

		// 手が水面へ勢いよく入ったら水しぶきを上げる
		handSplashWait_[side] = std::max(handSplashWait_[side] - dt, 0.0f);
		const float touchHeight = IsAwakened() ? 13.0f : 10.0f;
		const float fallSpeed = (dt > 1e-5f) ? (handHeight_[side] - height) * scale / dt : 0.0f;
		if (handHeight_[side] > touchHeight && height <= touchHeight && fallSpeed > 1.5f * unit_ && handSplashWait_[side] <= 0.0f) {
			handSplashWait_[side] = 0.5f;
			const float power = std::clamp(fallSpeed / unit_ * 0.06f, 0.2f, 0.8f);
			Emit(EffectType::WaterColumn, OnWater(palm), power * unit_);
			environment->AddRipple(OnWater(palm), 1.5f);
		}
		handHeight_[side] = height;
	}

	// 立っているだけでも、足元や手の周りからゆっくり波が広がる
	rippleTimer_ -= dt;
	if (rippleTimer_ <= 0.0f && isBodyInWater) {
		rippleTimer_ = 0.9f;
		environment->AddRipple(body, 0.8f);
	}
}

void Boss::UpdatePresentation(float dt, float realDt) {
	auto* environment = SceneEnvironment::GetInstance();
	flash_ *= std::exp(-7.0f * dt);
	environment->SetWhirlpool(OnWater(CanalToWorld(position_)), 6.5f * unit_, whirlpool_);

	// 覚醒後は目の光が周りを赤く照らす
	if (IsAwakened() && action_ != BossAction::Hidden && dissolve_ < 0.5f) {
		const Vector3 forward = { std::sin(worldTransform_.rotate.y), 0.0f, std::cos(worldTransform_.rotate.y) };
		const Vector3 face = Add(JointPosition(Current().head, 25.0f), Mul(forward, 46.0f * worldTransform_.scale.x));
		if (face.y > OnWater(face).y) {
			environment->AddLight(face, 6.0f * unit_, Mul({ 1.0f, 0.16f, 0.14f }, 0.22f * glow_));
		}
	}

	if (Model* model = Current().model.get()) {
		for (auto& inst : model->instances) {
			if (!inst.materialData) { continue; }
			inst.materialData->glow = glow_;
			inst.materialData->flash = flash_;
			inst.materialData->dissolve = dissolve_;
		}
	}

	// 画面のにじみ。Inspector で決めた値を壊さないよう、足した分だけを管理する
	blur_ *= std::exp(-5.0f * realDt);
	if (blur_ < 0.001f) { blur_ = 0.0f; }
	PostProcessManager::GetInstance()->GetParams().radialBlurStrength += blur_ - appliedBlur_;
	appliedBlur_ = blur_;
}

void Boss::Draw(const Matrix4x4& viewMatrix, const Matrix4x4& projectionMatrix, const Vector3& cameraPosition) {
	if (action_ == BossAction::Hidden || !Current().model) { return; }
	ModelDraw::Draw(Current().model.get(), worldTransform_, viewMatrix, projectionMatrix, cameraPosition);
}

void Boss::DrawImGui() {
#ifdef USE_IMGUI
	if (!Current().model) {
		ImGui::TextDisabled("Boss model is not loaded.");
		return;
	}
	ImGui::Text("Form: %s | Action: %s (%.2fs)",
		IsAwakened() ? "Awakened" : "Normal",
		kActionInfos[static_cast<size_t>(action_)].label,
		actionTime_);
	ImGui::SliderFloat("HP", &hp_, 1.0f, kMaxHp, "%.0f");
	ImGui::Checkbox("AI (only in Player Camera)", &isAiEnabled_);
	if (ImGui::Button("Restart Fight (B)")) { Restart(); }
	ImGui::SameLine();
	if (ImGui::Button(IsAwakened() ? "Switch to Normal" : "Switch to Awakened")) {
		ChangeForm(IsAwakened() ? BossForm::Normal : BossForm::Awakened);
		BeginAction(BossAction::Idle, 0.0f);
		dissolve_ = 0.0f;
	}

	ImGui::SeparatorText("Play Action");
	int column = 0;
	for (size_t i = static_cast<size_t>(BossAction::Appear); i < static_cast<size_t>(BossAction::Count); ++i) {
		if (!Current().clips[i]) { continue; }
		if (column++ % 3 != 0) { ImGui::SameLine(); }
		if (ImGui::Button(kActionInfos[i].label, ImVec2(96.0f, 0.0f))) { StartAction(static_cast<BossAction>(i)); }
	}

	ImGui::SeparatorText("Placement (palace model units)");
	Vector3 position = position_;
	if (ImGui::DragFloat3("Position", &position.x, 1.0f)) { MoveWithinCanal(position); }
	ImGui::SliderAngle("Yaw", &yaw_, -180.0f, 180.0f);
	ImGui::SliderFloat("Body Scale", &bodyScale_, 0.5f, 1.5f, "%.2f");
	ImGui::Checkbox("Show Hit Areas", &showHitAreas_);
	ImGui::TextDisabled("Hit areas and distances scale x%.2f with the palace", unit_);

	ImGui::SeparatorText("Environment");
	auto* environment = SceneEnvironment::GetInstance();
	const Vector3 center = OnWater(CanalToWorld(position_));
	if (ImGui::Button("Spread Desert")) { environment->StartDesert(center); }
	ImGui::SameLine();
	if (ImGui::Button("Restore Forest")) { RestoreForest(center); }
#endif
}
