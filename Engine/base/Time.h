#pragma once
#include <chrono>

class Time {
public:
	static void Initialize();
	static void Update();

	// timeScale 反映済みデルタタイム（ポーズ時は 0）
	static float GetDeltaTime() { return deltaTime_; }
	// timeScale を無視した実経過時間（UI・カメラ等向け）
	static float GetUnscaledDeltaTime() { return unscaledDeltaTime_; }
	static float GetTotalTime() { return totalTime_; }
	static float GetFPS() { return fps_; }

	static void SetTimeScale(float scale);
	static float GetTimeScale() { return timeScale_; }

	static void SetPaused(bool paused) { isPaused_ = paused; }
	static bool IsPaused() { return isPaused_; }

private:
	static std::chrono::steady_clock::time_point lastTime_;
	static bool initialized_;
	static float unscaledDeltaTime_;
	static float deltaTime_;
	static float totalTime_;
	static float timeScale_;
	static bool isPaused_;
	static float fps_;
};