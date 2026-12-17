#include "TitleScene.h"
#include "Engine/Base/SceneManager.h"
#include "Engine/2d/ImGuiManager.h"
#include <cstring>

// タイトル画像(差し替える場合はここを変更)
static const char* kTitleTexturePath = "Resources/monsterBall.png";

void TitleScene::Initialize()
{
	ID3D12Device* device = ctx_.dxCommon->GetDevice();

	input_ = std::make_unique<Input>();
	input_->Initialize(ctx_.winApp->GetHInstance(), ctx_.winApp->GetHwnd());
	input_->Update(); // シーン遷移直後の誤トリガー防止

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

	// ルートスロット[7](SkinningBuffer) 用のダミーCBV (useSkinning = 0 / 単位行列)
	defaultSkinningResource_ = CreateBufferResource(device, kSkinningBufferSize);
	SkinningBuffer* defaultSkinningData = nullptr;
	defaultSkinningResource_->Map(0, nullptr, reinterpret_cast<void**>(&defaultSkinningData));
	if (defaultSkinningData) {
		std::memset(defaultSkinningData, 0, sizeof(SkinningBuffer));
		Matrix4x4 id = MakeIdentity4x4();
		for (uint32_t i = 0; i < kMaxBones; ++i) {
			defaultSkinningData->bones[i].skeletonSpaceMatrix = id;
			defaultSkinningData->bones[i].skeletonSpaceInverseTransposeMatrix = id;
		}
	}
	defaultSkinningResource_->Unmap(0, nullptr);

	// ルートシグネチャが要求するので平行光源も用意する
	lightResource_ = CreateBufferResource(device, sizeof(DirectionalLight));
	lightResource_->Map(0, nullptr, reinterpret_cast<void**>(&lightData_));
	lightData_->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	lightData_->direction = { 0.0f, -1.0f, 0.0f };
	lightData_->intensity = 1.0f;

	// 画面中央に表示する2D用WVP
	wvpResource_ = CreateBufferResource(device, sizeof(TransformationMatrix));
	wvpResource_->Map(0, nullptr, reinterpret_cast<void**>(&wvpData_));
	Matrix4x4 world = MakeAffineMatrix({ logoSize_[0], logoSize_[1], 1.0f }, { 0.0f, 0.0f, 0.0f }, { logoPosition_[0], logoPosition_[1], 0.0f });
	Matrix4x4 projection = MakeOrthographicMatrix(0.0f, 1280.0f, 0.0f, 720.0f, 0.0f, 100.0f);
	wvpData_->WVP = Multiply(world, projection);
	wvpData_->World = world;
	wvpData_->WorldInverseTranspose = MakeIdentity4x4();
}

void TitleScene::Finalize()
{
	WaitForGPU();
	defaultSkinningResource_.Reset();
	dummyCbvResource_.Reset();
	input_.reset();
}

void TitleScene::OnDrawWindowMenu()
{
#ifdef USE_IMGUI
	ImGui::MenuItem("Toolbar", nullptr, &showToolbar_);
	ImGui::MenuItem("Inspector", nullptr, &showInspector_);
#endif
}

void TitleScene::OnDrawEditorPanels()
{
#ifdef USE_IMGUI
	// ドッキング・タブ化・外出し対応のツールバー
	if (showToolbar_) {
		if (ImGui::Begin("Toolbar", &showToolbar_)) {
			if (ImGui::Button("Start Game (SPACE)", ImVec2(160.0f, 24.0f))) {
				SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
			}
			ImGui::SameLine();
			ImGui::Checkbox("ImGui Demo", &showDemoWindow_);
			ImGui::SameLine();
			if (ImGui::Button("Reset Layout")) {
				resetDockLayout_ = true;
			}
		}
		ImGui::End();
	}

	// ドッキング・タブ化・外出し対応のタイトルインスペクタ
	if (showInspector_) {
		if (ImGui::Begin("Inspector", &showInspector_)) {
			ImGui::Text("Title Scene");
			ImGui::Separator();
			ImGui::TextUnformatted("Press SPACE or click Start Game to enter Editor.");
			if (ImGui::Button("Start Editor", ImVec2(180.0f, 32.0f))) {
				SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
			}
			ImGui::Separator();
			if (ImGui::CollapsingHeader("Title Logo", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::DragFloat2("Position (px)", logoPosition_, 1.0f, 0.0f, 1280.0f);
				ImGui::DragFloat2("Size (px)", logoSize_, 1.0f, 16.0f, 1280.0f);
				if (materialData_) {
					ImGui::ColorEdit4("Tint Color", &materialData_->color.x);
				}
			}
		}
		ImGui::End();
	}
#endif
}

void TitleScene::Update()
{
	input_->Update();

	// Inspectorでの変更を即反映
	Matrix4x4 world = MakeAffineMatrix(
		{ logoSize_[0], logoSize_[1], 1.0f },
		{ 0.0f, 0.0f, 0.0f },
		{ logoPosition_[0], logoPosition_[1], 0.0f }
	);
	Matrix4x4 projection = MakeOrthographicMatrix(0.0f, 1280.0f, 0.0f, 720.0f, 0.0f, 100.0f);
	wvpData_->WVP = Multiply(world, projection);
	wvpData_->World = world;

	if (!IsGameKeyboardBlocked() && input_->TriggerKey(DIK_SPACE)) {
		SceneManager::GetInstance()->ChangeScene("GAMEPLAY");
	}
}

void TitleScene::Draw()
{
	if (!planeModel_ || planeModel_->instances.empty()) { return; }

	ID3D12GraphicsCommandList* commandList = ctx_.dxCommon->GetCommandList();
	BlendManager::GetInstance()->SetPipelineState(commandList, kBlendModeNormal);
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	auto& inst = planeModel_->instances[0];
	commandList->SetGraphicsRootConstantBufferView(0, materialResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(1, lightResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(2, wvpResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(3, textureHandle_);
	commandList->SetGraphicsRootConstantBufferView(4, dummyCbvResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(5, dummyCbvResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(6, dummyCbvResource_->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(7, defaultSkinningResource_->GetGPUVirtualAddress());
	commandList->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
	commandList->DrawInstanced(inst.vertexCount, 1, 0, 0);
}