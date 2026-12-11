#include "SceneManager.h"
#include <algorithm>
#include <cassert>

SceneManager* SceneManager::GetInstance()
{
	static SceneManager instance;
	return &instance;
}

void SceneManager::SetTransition(std::unique_ptr<BaseTransition> transition)
{
	if (transition_) {
		if (ctx_.dxCommon) {
			ctx_.dxCommon->WaitForGPU();
		}
		transition_->Finalize();
	}
	transition_ = std::move(transition);
	if (transition_ && ctx_.dxCommon) {
		transition_->Initialize(ctx_);
	}
}

void SceneManager::ChangeScene(const std::string& sceneName, const TransitionConfig& config)
{
	assert(sceneFactory_);

	// すでに遷移中なら二重リクエストを無視
	if (IsTransitioning() || immediateSwitchRequested_) {
		return;
	}

	// 初回起動時（現在シーンなし）または演出未登録時は即時切り替え
	if (!scene_ || !transition_) {
		ChangeSceneImmediate(sceneName);
		return;
	}

	pendingSceneName_ = sceneName;
	config_ = config;
	state_.phase = TransitionPhase::FadeOut;
	state_.phaseProgress = 0.0f;
	state_.loadProgress = 0.0f;
	state_.elapsedTime = 0.0f;
	state_.nextSceneName = sceneName;

	phaseTimer_ = 0.0f;
	loadingFrameRendered_ = false;
	nextSceneLoaded_ = false;

	transition_->OnStart(state_);
}

void SceneManager::ChangeSceneImmediate(const std::string& sceneName)
{
	assert(sceneFactory_);
	pendingSceneName_ = sceneName;
	immediateSwitchRequested_ = true;
}

float SceneManager::GetSafeDeltaTime() const
{
	// 重いロード直後の大きな dt でフェードが一瞬で終わるのを防ぐ
	float dt = 1.0f / 60.0f;
#ifdef USE_IMGUI
	if (ImGui::GetCurrentContext() != nullptr) {
		float ioDt = ImGui::GetIO().DeltaTime;
		if (ioDt > 0.0f) {
			dt = std::clamp(ioDt, 0.0f, 1.0f / 30.0f);
		}
	}
#endif
	return dt;
}

void SceneManager::ExecuteImmediateSwitch()
{
	if (scene_) {
		scene_->WaitForGPU();
		scene_->Finalize();
		scene_.reset();
	}

	nextScene_ = sceneFactory_->CreateScene(pendingSceneName_);
	assert(nextScene_);
	scene_ = std::move(nextScene_);
	scene_->Initialize();

	pendingSceneName_.clear();
	immediateSwitchRequested_ = false;
	state_.phase = TransitionPhase::None;
	state_.phaseProgress = 0.0f;
	state_.loadProgress = 1.0f;
}

