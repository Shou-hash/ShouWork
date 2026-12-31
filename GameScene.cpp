#define NOMINMAX
#include "GameScene.h"
#include "GameSceneSerializer.h"
#include "SceneModelUtils.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/3d/SceneEnvironment.h"
#include "Engine/Base/SceneManager.h"
#include <cmath>
#include <format>

void GameScene::Finalize() {
	if (ctx_.sound) {
		ctx_.sound->SoundUnload(&soundData_);
	}
	SceneEnvironment::GetInstance()->SetEnabled(false);
	PostProcessManager::GetInstance()->GetParams().gamma = 1.0f;
	extraModels_.Clear();
	lighting_.Finalize();
}

void GameScene::Initialize() {
	ID3D12Device* device = ctx_.dxCommon->GetDevice();
	ID3D12GraphicsCommandList* commandList = ctx_.dxCommon->GetCommandList();

	if (ctx_.sound) {
		soundData_ = ctx_.sound->SoundLoadWave("Resources/fanfare.wav");
		ctx_.sound->SoundPlayWave(soundData_);
	}

	editorUI_.Initialize("Resources");
	cameraController_.Initialize(palace_.GetTransform());

	// 1x1白テクスチャと平行光源を初期化し、モデルローダー/描画系へ渡す
	lighting_.Initialize(device, ctx_.srvManager);
	ModelLoader::Initialize(device, commandList, lighting_.GetWhiteTextureHandle());
	ModelDraw::Initialize(commandList, lighting_.GetDirectionalLightResource());

	// 宮殿ステージ＋植物成長コントローラ初期化
	palace_.Initialize("Resources/ForestCanal_Palace_v2/");

	// Player 初期化（8種のGLBアニメーション読み込み）
	player_.Initialize("Resources/Characters_v2/Player/");
	player_.SetTransform({ { 1.0f, 1.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, -15.0f } });

	// Skill1（種を植える）の発動タイミングで宮殿の植物成長を連動させる
	player_.SetOnPlantSeedsCallback([this](const Vector3& pos) {
		palace_.GrowFoliageIfHidden();
		DebugConsole::LogInfo(std::format("Player Skill1: Planted seeds at ({:.1f}, {:.1f}, {:.1f})", pos.x, pos.y, pos.z));
		});

	// 建物との当たり判定
	player_.SetStageCollision(&palace_.GetCollision());
	cameraController_.SetStage(&palace_);

	// 水面を歩いたとき・踏み込んだときの波紋と水しぶき
	auto* environment = SceneEnvironment::GetInstance();
	environment->SetEnabled(true);
	environment->ClearWaterEffects();
	// リニアで計算した明るさをモニター用に変換する（値は見た目に合わせて調整）
	PostProcessManager::GetInstance()->GetParams().gamma = 2.0f;
	player_.SetOnWaterContactCallback([environment](const Vector3& pos, const Vector3& velocity, float strength) {
		environment->AddRipple(pos, strength);
		if (strength >= 0.3f) {
			environment->AddSplash(pos, velocity, strength);
		}
		});

	DebugConsole::LogInfo("GameScene initialized (ForestCanal_Palace_v2 + Player_v2).");
}

void GameScene::SaveGameData(const std::string& filePath) {
	GameSceneSerializer::Save(filePath, palace_, player_, lighting_, cameraController_);
}

void GameScene::LoadGameData(const std::string& filePath) {
	GameSceneSerializer::Load(filePath, palace_, player_, lighting_, cameraController_);
}

void GameScene::HandleSceneShortcuts(bool blockGameKeyboard) {
	if (blockGameKeyboard || !ctx_.input) { return; }

	if (ctx_.input->TriggerKey(DIK_F)) {
		palace_.ToggleFoliage();
	}
	if (ctx_.input->TriggerKey(DIK_TAB)) {
		cameraController_.CycleMode(player_.GetFacingYaw());
	}

	const bool ctrlDown = ctx_.input->PushKey(DIK_LCONTROL) || ctx_.input->PushKey(DIK_RCONTROL);
	if (ctrlDown && ctx_.input->TriggerKey(DIK_S)) {
		SaveGameData();
	}
	if (ctrlDown && ctx_.input->TriggerKey(DIK_L)) {
		LoadGameData();
	}
	if (ctx_.input->TriggerKey(DIK_ESCAPE)) {
		SceneManager::GetInstance()->ChangeScene("TITLE");
	}
}

