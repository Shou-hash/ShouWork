#define NOMINMAX
#include "GameScene.h"
#include "GameSceneSerializer.h"
#include "SceneModelUtils.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ScreenEffect.h"
#include "Engine/3d/EffectRenderer.h"
#include "Engine/3d/SceneEnvironment.h"
#include "Engine/Base/SceneManager.h"
#include <algorithm>
#include <cmath>
#include <format>

void GameScene::Finalize() {
	if (ctx_.sound) {
		ctx_.sound->SoundUnload(&soundData_);
	}
	boss_.Finalize();
	EffectRenderer::GetInstance()->SetFrozen(false);
	ScreenEffect::GetInstance()->GetParams() = {};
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
		boss_.RestoreForest(pos); // 砂漠にされていたら、種を植えた場所から森を取り戻す
		skillEffects_.OnPlantSeeds(pos, palace_.GetSizeRatio());
		DebugConsole::LogInfo(std::format("Player Skill1: Planted seeds at ({:.1f}, {:.1f}, {:.1f})", pos.x, pos.y, pos.z));
		});

	// 建物との当たり判定
	player_.SetStageCollision(&palace_.GetCollision());
	player_.SetTreeCollision(&palace_.GetTreeCollision());
	player_.SetStageScale(palace_.GetSizeRatio(), palace_.GetTransform().translate.y);
	cameraController_.SetStage(&palace_);

	// 運河に立つボス（覚醒前・覚醒後の2体のモデルを読み込む）
	boss_.Initialize("Resources/Characters_v2/Boss/");
	cameraController_.SetMovingObstacle([this](const Vector3& from, const Vector3& to, float& outT) {
		return boss_.RaycastBody(from, to, outT);
		});

	cameraController_.SetStageScale(palace_.GetSizeRatio());
	placementVersion_ = palace_.GetPlacementVersion();
	director_.Reset();
	hasBattleStarted_ = false;
	skillEffects_.Reset();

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
	// 読み込んだプレイヤーの位置は読み込んだ宮殿の配置が前提なので、移さずに判定だけ作り直す
	palace_.RebuildCollision();
	placementVersion_ = palace_.GetPlacementVersion();
	player_.SetStageScale(palace_.GetSizeRatio(), palace_.GetTransform().translate.y);
	player_.SetStageCollision(&palace_.GetCollision());
}

void GameScene::FollowPalacePlacement() {
	player_.SetStageScale(palace_.GetSizeRatio(), palace_.GetTransform().translate.y);
	cameraController_.SetStageScale(palace_.GetSizeRatio());
	if (placementVersion_ == palace_.GetPlacementVersion()) { return; }
	placementVersion_ = palace_.GetPlacementVersion();
	if (player_.IsUsingTreeSkill()) { player_.ResetToIdle(); }
	struct Transform transform = player_.GetTransform();
	transform.translate = palace_.CarryToNewPlacement(transform.translate);
	transform.translate.y += 0.3f; // 床に埋まらないよう少し上から降ろす
	player_.SetTransform(transform);
}

