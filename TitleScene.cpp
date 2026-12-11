#include "TitleScene.h"
#include "Engine/Base/SceneManager.h"
#include "Engine/2d/ImGuiManager.h"

// タイトル画像(差し替える場合はここを変更)
static const char* kTitleTexturePath = "Resources/monsterBall.png";

void TitleScene::Initialize()
{
	ID3D12Device* device = ctx_.dxCommon->GetDevice();

	input_ = std::make_unique<Input>();
	input_->Initialize(ctx_.winApp->GetHInstance(), ctx_.winApp->GetHwnd());

	// タイトル画像の読み込み
	textureHandle_ = TextureManager::GetInstance()->LoadTextureAndCreateSRV(kTitleTexturePath);

	// 板ポリ(GameScene のスプライトと同じ作り方)
	ModelLoader::Initialize(device, ctx_.dxCommon->GetCommandList(), textureHandle_);
	planeModel_ = Model::CreateFromOBJ("plane", false);

	// マテリアル(ライティングなし)
	materialResource_ = CreateBufferResource(device, sizeof(Material));
	materialResource_->Map(0, nullptr, reinterpret_cast<void**>(&materialData_));
	materialData_->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	materialData_->enableLighting = 0;
	materialData_->uvTransform = MakeIdentity4x4();
	materialData_->shininess = 1.0f;

	// ルートスロット[4](Camera) / [5](PointLight) 用の256バイトゼロ埋めダミーCBV
	dummyCbvResource_ = CreateBufferResource(device, 256);
	void* dummyPtr = nullptr;
	dummyCbvResource_->Map(0, nullptr, &dummyPtr);
	std::memset(dummyPtr, 0, 256);
	dummyCbvResource_->Unmap(0, nullptr);

	// ルートシグネチャが要求するので平行光源も用意する
	lightResource_ = CreateBufferResource(device, sizeof(DirectionalLight));
	lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData_));
	lightData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	lightData_->direction = { 0.0f, -1.0f, 0.0f };
	lightData_->intensity = 1.0f;

	// 画面中央に表示する2D用WVP(位置・大きさは見た目に合わせて調整)
	wvpResource_ = CreateBufferResource(device, sizeof(TransformationMatrix));
	wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData_));
	Matrix4x4 world = MakeAffineMatrix({ 320.0f, 180.0f, 1.0f }, { 0.0f, 0.0f, 0.0f }, { 640.0f, 360.0f, 0.0f });
	Matrix4x4 projection = MakeOrthographicMatrix(0.0f, 1280.0f, 0.0f, 720.0f, 0.0f, 100.0f);
	wvpData_->WVP = Multiply(world, projection);
	wvpData_->World = world;
	wvpData_->WorldInverseTranspose = MakeIdentity4x4();
}

void TitleScene::Finalize()
{
	// Multi-Viewport含めGPU実行完了を待ってからリソースを解放
	if (ctx_.dxCommon) {
		ctx_.dxCommon->WaitForGPU();
	}
	input_.reset();
}

void TitleScene::Update()
{
	input_->Update();

	bool startRequested = false;

#ifdef USE_IMGUI
	// オフスクリーン描画結果（タイトル画面）をメインビューポート全面に表示
	const ImGuiViewport* mainVp = ImGui::GetMainViewport();
	const D3D12_GPU_DESCRIPTOR_HANDLE sceneSrv = ctx_.dxCommon->GetSceneSrvHandle();
	if (sceneSrv.ptr != 0) {
		ImVec2 pMin = mainVp->Pos;
		ImVec2 pMax(mainVp->Pos.x + mainVp->Size.x, mainVp->Pos.y + mainVp->Size.y);
		ImGui::GetBackgroundDrawList(const_cast<ImGuiViewport*>(mainVp))->AddImage(
			static_cast<ImTextureID>(sceneSrv.ptr),
			pMin,
			pMax
		);
	}

	// 画面下部中央にシンプルなスタートUIを表示
	ImGui::SetNextWindowPos(
		ImVec2(mainVp->Pos.x + mainVp->Size.x * 0.5f, mainVp->Pos.y + mainVp->Size.y * 0.82f),
		ImGuiCond_Always,
		ImVec2(0.5f, 0.5f)
	);
	ImGuiWindowFlags flags =
		ImGuiWindowFlags_NoDecoration |
		ImGuiWindowFlags_AlwaysAutoResize |
		ImGuiWindowFlags_NoSavedSettings |
		ImGuiWindowFlags_NoFocusOnAppearing |
		ImGuiWindowFlags_NoNav |
		ImGuiWindowFlags_NoMove;

	ImGui::SetNextWindowBgAlpha(0.65f);
	if (ImGui::Begin("##TitleOverlay", nullptr, flags)) {
		ImGui::TextUnformatted("Press SPACE to start");
		if (ImGui::Button("Start Editor", ImVec2(180.0f, 32.0f))) {
			startRequested = true;
		}
	}
	ImGui::End();
#endif

	if (startRequested || input_->TriggerKey(DIK_SPACE)) {
		SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
	}
}

void TitleScene::Draw()
{
	ID3D12GraphicsCommandList* commandList = ctx_.dxCommon->GetCommandList();
	BlendManager::GetInstance()->SetPipelineState(commandList, kBlendModeNormal);

	auto& inst = planeModel_->instances[0];
	commandList->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(1, lightResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(2, wvpResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(3, textureHandle_);
	commandList->SetGraphicsRootConstantBufferView(4, dummyCbvResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(5, dummyCbvResource_->GetGPUVirtualAddress());
	commandList->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
	commandList->DrawInstanced(inst.vertexCount, 1, 0, 0);
}