void GameScene::Update() {
	const bool blockGameKeyboard = IsGameKeyboardBlocked();
	HandleSceneShortcuts(blockGameKeyboard);

	const float dt = Time::GetDeltaTime();

	// Player 更新（PlayerFollow モード時のみ入力を有効化）
	const bool allowPlayerControl = cameraController_.IsPlayerControlMode() && !blockGameKeyboard;
	player_.Update(
		dt,
		allowPlayerControl ? ctx_.input : nullptr,
		cameraController_.GetPlayerCamYaw(),
		cameraController_.GetCameraForward(),
		palace_.CollectTreeTargets());

	cameraController_.Update(dt, ctx_.input, blockGameKeyboard, sceneViewport_.isHovered, player_);
	lighting_.Update();
	palace_.Update(dt);
	UpdateLeafClearing(dt);
	if (const DirectionalLight* sun = lighting_.GetDirectionalLightData()) {
		SceneEnvironment::GetInstance()->Update(dt, *sun);
	}
	SceneModelUtils::UpdateModelUV(player_.GetBaseModel());
	extraModels_.Update(dt, cameraController_.GetViewMatrix(), cameraController_.GetProjectionMatrix());
}

void GameScene::UpdateLeafClearing(float dt) {
	// 木に掴まる・突進する間は周りの葉をなめらかに消し、着地したら戻す
	constexpr float kClearRadius = 6.0f;
	const bool isOnTree = player_.IsUsingTreeSkill();
	const float target = isOnTree ? kClearRadius : 0.0f;
	leafClearRadius_ = std::lerp(leafClearRadius_, target, 1.0f - std::exp((isOnTree ? -6.0f : -3.0f) * dt));

	// 追従カメラのときは、カメラとプレイヤーの間に入った葉も消す
	const bool isFollowing = cameraController_.IsPlayerControlMode();
	SceneEnvironment::GetInstance()->SetLeafClearing(
		player_.GetFacePosition(), leafClearRadius_,
		cameraController_.GetFocusPosition(), isFollowing ? 0.9f : 0.0f);
}

void GameScene::Draw() {
	const Vector3 activeCameraPos = cameraController_.GetActiveCameraPosition();
	const Matrix4x4& viewMatrix = cameraController_.GetViewMatrix();
	const Matrix4x4& projectionMatrix = cameraController_.GetProjectionMatrix();

	LightManger::GetInstance()->SetCameraPosition(activeCameraPos);

	auto* environment = SceneEnvironment::GetInstance();

	// 1. 光源から見た深度を描いて影を用意する
	//    動かない宮殿と植物の影は、変化したときだけ描き直す
	const bool drawEnvironment = environment->IsEnabled();
	if (drawEnvironment) {
		environment->SetCamera(viewMatrix, projectionMatrix, activeCameraPos);
		if (environment->BeginStaticShadowPass()) {
			ModelDraw::PreDraw();
			palace_.Draw(viewMatrix, projectionMatrix, activeCameraPos);
			ModelDraw::PostDraw();
			environment->EndStaticShadowPass();
		}
		environment->BeginShadowPass();
		ModelDraw::PreDraw();
		player_.Draw(viewMatrix, projectionMatrix, activeCameraPos);
		ModelDraw::PostDraw();
		environment->EndShadowPass();
		environment->DrawSky();
	}

	// 2. モデル → 霧と光の筋 → 水しぶき
	ModelDraw::PreDraw();
	palace_.Draw(viewMatrix, projectionMatrix, activeCameraPos);
	if (!cameraController_.IsPlayerHidden()) {
		player_.Draw(viewMatrix, projectionMatrix, activeCameraPos);
	}
	extraModels_.Draw();
	ModelDraw::PostDraw();
	if (drawEnvironment) {
		environment->DrawAtmosphere();
		environment->DrawSplashes();
	}
}

GameSceneEditorUI::EditorContext GameScene::BuildEditorContext() {
	return GameSceneEditorUI::EditorContext{
		palace_,
		player_,
		cameraController_,
		lighting_,
		extraModels_,
		ctx_.sound,
		&soundData_,
		[this]() { SaveGameData(); },
		[this]() { LoadGameData(); },
		[this]() { resetDockLayout_ = true; }
	};
}

void GameScene::OnDrawFileMenu() {
	editorUI_.DrawFileMenu(BuildEditorContext());
}

void GameScene::OnDrawWindowMenu() {
	editorUI_.DrawWindowMenu();
}

void GameScene::OnDrawEditorPanels() {
	editorUI_.DrawPanels(BuildEditorContext());
}