void GameScene::HandleSceneShortcuts(bool blockGameKeyboard) {
	if (blockGameKeyboard || !ctx_.input) { return; }

	if (ctx_.input->TriggerKey(DIK_F)) {
		palace_.ToggleFoliage();
	}
	if (ctx_.input->TriggerKey(DIK_B)) {
		// ボス戦を最初からやり直す。プレイヤーも運河の手前（今の宮殿の大きさでの開始位置）へ戻す
		player_.ResetToIdle();
		const struct Transform& palace = palace_.GetTransform();
		struct Transform start = player_.GetTransform();
		start.translate = ::Transform({ 0.0f, 0.0f, -300.0f }, MakeAffineMatrix(palace.scale, palace.rotate, palace.translate));
		player_.SetTransform(start);
		player_.SetStageCollision(&palace_.GetCollision());
		boss_.Restart();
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

	// 命中の瞬間はゲーム内の時間だけを遅くする（カメラは普段の速さで動く）
	const float gameDt = dt * director_.GetTimeScale();
	FollowPalacePlacement();

	// Player 更新（PlayerFollow モード時のみ入力を有効化。ボスの演出中は動けない）
	const bool isPlayerView = cameraController_.IsPlayerControlMode();
	if (isPlayerView && !hasBattleStarted_) {
		hasBattleStarted_ = true;
		boss_.Restart();
	}
	const bool allowPlayerControl = isPlayerView && !blockGameKeyboard && !director_.IsBossScene();
	player_.Update(
		gameDt,
		allowPlayerControl ? ctx_.input : nullptr,
		cameraController_.GetPlayerCamYaw(),
		cameraController_.GetCameraForward(),
		palace_.CollectTreeTargets());

	// プレイヤーの技と演出の間はボスを止める。出していた弾・衝撃波・砂嵐もその場で止まる
	const bool isBossPaused = isPlayerView && player_.IsInSkillScene() && !director_.IsBossScene();
	EffectRenderer::GetInstance()->SetFrozen(isBossPaused);
	SceneEnvironment::GetInstance()->SetBossFrozen(isBossPaused);
	boss_.Update(gameDt, { player_, palace_, cameraController_, isPlayerView, isBossPaused });
	skillEffects_.Update(gameDt, player_, palace_.GetSizeRatio());
	EffectRenderer::GetInstance()->Update(gameDt);
	director_.Update(dt, boss_, player_, cameraController_);

	// 木の上から狙える部位
	std::vector<AimTarget> aimTargets;
	for (const Boss::WeakPoint& point : boss_.GetWeakPoints()) { aimTargets.push_back({ point.position, point.radius, point.isHead }); }
	cameraController_.SetAimTargets(aimTargets, player_.GetDashReach());
	cameraController_.Update(dt, ctx_.input, blockGameKeyboard, sceneViewport_.isHovered, player_);
	const AimState& aim = cameraController_.GetAim();
	player_.SetDashTarget(aim.isActive && aim.IsLocked() ? &aim.position : nullptr);
	UpdateScreenEffect();
	lighting_.Update();
	palace_.Update(dt);
	UpdateLeafClearing(dt);
	if (const DirectionalLight* sun = lighting_.GetDirectionalLightData()) {
		SceneEnvironment::GetInstance()->Update(gameDt, *sun);
	}
	SceneModelUtils::UpdateModelUV(player_.GetBaseModel());
	extraModels_.Update(dt, cameraController_.GetViewMatrix(), cameraController_.GetProjectionMatrix());
}

void GameScene::UpdateLeafClearing(float dt) {
	// 木に掴まる・突進する間は周りの葉をなめらかに消し、着地したら戻す
	const float clearRadius = 6.0f * palace_.GetSizeRatio();
	const bool isOnTree = player_.IsUsingTreeSkill();
	const float target = isOnTree ? clearRadius : 0.0f;
	leafClearRadius_ = std::lerp(leafClearRadius_, target, 1.0f - std::exp((isOnTree ? -6.0f : -3.0f) * dt));

	if (cameraController_.IsCinematic()) {
		// ボスの演出中は、カメラとボスの間の葉を消して全身を見せる
		const Boss::Framing framing = boss_.GetFraming();
		SceneEnvironment::GetInstance()->SetLeafClearing(
			player_.GetFacePosition(), leafClearRadius_, framing.center, framing.radius * 0.9f);
		return;
	}

	// 追従カメラのときは、カメラとプレイヤーの間に入った葉も消す
	const bool isFollowing = cameraController_.IsPlayerControlMode();
	SceneEnvironment::GetInstance()->SetLeafClearing(
		player_.GetFacePosition(), leafClearRadius_,
		cameraController_.GetFocusPosition(), isFollowing ? 0.9f : 0.0f);
}

void GameScene::UpdateScreenEffect() {
	ScreenEffectParams& params = ScreenEffect::GetInstance()->GetParams();
	const bool isFollowing = cameraController_.IsPlayerControlMode();
	const AimState& aim = cameraController_.GetAim();
	const Matrix4x4& view = cameraController_.GetViewMatrix();
	const Matrix4x4& projection = cameraController_.GetProjectionMatrix();
	const float dt = Time::GetDeltaTime();

	params.aspect = projection.m[1][1] / projection.m[0][0];
	params.time += dt;
	params.letterbox = director_.GetLetterbox();
	params.impact = isFollowing ? director_.GetImpact() : 0.0f;
	params.speedLines = (isFollowing && !cameraController_.IsCinematic()) ? skillEffects_.GetSpeedLines() : 0.0f;
	params.lifeGlow = (isFollowing && !cameraController_.IsCinematic()) ? skillEffects_.GetLifeGlow() : 0.0f;

	// 速度線は画面に映る進行方向へ流す。奥へ進むときは 0 に近くなり、放射状になる
	const Vector3 velocity = player_.GetVelocity();
	const float speed = std::max(std::sqrt(velocity.x * velocity.x + velocity.y * velocity.y + velocity.z * velocity.z), 0.01f);
	params.speedDirection = {
		(velocity.x * view.m[0][0] + velocity.y * view.m[1][0] + velocity.z * view.m[2][0]) / speed,
		(velocity.x * view.m[0][1] + velocity.y * view.m[1][1] + velocity.z * view.m[2][1]) / speed
	};

	reticleAlpha_ += ((aim.isActive ? 1.0f : 0.0f) - reticleAlpha_) * (1.0f - std::exp(-(aim.isActive ? 6.0f : 16.0f) * dt));
	params.reticle = isFollowing ? reticleAlpha_ : 0.0f;
	params.lock = aim.lock;
	params.isHead = aim.isHead ? 1.0f : 0.0f;
	for (Vector4& marker : params.markers) { marker.w = 0.0f; }
	if (params.reticle <= 0.01f) { return; }

	// 頭と胸の印。届かない・建物に隠れているときは薄くする
	const Vector3 eye = cameraController_.GetActiveCameraPosition();
	const std::vector<Boss::WeakPoint> points = boss_.GetWeakPoints();
	for (size_t i = 0; i < std::min<size_t>(points.size(), ScreenEffectParams::kMaxMarkers); ++i) {
		const Vector3& p = points[i].position;
		const float depth = p.x * view.m[0][2] + p.y * view.m[1][2] + p.z * view.m[2][2] + view.m[3][2];
		if (depth < 0.5f) { continue; }
		const float x = p.x * view.m[0][0] + p.y * view.m[1][0] + p.z * view.m[2][0] + view.m[3][0];
		const float y = p.x * view.m[0][1] + p.y * view.m[1][1] + p.z * view.m[2][1] + view.m[3][1];
		float hit = 0.0f;
		const bool canReach = depth < player_.GetDashReach() && !palace_.GetCollision().Raycast(eye, p, hit);
		const float visibility = (canReach ? 1.0f : 0.3f) * (static_cast<int>(i) == aim.target ? 1.0f - aim.lock : 1.0f);
		params.markers[i] = {
			x * projection.m[0][0] / depth, y * projection.m[1][1] / depth,
			points[i].radius * projection.m[1][1] / depth, visibility
		};
	}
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
		boss_.Draw(viewMatrix, projectionMatrix, activeCameraPos);
		ModelDraw::PostDraw();
		environment->EndShadowPass();
		environment->DrawSky();
	}

	// 2. モデル → 霧と光の筋 → 水しぶき → 技のエフェクト → 照準や黒帯
	ModelDraw::PreDraw();
	boss_.Draw(viewMatrix, projectionMatrix, activeCameraPos); // 半透明の水面より先に描き、水中の体を透かして見せる
	palace_.Draw(viewMatrix, projectionMatrix, activeCameraPos);
	if (!cameraController_.IsPlayerHidden()) {
		player_.Draw(viewMatrix, projectionMatrix, activeCameraPos);
	}
	extraModels_.Draw();
	ModelDraw::PostDraw();
	if (drawEnvironment) {
		environment->DrawAtmosphere();
		environment->DrawSplashes();
		EffectRenderer::GetInstance()->Draw();
		ScreenEffect::GetInstance()->Draw();
	}
}

GameSceneEditorUI::EditorContext GameScene::BuildEditorContext() {
	return GameSceneEditorUI::EditorContext{
		palace_,
		player_,
		boss_,
		director_,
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