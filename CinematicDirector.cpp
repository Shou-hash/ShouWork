#define NOMINMAX
#include "CinematicDirector.h"
#include "Player.h"
#include "Engine/2d/ImGuiManager.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>

// 1つの構図。角度はボスの正面から見た向きで、始まりから終わりへなめらかに変わる
struct BossShot {
	float start;                 // 始める時刻（ボスの動作の秒数）
	float blend;                 // 前の構図から移る秒数。0 ならカットで切り替える
	float yawFrom, yawTo;        // 0: 正面 / 正: ボスから見て左へ回り込む
	float pitchFrom, pitchTo;    // 正: 見下ろす
	float sizeFrom, sizeTo;      // 1 で全身がちょうど入る。小さいほど寄る
	float heightFrom, heightTo;  // 注視点の高さ（0: 体の中心 / 1: 頭の上 / -1: 足元）
};

// 1つの動作を見せる演出
struct BossScene {
	BossAction action;
	float end;                   // この時刻にカメラをプレイヤーへ戻し始める
	float returnDuration;
	float slowStart, slowEnd;    // この時刻の間、ボスの動きを slowSpeed 倍にする
	float slowSpeed;
	float cooldown;              // 同じ演出を次に見せるまでの秒数
	std::span<const BossShot> shots;
};

namespace {
	// 登場: 水面すれすれから頭が出るのを待ち、立ち上がりに合わせて引く
	constexpr BossShot kAppearShots[] = {
		{ 0.0f, 0.6f, 0.55f, 0.30f, 0.06f, 0.04f, 0.95f, 1.00f, -0.55f, -0.30f },
		{ 1.0f, 0.5f, 0.25f, -0.25f, 0.02f, 0.10f, 1.10f, 1.25f, -0.10f, 0.05f },
	};
	// 両手の叩きつけ: 振りかぶりを正面から見上げ、落ちる前にプレイヤーへ戻す
	constexpr BossShot kTwoHandsShots[] = {
		{ 0.0f, 0.35f, 0.45f, 0.15f, 0.10f, -0.02f, 1.20f, 1.05f, 0.00f, 0.25f },
	};
	// 跳躍: 踏み切りを横から、空中の体を見上げて追う
	constexpr BossShot kJumpShots[] = {
		{ 0.0f, 0.35f, 0.80f, 0.45f, 0.12f, 0.00f, 1.25f, 1.15f, -0.15f, 0.10f },
	};
	// 砂漠化: 力を溜める全身 → 顔に寄る → 広がる砂漠を高い所から
	constexpr BossShot kDesertShots[] = {
		{ 0.0f, 0.5f, -0.50f, -0.20f, 0.08f, 0.04f, 1.20f, 1.05f, 0.00f, 0.05f },
		{ 1.05f, 0.0f, 0.65f, 0.40f, -0.06f, -0.02f, 0.72f, 0.60f, 0.40f, 0.45f },
		{ 1.90f, 0.0f, 0.15f, -0.35f, 0.26f, 0.48f, 1.35f, 2.30f, -0.10f, -0.30f },
	};
	// 砂嵐: 低い所から回り込み、渦の中心の体を引いて見せる
	constexpr BossShot kSandstormShots[] = {
		{ 0.0f, 0.5f, -0.95f, -0.25f, 0.05f, 0.02f, 1.10f, 1.00f, 0.00f, 0.15f },
		{ 1.20f, 0.0f, 0.55f, -0.15f, 0.12f, 0.24f, 1.20f, 1.75f, 0.10f, 0.00f },
	};
	// 覚醒（沈む）: 苦しむ体へ寄り、渦に呑まれるのを見下ろす
	constexpr BossShot kAwakenSinkShots[] = {
		{ 0.0f, 0.6f, 0.35f, 0.05f, 0.05f, 0.00f, 1.20f, 0.95f, 0.00f, 0.15f },
		{ 1.30f, 0.0f, -0.55f, -0.30f, 0.02f, 0.05f, 0.66f, 0.60f, 0.40f, 0.20f },
		{ 2.10f, 0.0f, 0.25f, 0.65f, 0.40f, 0.52f, 1.10f, 1.25f, -0.45f, -0.60f },
	};
	// 覚醒（浮上）: 静かな水面 → 噴き上がる巨体 → 咆哮の顔 → 全身
	constexpr BossShot kAwakenRiseShots[] = {
		{ 0.0f, 0.0f, 0.30f, 0.15f, 0.08f, 0.05f, 1.15f, 1.05f, -0.60f, -0.45f },
		{ 1.35f, 0.4f, 0.10f, -0.10f, 0.00f, 0.03f, 1.20f, 1.30f, 0.00f, 0.10f },
		{ 2.30f, 0.0f, -0.35f, -0.20f, -0.04f, -0.02f, 0.85f, 0.72f, 0.25f, 0.35f },
		{ 3.05f, 0.5f, 0.20f, 0.35f, 0.06f, 0.08f, 1.15f, 1.30f, 0.00f, 0.00f },
	};
	constexpr BossShot kVictoryShots[] = {
		{ 0.0f, 0.7f, -0.70f, 0.10f, 0.04f, -0.02f, 1.15f, 1.05f, 0.05f, 0.15f },
		{ 1.80f, 0.6f, 0.10f, 0.60f, 0.06f, 0.12f, 1.05f, 1.35f, 0.10f, 0.00f },
	};
	// 決着: 裂ける胸元 → 回り込む全身 → 立ち昇る光を引いて見送る
	constexpr BossShot kDeathShots[] = {
		{ 0.0f, 0.35f, 0.40f, 0.20f, 0.00f, 0.03f, 0.75f, 0.90f, 0.30f, 0.20f },
		{ 1.30f, 0.5f, 0.10f, -0.55f, 0.05f, 0.12f, 1.10f, 1.20f, 0.00f, -0.05f },
		{ 3.00f, 0.0f, 0.45f, 0.70f, 0.14f, 0.05f, 1.25f, 1.65f, 0.00f, 0.20f },
	};

