#pragma once
#include "Boss.h"
#include "GameCameraController.h"
#include <array>
#include <cstdint>

class Player;
struct BossScene;

// 演出の進行役。
// - ボスの大技・登場・覚醒・決着をカメラで見せ、その間プレイヤーを止めて無敵にする
// - プレイヤーの技（Skill1・Skill2・突進）の間はボスを止め、終わったら再開させる
// - 突進が命中した瞬間を一瞬だけスローで見せる
class CinematicDirector {
public:
	void Reset();
	// ボスとプレイヤーの更新後に呼ぶ。dt はスローを掛ける前の時間
	void Update(float dt, Boss& boss, Player& player, GameCameraController& camera);

	// ボスの演出中（カメラがプレイヤーへ戻るまで）。プレイヤーは操作できない
	bool IsBossScene() const { return scene_ != nullptr || returnTime_ > 0.0f; }
	// 時間の進む速さ。命中の瞬間だけ遅くなる
	float GetTimeScale() const;
	// 画面の上下の黒帯 (0〜1)
	float GetLetterbox() const { return letterbox_; }
	// 命中の瞬間の光 (0〜1)
	float GetImpact() const;

	void DrawImGui();

private:
	void StartScene(const BossScene& scene);
	void UpdateScene(float dt, const Boss& boss, GameCameraController& camera);
	void EndScene(GameCameraController& camera, float returnDuration);

	const BossScene* scene_ = nullptr;
	const BossScene* slowScene_ = nullptr; // 動きを遅くしている演出。カメラが戻った後も、攻撃が当たる直前まで続ける
	int shotIndex_ = -1;
	uint32_t shotId_ = 0;           // カメラへ渡す通し番号（0 は演出なし）
	uint32_t watchedAction_ = 0;    // 最後に見たボスの動作の番号
	uint32_t watchedHit_ = 0;
	float returnTime_ = 0.0f;       // カメラがプレイヤーへ戻り切るまでの時間
	float impactTime_ = 0.0f;       // 命中してからの時間（負なら命中していない）
	float letterbox_ = 0.0f;
	Vector3 smoothedFocus_ = { 0.0f, 0.0f, 0.0f };
	std::array<float, static_cast<size_t>(BossAction::Count)> cooldowns_{}; // 同じ技の演出が続かないようにする
	bool isBossSceneEnabled_ = true;
};
