#include "MyGame.h"
#include "SceneFactory.h"
#include "Engine/Base/SceneManager.h"
#include "Engine/3d/SceneEnvironment.h"

void MyGame::Initialize()
{
	// 基底クラスの初期化処理
	Framework::Initialize();

	// シーン工場・コンテキスト・ロード演出をマネージャにセット
	sceneFactory_ = std::make_unique<SceneFactory>(sceneContext_);
	auto* sceneManager = SceneManager::GetInstance();
	sceneManager->SetSceneContext(sceneContext_);
	sceneManager->SetSceneFactory(sceneFactory_.get());
	sceneManager->SetTransition(std::make_unique<DefaultFadeTransition>());

	// 起動直後は演出なしで即タイトル表示（以降は ChangeScene() で自動ロード演出）
	sceneManager->ChangeSceneImmediate("TITLE");
}

void MyGame::Draw()
{
#ifdef USE_IMGUI
	// ---------------------------------------------------------
	// 1. オフスクリーン描画パス（3Dシーン・背景・パーティクル）
	// ---------------------------------------------------------
	dxCommon_->PreDrawScene();
	srvManager_->PreDraw();
	dxCommon_->GetCommandList()->SetGraphicsRootSignature(rootSignature_.Get());
	SceneEnvironment::GetInstance()->Bind(dxCommon_->GetCommandList());
	SceneManager::GetInstance()->Draw();
	dxCommon_->PostDrawScene();

	// ---------------------------------------------------------
	// 1.5. ポストプロセスパス（Bloom / ACES / Vignette / 色調補正）
	// ---------------------------------------------------------
	PostProcessManager::GetInstance()->ExecuteToOffscreen(
		dxCommon_->GetCommandList(),
		dxCommon_->GetSceneRawSrvHandle());

	// ---------------------------------------------------------
	// 2. バックバッファ描画パス（メインウィンドウのImGui描画を記録）
	// ---------------------------------------------------------
	dxCommon_->PreDraw();
	srvManager_->PreDraw();
	imguiManager_->Draw(false);

	// メインのコマンドリスト実行・Present・GPU同期(60FPS固定)
	dxCommon_->PostDraw();

	// ---------------------------------------------------------
	// 3. メインウィンドウ外へ切り離された独立OSウィンドウ群を描画
	//    ※メイン側のScene描画＆バリア遷移が完了済みなので安全
	// ---------------------------------------------------------
	imguiManager_->DrawPlatformWindows();
#else
	// Releaseビルド（ImGuiなし）：オフスクリーン描画 → Bloom準備 → バックバッファへ最終合成
	dxCommon_->PreDrawScene();
	srvManager_->PreDraw();
	dxCommon_->GetCommandList()->SetGraphicsRootSignature(rootSignature_.Get());
	SceneEnvironment::GetInstance()->Bind(dxCommon_->GetCommandList());
	SceneManager::GetInstance()->Draw();
	dxCommon_->PostDrawScene();

	PostProcessManager::GetInstance()->PrepareBloom(
		dxCommon_->GetCommandList(),
		dxCommon_->GetSceneRawSrvHandle());

	dxCommon_->PreDraw();
	srvManager_->PreDraw();
	PostProcessManager::GetInstance()->ExecuteToCurrentRenderTarget(
		dxCommon_->GetCommandList(),
		dxCommon_->GetSceneRawSrvHandle(),
		dxCommon_->GetBackBufferWidth(),
		dxCommon_->GetBackBufferHeight());
	dxCommon_->PostDraw();
#endif
}