	// 両手と跳躍は、避ける時間を残すため当たる前（1.22秒・1.42秒）に戻し、その間の動きを遅くする
	constexpr BossScene kScenes[] = {
		{ BossAction::Appear,         2.75f, 0.7f, 0.0f, 0.0f, 1.0f, 0.0f, kAppearShots },
		{ BossAction::AttackTwoHands, 0.70f, 0.45f, 0.30f, 1.15f, 0.42f, 9.0f, kTwoHandsShots },
		{ BossAction::Jump,           0.88f, 0.45f, 0.55f, 1.35f, 0.42f, 9.0f, kJumpShots },
		{ BossAction::SkillDesert,    3.15f, 0.7f, 1.95f, 2.15f, 0.45f, 0.0f, kDesertShots },
		{ BossAction::SkillSandstorm, 2.75f, 0.7f, 0.0f, 0.0f, 1.0f, 0.0f, kSandstormShots },
		{ BossAction::AwakenSink,     100.0f, 0.7f, 0.0f, 0.0f, 1.0f, 0.0f, kAwakenSinkShots }, // そのまま浮上の演出へつなぐ
		{ BossAction::AwakenRise,     3.75f, 0.8f, 2.30f, 2.70f, 0.55f, 0.0f, kAwakenRiseShots },
		{ BossAction::Victory,        3.30f, 0.8f, 0.0f, 0.0f, 1.0f, 0.0f, kVictoryShots },
		{ BossAction::Death,          4.60f, 0.9f, 0.05f, 0.45f, 0.35f, 0.0f, kDeathShots },
	};

	constexpr float kImpactDuration = 0.55f; // 命中のスローが終わるまで

	float SmoothStep(float t) {
		const float x = std::clamp(t, 0.0f, 1.0f);
		return x * x * (3.0f - 2.0f * x);
	}
}

void CinematicDirector::Reset() {
	scene_ = nullptr;
	slowScene_ = nullptr;
	shotIndex_ = -1;
	returnTime_ = 0.0f;
	impactTime_ = -1.0f;
	letterbox_ = 0.0f;
	cooldowns_ = {};
}

void CinematicDirector::Update(float dt, Boss& boss, Player& player, GameCameraController& camera) {
	const bool isPlaying = camera.IsPlayerControlMode();
	for (float& cooldown : cooldowns_) { cooldown = std::max(cooldown - dt, 0.0f); }
	returnTime_ = std::max(returnTime_ - dt, 0.0f);

	// 突進が当たったら、時間を一瞬だけ引き延ばす
	if (boss.GetHitSerial() != watchedHit_) {
		watchedHit_ = boss.GetHitSerial();
		if (isPlaying) {
			impactTime_ = 0.0f;
			camera.AddFovKick(-0.14f);
		}
	}
	if (impactTime_ >= 0.0f) {
		impactTime_ += dt;
		if (impactTime_ > kImpactDuration) { impactTime_ = -1.0f; }
	}

	// 新しい動作が始まったら、対応する演出を探す
	if (boss.GetActionSerial() != watchedAction_) {
		watchedAction_ = boss.GetActionSerial();
		slowScene_ = nullptr;
		const BossScene* next = nullptr;
		for (const BossScene& scene : kScenes) {
			if (scene.action == boss.GetAction() && cooldowns_[static_cast<size_t>(scene.action)] <= 0.0f) { next = &scene; }
		}
		if (next && isPlaying && isBossSceneEnabled_) {
			StartScene(*next);
		}
		else if (scene_) {
			EndScene(camera, 0.7f);
		}
	}
	if (scene_ && !isPlaying) {
		scene_ = nullptr;
		slowScene_ = nullptr;
		returnTime_ = 0.0f;
		boss.SetActionSpeed(1.0f);
	}
	if (slowScene_) {
		const float time = boss.GetActionTime();
		boss.SetActionSpeed((time >= slowScene_->slowStart && time < slowScene_->slowEnd) ? slowScene_->slowSpeed : 1.0f);
	}
	if (scene_) { UpdateScene(dt, boss, camera); }

	// 演出の間と、操作が戻った直後は無敵にする
	if (isPlaying) {
		if (IsBossScene()) { player.Protect(0.12f); }
		if (player.IsInSkillScene()) { player.Protect(0.45f); }
	}

	const float letterboxTarget = scene_ ? 1.0f : (isPlaying && player.IsInSkillScene() ? 0.55f : 0.0f);
	letterbox_ += (letterboxTarget - letterbox_) * (1.0f - std::exp(-7.0f * dt));
	if (letterbox_ < 0.002f) { letterbox_ = 0.0f; }
}

