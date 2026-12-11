#pragma once
#include "Engine/Base/BaseScene.h"
#include "Engine/Base/BaseTransition.h"
#include "Engine/Base/AbstractSceneFactory.h"
#include <memory>
#include <string>

// シーン管理(エンジン層・Singleton)
// 実行中シーンの所有・切り替え・ロード演出・更新・描画を担当する
class SceneManager {
public:
	static SceneManager* GetInstance();

	// 切り替え処理 + ロード演出 + 実行中シーンの更新
	void Update();

	// 実行中シーンの描画 + ロード演出のシーン側オーバーレイ描画
	void Draw();

	// 終了処理(実行中シーン・遷移演出の終了と解放)
	void Finalize();

	// ロード演出付きでシーン切り替えを予約
	void ChangeScene(const std::string& sceneName, const TransitionConfig& config = {});

	// 演出なしで即座にシーン切り替え（起動直後のタイトル表示など）
	void ChangeSceneImmediate(const std::string& sceneName);

	// ロード演出クラスの差し替え（今後ゲーム固有の演出を設定する口）
	void SetTransition(std::unique_ptr<BaseTransition> transition);

	// エンジンコンテキスト登録（ロード中のDockSpace維持・演出リソース初期化用）
	void SetSceneContext(const SceneContext& ctx) { ctx_ = ctx; }

	// シーン工場のsetter(借りるだけ。所有・解放はFramework)
	void SetSceneFactory(AbstractSceneFactory* sceneFactory) { sceneFactory_ = sceneFactory; }

	// 現在シーン遷移中（FadeOut / Loading / FadeIn）か
	bool IsTransitioning() const { return state_.phase != TransitionPhase::None; }
	const TransitionState& GetTransitionState() const { return state_; }

private:
	SceneManager() = default;
	~SceneManager() = default;
	SceneManager(const SceneManager&) = delete;
	SceneManager& operator=(const SceneManager&) = delete;

	void ExecuteImmediateSwitch();
	float GetSafeDeltaTime() const;

private:
	SceneContext ctx_{};
	AbstractSceneFactory* sceneFactory_ = nullptr;

	// 実行中シーンとロード中の次シーン
	std::unique_ptr<BaseScene> scene_;
	std::unique_ptr<BaseScene> nextScene_;

	// ロード演出インスタンス
	std::unique_ptr<BaseTransition> transition_;
	TransitionConfig config_{};
	TransitionState state_{};

	// 遷移管理用内部状態
	std::string pendingSceneName_;
	bool immediateSwitchRequested_ = false;
	bool loadingFrameRendered_ = false;
	bool nextSceneLoaded_ = false;
	float phaseTimer_ = 0.0f;
};