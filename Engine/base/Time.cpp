#include "Engine/Base/Time.h"
#include <algorithm>

std::chrono::steady_clock::time_point Time::lastTime_{};
bool Time::initialized_ = false;
float Time::unscaledDeltaTime_ = 1.0f / 60.0f;
float Time::deltaTime_ = 1.0f / 60.0f;
float Time::totalTime_ = 0.0f;
float Time::timeScale_ = 1.0f;
bool Time::isPaused_ = false;
float Time::fps_ = 60.0f;

void Time::Initialize() {
	lastTime_ = std::chrono::steady_clock::now();
	initialized_ = true;
	unscaledDeltaTime_ = 1.0f / 60.0f;
	deltaTime_ = unscaledDeltaTime_;
	totalTime_ = 0.0f;
	timeScale_ = 1.0f;
	isPaused_ = false;
	fps_ = 60.0f;
}

void Time::Update() {
	auto now = std::chrono::steady_clock::now();
	if (!initialized_) {
		lastTime_ = now;
		initialized_ = true;
		unscaledDeltaTime_ = 1.0f / 60.0f;
	}
	else {
		float raw = std::chrono::duration<float>(now - lastTime_).count();
		lastTime_ = now;
		// ウィンドウドラッグ時などのスパイク防止
		unscaledDeltaTime_ = std::clamp(raw, 0.0001f, 0.1f);
		float instantFps = 1.0f / unscaledDeltaTime_;
		fps_ = fps_ * 0.9f + instantFps * 0.1f;
	}

	deltaTime_ = isPaused_ ? 0.0f : (unscaledDeltaTime_ * timeScale_);
	totalTime_ += deltaTime_;
}

void Time::SetTimeScale(float scale) {
	timeScale_ = std::clamp(scale, 0.0f, 10.0f);
}