void CinematicDirector::StartScene(const BossScene& scene) {
	scene_ = &scene;
	slowScene_ = &scene;
	shotIndex_ = -1;
	returnTime_ = 0.0f;
	cooldowns_[static_cast<size_t>(scene.action)] = scene.cooldown;
}

void CinematicDirector::EndScene(GameCameraController& camera, float returnDuration) {
	scene_ = nullptr;
	returnTime_ = returnDuration;
	camera.EndCinematic(returnDuration);
}

void CinematicDirector::UpdateScene(float dt, const Boss& boss, GameCameraController& camera) {
	const BossScene& scene = *scene_;
	const float time = boss.GetActionTime();
	if (time >= scene.end) {
		EndScene(camera, scene.returnDuration);
		return;
	}

	int index = 0;
	while (index + 1 < static_cast<int>(scene.shots.size()) && time >= scene.shots[index + 1].start) { ++index; }
	const BossShot& shot = scene.shots[index];
	const Boss::Framing framing = boss.GetFraming();
	if (index != shotIndex_) {
		shotIndex_ = index;
		shotId_ = std::max(shotId_ + 1, 1u);
		if (shot.blend <= 0.0f || index == 0) { smoothedFocus_ = framing.center; }
	}
	const float shotEnd = (index + 1 < static_cast<int>(scene.shots.size())) ? scene.shots[index + 1].start : std::min(scene.end, shot.start + 3.0f);
	const float t = SmoothStep((time - shot.start) / std::max(shotEnd - shot.start, 0.05f));

	// 体の揺れがそのまま画面に出ないよう、中心はならして追う
	const float follow = 1.0f - std::exp(-9.0f * dt);
	smoothedFocus_ = {
		std::lerp(smoothedFocus_.x, framing.center.x, follow),
		std::lerp(smoothedFocus_.y, framing.center.y, follow),
		std::lerp(smoothedFocus_.z, framing.center.z, follow)
	};
	CinematicView view;
	view.focus = smoothedFocus_;
	view.focus.y += framing.radius * std::lerp(shot.heightFrom, shot.heightTo, t);
	view.yaw = framing.yaw + std::numbers::pi_v<float> + std::lerp(shot.yawFrom, shot.yawTo, t);
	view.pitch = std::lerp(shot.pitchFrom, shot.pitchTo, t);
	constexpr float kLetterboxMargin = 1.18f; // 黒帯に隠れる分だけ広く収める
	view.radius = framing.radius * kLetterboxMargin * std::lerp(shot.sizeFrom, shot.sizeTo, t);
	view.bodyCenter = framing.center;
	view.bodyHalfWidth = framing.radius * 0.7f;
	view.bodyHalfHeight = framing.halfHeight;
	camera.PlayCinematic(view, shotId_, shot.blend);
}

float CinematicDirector::GetTimeScale() const {
	if (impactTime_ < 0.0f) { return 1.0f; }
	constexpr float kStop = 0.07f; // ぶつかった瞬間だけほぼ止める
	if (impactTime_ < kStop) { return 0.04f; }
	return std::lerp(0.22f, 1.0f, SmoothStep((impactTime_ - kStop - 0.12f) / (kImpactDuration - kStop - 0.12f)));
}

float CinematicDirector::GetImpact() const {
	return (impactTime_ < 0.0f) ? 0.0f : std::exp(-impactTime_ * 9.0f);
}

void CinematicDirector::DrawImGui() {
#ifdef USE_IMGUI
	ImGui::SeparatorText("Cinematics");
	ImGui::Checkbox("Boss Cinematics", &isBossSceneEnabled_);
	ImGui::TextDisabled("Boss scene: player locked & invincible / Player skill: boss paused");
#endif
}