void SceneManager::Update()
{
	// 1. 即時切り替え（初回起動など）
	if (immediateSwitchRequested_) {
		ExecuteImmediateSwitch();
	}

	const float dt = GetSafeDeltaTime();

	// ビューポート上にロード演出を重ねるコールバック
	ViewportOverlayCallback overlayDrawer = nullptr;
	if (transition_ && IsTransitioning()) {
		overlayDrawer = [this](const SceneViewportState& vp) {
			transition_->DrawViewportOverlay(vp, state_);
			};
	}

	// 2. 遷移なし（通常フレーム）
	if (!IsTransitioning()) {
		if (scene_) {
			scene_->BeginEditorFrame();
			scene_->OnDrawEditorPanels();
			scene_->Update();
		}
		return;
	}

	// 3. 遷移ステートマシン進行
	state_.elapsedTime += dt;

	switch (state_.phase) {
	case TransitionPhase::FadeOut:
		phaseTimer_ += dt;
		state_.phaseProgress = (config_.fadeOutDuration > 0.0f)
			? std::clamp(phaseTimer_ / config_.fadeOutDuration, 0.0f, 1.0f)
			: 1.0f;

		if (transition_) {
			transition_->Update(state_, dt);
		}

		// 旧シーンを動かしたまま暗転（二重遷移は ChangeScene 側でガード済み）
		if (scene_) {
			scene_->BeginEditorFrame(overlayDrawer);
			scene_->OnDrawEditorPanels();
			scene_->Update();
		}

		if (state_.phaseProgress >= 1.0f) {
			state_.phase = TransitionPhase::Loading;
			state_.phaseProgress = 0.0f;
			state_.loadProgress = 0.0f;
			phaseTimer_ = 0.0f;
			loadingFrameRendered_ = false;
			nextSceneLoaded_ = false;
		}
		break;

	case TransitionPhase::Loading:
		// 1フレーム目はまずロード画面を描画させ、2フレーム目から重い解放・読込を実行する
		if (!loadingFrameRendered_) {
			loadingFrameRendered_ = true;
		}
		else {
			if (!nextScene_) {
				if (scene_) {
					scene_->WaitForGPU();
					scene_->Finalize();
					scene_.reset();
				}
				nextScene_ = sceneFactory_->CreateScene(pendingSceneName_);
				assert(nextScene_);
			}

			if (!nextSceneLoaded_) {
				if (nextScene_->UsesSteppedLoad()) {
					nextSceneLoaded_ = nextScene_->UpdateLoadStep(state_.loadProgress);
				}
				else {
					nextScene_->Initialize();
					state_.loadProgress = 1.0f;
					nextSceneLoaded_ = true;
				}
			}

			// ロード完了後、または分割ロード中は最低表示タイマーを進める
			phaseTimer_ += dt;
		}

		state_.phaseProgress = (config_.minLoadDuration > 0.0f)
			? std::clamp(phaseTimer_ / config_.minLoadDuration, 0.0f, 1.0f)
			: 1.0f;

		if (transition_) {
			transition_->Update(state_, dt);
		}

		// シーン解放中でも DockSpace と Scene ビューポート枠を維持してロード演出を表示
		BaseScene::DrawLoadingEditorFrame(ctx_, overlayDrawer);

		// ロード完了 ＋ 最低表示時間経過で FadeIn へ移行
		if (nextSceneLoaded_ && phaseTimer_ >= config_.minLoadDuration) {
			scene_ = std::move(nextScene_);
			pendingSceneName_.clear();
			state_.phase = TransitionPhase::FadeIn;
			state_.phaseProgress = 0.0f;
			phaseTimer_ = 0.0f;

			// 初回描画前に行列・定数バッファを確定させる
			if (scene_) {
				scene_->Update();
			}
		}
		break;

	case TransitionPhase::FadeIn:
		phaseTimer_ += dt;
		state_.phaseProgress = (config_.fadeInDuration > 0.0f)
			? std::clamp(phaseTimer_ / config_.fadeInDuration, 0.0f, 1.0f)
			: 1.0f;

		if (transition_) {
			transition_->Update(state_, dt);
		}

		if (scene_) {
			scene_->BeginEditorFrame(overlayDrawer);
			scene_->OnDrawEditorPanels();
			scene_->Update();
		}

		if (state_.phaseProgress >= 1.0f) {
			state_.phase = TransitionPhase::None;
			state_.phaseProgress = 0.0f;
		}
		break;

	default:
		break;
	}
}

void SceneManager::Draw()
{
	// Loading 中は未完了シーンを描画せず、演出のシーン側描画だけ実行
	if (state_.phase != TransitionPhase::Loading && scene_) {
		scene_->Draw();
	}

	if (transition_ && IsTransitioning() && ctx_.dxCommon) {
		transition_->DrawSceneOverlay(ctx_.dxCommon->GetCommandList(), state_);
	}
}

void SceneManager::Finalize()
{
	if (ctx_.dxCommon) {
		ctx_.dxCommon->WaitForGPU();
	}

	if (transition_) {
		transition_->Finalize();
		transition_.reset();
	}

	if (scene_) {
		scene_->Finalize();
		scene_.reset();
	}

	if (nextScene_) {
		nextScene_->Finalize();
		nextScene_.reset();
	}

	sceneFactory_ = nullptr;
}