#pragma once
#define NOMINMAX
#include "Engine/Base/BaseScene.h"
#include <algorithm>
#include <cmath>
#include <string>

// シーン遷移フェーズ
enum class TransitionPhase {
	None,     // 通常時
	FadeOut,  // 旧シーンを閉じる演出
	Loading,  // ロード中演出（リソース解放・読込）
	FadeIn    // 新シーンを開く演出
};

// 遷移パラメータ（ChangeScene 呼び出し時にカスタマイズ可能）
struct TransitionConfig {
	float fadeOutDuration = 0.35f; // 暗転にかかる秒数
	float minLoadDuration = 0.45f; // ロード画面の最低表示秒数（チラつき防止）
	float fadeInDuration = 0.35f;  // 明転にかかる秒数
};

// 演出クラスへ毎フレーム渡される進行情報
struct TransitionState {
	TransitionPhase phase = TransitionPhase::None;
	float phaseProgress = 0.0f; // 現在フェーズの進行度 (0.0 ~ 1.0)
	float loadProgress = 0.0f;  // シーンのロード進捗 (0.0 ~ 1.0)
	float elapsedTime = 0.0f;   // 遷移開始からの経過秒数（アニメーション用）
	std::string nextSceneName;  // 遷移先シーン名
};

// ロード演出の基底クラス（今後ゲーム固有の演出を作るときはこれを継承する）
class BaseTransition {
public:
	virtual ~BaseTransition() = default;

	// 演出用リソース（テクスチャ・スプライト・PSO等）の初期化と解放
	virtual void Initialize(const SceneContext& ctx) { (void)ctx; }
	virtual void Finalize() {}

	// 遷移開始時のリセット
	virtual void OnStart(const TransitionState& state) { (void)state; }

	// 毎フレームの演出アニメーション更新
	virtual void Update(const TransitionState& state, float dt) {
		(void)state;
		(void)dt;
	}

	// オフスクリーンRT（3Dシーン側）への描画フック（スプライト・シェーダー・パーティクル演出用）
	virtual void DrawSceneOverlay(ID3D12GraphicsCommandList* commandList, const TransitionState& state) {
		(void)commandList;
		(void)state;
	}

	// Sceneビューポートパネル上へのオーバーレイ描画フック（ImGui / 外出しOSウィンドウ追従）
	virtual void DrawViewportOverlay(const SceneViewportState& viewport, const TransitionState& state) {
		(void)viewport;
		(void)state;
	}
};

// 標準のロード演出（フェード ＋ 回転スピナー ＋ 進捗バー）
// 今後カスタム演出に差し替えるまでのプレースホルダ兼リファレンス実装
class DefaultFadeTransition : public BaseTransition {
public:
	void DrawViewportOverlay(const SceneViewportState& viewport, const TransitionState& state) override {
#ifdef USE_IMGUI
		if (state.phase == TransitionPhase::None) {
			return;
		}
		if (viewport.imageSize[0] <= 1.0f || viewport.imageSize[1] <= 1.0f) {
			return;
		}

		float alpha = 0.0f;
		switch (state.phase) {
		case TransitionPhase::FadeOut:
			alpha = std::clamp(state.phaseProgress, 0.0f, 1.0f);
			break;
		case TransitionPhase::Loading:
			alpha = 1.0f;
			break;
		case TransitionPhase::FadeIn:
			alpha = 1.0f - std::clamp(state.phaseProgress, 0.0f, 1.0f);
			break;
		default:
			return;
		}

		ImDrawList* drawList = ImGui::GetWindowDrawList();
		const ImVec2 pMin(viewport.imageMin[0], viewport.imageMin[1]);
		const ImVec2 pMax(viewport.imageMin[0] + viewport.imageSize[0], viewport.imageMin[1] + viewport.imageSize[1]);

		// Scene ビューポート全面をフェード幕で覆う
		const ImU32 bgCol = IM_COL32(10, 12, 18, static_cast<int>(alpha * 255.0f));
		drawList->AddRectFilled(pMin, pMax, bgCol);

		// Loading 中は右下にスピナー・テキスト・進捗バーを表示
		if (state.phase == TransitionPhase::Loading) {
			const float margin = 28.0f;
			const float barW = (std::min)(220.0f, viewport.imageSize[0] * 0.35f);
			const float barH = 8.0f;
			const ImVec2 barMax(pMax.x - margin, pMax.y - margin);
			const ImVec2 barMin(barMax.x - barW, barMax.y - barH);

			// 進捗バー背景＆バー本体
			drawList->AddRectFilled(barMin, barMax, IM_COL32(45, 50, 65, 255), 4.0f);
			float filledW = barW * std::clamp(state.loadProgress, 0.0f, 1.0f);
			if (filledW > 0.0f) {
				drawList->AddRectFilled(barMin, ImVec2(barMin.x + filledW, barMax.y), IM_COL32(90, 190, 255, 255), 4.0f);
			}

			// 回転リングスピナー
			const float radius = 10.0f;
			const ImVec2 center(barMin.x - radius - 14.0f, barMin.y - 10.0f);
			const int segments = 20;
			const float startAngle = state.elapsedTime * 6.0f;
			drawList->PathClear();
			for (int i = 0; i <= segments; ++i) {
				float a = startAngle + (static_cast<float>(i) / segments) * 4.2f;
				drawList->PathLineTo(ImVec2(center.x + std::cos(a) * radius, center.y + std::sin(a) * radius));
			}
			drawList->PathStroke(IM_COL32(90, 190, 255, 255), 0, 2.5f);

			// "Loading..." テキスト
			int dots = static_cast<int>(state.elapsedTime * 3.0f) % 4;
			std::string label = "Loading";
			label.append(dots, '.');
			drawList->AddText(ImVec2(barMin.x, barMin.y - 22.0f), IM_COL32(235, 240, 255, 255), label.c_str());
		}
#else
		(void)viewport;
		(void)state;
#endif
	}
};