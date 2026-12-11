#include "MyGame.h"
#include "SceneFactory.h"
#include "Engine/Base/SceneManager.h"

void MyGame::Initialize()
{
	// 基底クラスの初期化処理
	Framework::Initialize();

	// シーン工場を生成し、マネージャにセット
	sceneFactory_ = std::make_unique<SceneFactory>(sceneContext_);
	SceneManager::GetInstance()->SetSceneFactory(sceneFactory_.get());

	// 最初のシーンをシーン名で指定(初期化はマネージャ内で呼ばれる)
	SceneManager::GetInstance()->ChangeScene("TITLE");
}

void MyGame::Draw()
{
	// ---------------------------------------------------------
	// 1. オフスクリーン描画パス（3Dシーン・背景・パーティクル）
	// ---------------------------------------------------------
	dxCommon_->PreDrawScene();
	srvManager_->PreDraw();
	dxCommon_->GetCommandList()->SetGraphicsRootSignature(rootSignature_.Get());
	SceneManager::GetInstance()->Draw();
	dxCommon_->PostDrawScene();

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
}