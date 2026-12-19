#define NOMINMAX
#include "GameScene.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/Base/WinApp.h"
#include "Engine/2d/TextureManager.h"
#include "Engine/Base/SrvManager.h"
#include "Engine/Base/SceneManager.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <unordered_set>

void GameScene::Finalize() {
	if (soundManager) {
		soundManager->SoundUnload(&soundData);
	}
	if (srvManager_ && whiteSrvIndex_ != UINT32_MAX) {
		srvManager_->Free(whiteSrvIndex_);
		whiteSrvIndex_ = UINT32_MAX;
	}
	particle_.reset();
	gamePad.reset();
}

void GameScene::Initialize() {
	ID3D12Device* device = ctx_.dxCommon->GetDevice();
	ID3D12GraphicsCommandList* commandList = ctx_.dxCommon->GetCommandList();
	WinApp* winApp = ctx_.winApp;
	SrvManager* srvManager = ctx_.srvManager;
	IDxcUtils* dxcUtils = ctx_.dxcUtils;
	IDxcCompiler3* dxcCompiler = ctx_.dxcCompiler;
	IDxcIncludeHandler* dxcIncludeHandler = ctx_.dxcIncludeHandler;
	ID3D12RootSignature* rootSignature = ctx_.rootSignature;

	contentBrowser_.Initialize("Resources");

	srvManager_ = srvManager;
	rootSignature_ = rootSignature;

	soundManager = Sound::GetInstance();
	soundManager->Initialize();
	soundData = soundManager->SoundLoadWave("Resources/fanfare.wav");
	soundManager->SoundPlayWave(soundData);

	input_ = std::make_unique<Input>();
	input_->Initialize(winApp->GetHInstance(), winApp->GetHwnd());
	input_->Update();

	// 初期カメラ行列を確定させるため1回Updateを呼ぶ
	debugCamera.Initialize();
	debugCamera.Update(input_.get());
	viewMatrix = debugCamera.GetViewMatrix();
	projectionMatrix = debugCamera.GetProjectionMatrix();

	gamePad = std::make_unique<DirectInput>();
	gamePad->Initialize();

	InitializeResources(device, commandList);
	InitializeSphere(device);

	particle_ = std::make_unique<Particle>();
	particle_->Initialize(device, srvManager, dxcUtils, dxcCompiler, dxcIncludeHandler);

	InitializeBackground(device);
}

void GameScene::InitializeResources(ID3D12Device* device, ID3D12GraphicsCommandList* commandList) {
	wvpResource = CreateBufferResource(device, sizeof(TransformationMatrix));
	wvpResource->Map(0, nullptr, reinterpret_cast<void**>(&wvpData));
	wvpData->WVP = MakeIdentity4x4();
	wvpData->World = MakeIdentity4x4();
	wvpData->WorldInverseTranspose = MakeIdentity4x4();

	materialResource = CreateBufferResource(device, sizeof(Material));
	materialResource->Map(0, nullptr, reinterpret_cast<void**>(&materialData));
	materialData->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	materialData->enableLighting = 2;
	materialData->uvTransform = MakeIdentity4x4();
	materialData->shininess = 40.0f;

	directionalLightResource = CreateBufferResource(device, sizeof(DirectionalLight));
	directionalLightResource->Map(0, nullptr, reinterpret_cast<void**>(&directionalLightData));
	directionalLightData->color = { 1.0f, 1.0f, 1.0f, 1.0f };
	directionalLightData->direction = { 0.0f, -1.0f, 0.0f };
	directionalLightData->intensity = 1.0f;

	textureSrvHandleGPU2 = TextureManager::GetInstance()->LoadTextureAndCreateSRV("Resources/monsterBall.png");
	textureSrvHandleGPU3 = TextureManager::GetInstance()->LoadTextureAndCreateSRV("Resources/uvChecker.png");
	textureSrvHandleCircle = TextureManager::GetInstance()->LoadTextureAndCreateSRV("Resources/circle.png");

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

	ModelLoader::Initialize(device, commandList, textureSrvHandleGPU3);
	ModelDraw::Initialize(commandList, directionalLightResource.Get());

	modelEntries.push_back(Model::CreateFromOBJ("suzanne", true));
	playerModel_ = Model::CreateFromOBJ("player", true);
	modelEntries.push_back(playerModel_);
	
	auto glbPlayer = Model::CreateFromFile("Resources/Characters_v2/Player/Player.glb", "Player_v2");
	if (glbPlayer) {
		modelEntries.push_back(glbPlayer);
	}
	
	worldModel_ = Model::CreateFromOBJ("world", true); // 追加 ("Resources/world/world.obj" を読み込み)
	modelEntries.push_back(worldModel_);               // モード0の一覧・Hierarchyにも出す場合
	modelEntries.push_back(Model::CreateFromOBJ("enemy", true));
	modelEntries.push_back(Model::CreateFromOBJ("teapot", true));
	modelEntries.push_back(Model::CreateFromOBJ("multiMaterial", true));
	modelEntries.push_back(Model::CreateFromOBJ("bunny", true));
	modelEntries.push_back(Model::CreateFromOBJ("multiMesh", true));
	modelEntries.push_back(Model::CreateFromOBJ("fence", true));

	planeModel = Model::CreateFromOBJ("plane", false);

	textureSrvHandleGPU1 = (modelEntries.empty() || modelEntries[0]->instances.empty())
		? textureSrvHandleGPU3
		: modelEntries[0]->instances[0].defaultSrvGpuHandle;

	spriteMaterialResource = CreateBufferResource(device, sizeof(Material));
	spriteMaterialResource->Map(0, nullptr, reinterpret_cast<void**>(&spriteMaterialData));
	spriteMaterialData->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	spriteMaterialData->enableLighting = 0;
	spriteMaterialData->uvTransform = MakeIdentity4x4();

	spriteWvpResource = CreateBufferResource(device, sizeof(TransformationMatrix));
	spriteWvpResource->Map(0, nullptr, reinterpret_cast<void**>(&spriteWvpData));
}

void GameScene::InitializeSphere(ID3D12Device* device) {
	const uint32_t kSubdivision = 16;
	for (uint32_t lat = 0; lat < kSubdivision; ++lat) {
		float lat0 = std::numbers::pi_v<float> *(-0.5f + (float)lat / kSubdivision);
		float lat1 = std::numbers::pi_v<float> *(-0.5f + (float)(lat + 1) / kSubdivision);
		for (uint32_t lon = 0; lon < kSubdivision; ++lon) {
			float lon0 = 2.0f * std::numbers::pi_v<float> *(float)lon / kSubdivision;
			float lon1 = 2.0f * std::numbers::pi_v<float> *(float)(lon + 1) / kSubdivision;

			auto GetSphereVertex = [](float lat, float lon) -> VertexData {
				VertexData v;
				v.position.x = std::cos(lat) * std::cos(lon);
				v.position.y = std::sin(lat);
				v.position.z = std::cos(lat) * std::sin(lon);
				v.position.w = 1.0f;
				v.normal = { v.position.x, v.position.y, v.position.z };
				v.u = lon / (2.0f * std::numbers::pi_v<float>);
				v.v = 1.0f - (lat / std::numbers::pi_v<float> +0.5f);
				return v;
				};

			VertexData v0 = GetSphereVertex(lat0, lon0);
			VertexData v1 = GetSphereVertex(lat1, lon0);
			VertexData v2 = GetSphereVertex(lat0, lon1);
			VertexData v3 = GetSphereVertex(lat1, lon1);

			sphereVertices.push_back(v0); sphereVertices.push_back(v1); sphereVertices.push_back(v2);
			sphereVertices.push_back(v1); sphereVertices.push_back(v3); sphereVertices.push_back(v2);
		}
	}

	sphereVertexResource = CreateBufferResource(device, sizeof(VertexData) * sphereVertices.size());
	sphereVertexBufferView.BufferLocation = sphereVertexResource->GetGPUVirtualAddress();
	sphereVertexBufferView.SizeInBytes = static_cast<UINT>(sizeof(VertexData) * sphereVertices.size());
	sphereVertexBufferView.StrideInBytes = sizeof(VertexData);

	VertexData* sphereVertexData = nullptr;
	sphereVertexResource->Map(0, nullptr, reinterpret_cast<void**>(&sphereVertexData));
	std::memcpy(sphereVertexData, sphereVertices.data(), sizeof(VertexData) * sphereVertices.size());

	sphereMaterialResource = CreateBufferResource(device, sizeof(Material));
	sphereMaterialResource->Map(0, nullptr, reinterpret_cast<void**>(&sphereMaterialData));
	sphereMaterialData->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	sphereMaterialData->enableLighting = 2;
	sphereMaterialData->uvTransform = MakeIdentity4x4();
	sphereMaterialData->shininess = 40.0f;

	sphereWvpResource = CreateBufferResource(device, sizeof(TransformationMatrix));
	sphereWvpResource->Map(0, nullptr, reinterpret_cast<void**>(&sphereWvpData));
	sphereWvpData->WVP = MakeIdentity4x4();
	sphereWvpData->World = MakeIdentity4x4();
	sphereWvpData->WorldInverseTranspose = MakeIdentity4x4();
}

void GameScene::SaveGameData(const std::string& filePath) {
	json j;

	// 1. 中央モデル (Plane) のパラメータ保存
	j["transform"] = transform;
	j["showModel"] = showModel;
	j["useMonsterBall"] = useMonsterBall;
	j["planeBlendMode"] = static_cast<int>(planeBlendMode_);
	j["uiUVScale"] = { uiUVScale[0], uiUVScale[1] };
	j["uiUVRotate"] = uiUVRotate;
	j["uiUVTranslate"] = { uiUVTranslate[0], uiUVTranslate[1] };

	// 2. 球体 (Sphere) のパラメータ保存
	j["sphereTransform"] = sphereTransform;
	j["showSphere"] = showSphere;
	j["sphereRotate"] = { sphereRotate[0], sphereRotate[1], sphereRotate[2] };
	j["sphereTextureIndex"] = sphereTextureIndex;
	j["sphereBlendMode"] = static_cast<int>(sphereBlendMode_);
	j["uiSphereUVScale"] = { uiSphereUVScale[0], uiSphereUVScale[1] };
	j["uiSphereUVRotate"] = uiSphereUVRotate;
	j["uiSphereUVTranslate"] = { uiSphereUVTranslate[0], uiSphereUVTranslate[1] };

	// 3. スプライト (Sprite) のパラメータ保存
	j["spriteTransform"] = spriteTransform;
	j["showSprite"] = showSprite;
	j["spriteTextureIndex"] = spriteTextureIndex;
	j["spriteBlendMode"] = static_cast<int>(spriteBlendMode_);
	j["uiSpritePosition"] = { uiSpritePosition[0], uiSpritePosition[1] };
	j["uiSpriteSize"] = { uiSpriteSize[0], uiSpriteSize[1] };
	j["uiSpriteUVScale"] = { uiSpriteUVScale[0], uiSpriteUVScale[1] };
	j["uiSpriteUVRotate"] = uiSpriteUVRotate;
	j["uiSpriteUVTranslate"] = { uiSpriteUVTranslate[0], uiSpriteUVTranslate[1] };

	// 4. ライトのパラメータ保存
	j["uiLightDirection"] = { uiLightDirection[0], uiLightDirection[1], uiLightDirection[2] };
	if (directionalLightData) {
		j["lightColor"] = Vector4{ directionalLightData->color.x, directionalLightData->color.y, directionalLightData->color.z, directionalLightData->color.w };
		j["lightIntensity"] = directionalLightData->intensity;
	}

	std::ofstream file(filePath);
	if (file.is_open()) {
		file << j.dump(4);
	}
}

void GameScene::LoadGameData(const std::string& filePath) {
	std::ifstream file(filePath);
	if (!file.is_open()) {
		return;
	}

	json j;
	file >> j;

	// 1. 中央モデル (Plane) 復元
	if (j.contains("transform")) { transform = j["transform"].get<struct Transform>(); }
	if (j.contains("showModel")) { showModel = j["showModel"].get<bool>(); }
	if (j.contains("useMonsterBall")) { useMonsterBall = j["useMonsterBall"].get<bool>(); }
	if (j.contains("planeBlendMode")) { planeBlendMode_ = static_cast<BlendMode>(j["planeBlendMode"].get<int>()); }
	if (j.contains("uiUVScale")) { auto v = j["uiUVScale"].get<std::vector<float>>(); if (v.size() >= 2) { uiUVScale[0] = v[0]; uiUVScale[1] = v[1]; } }
	if (j.contains("uiUVRotate")) { uiUVRotate = j["uiUVRotate"].get<float>(); }
	if (j.contains("uiUVTranslate")) { auto v = j["uiUVTranslate"].get<std::vector<float>>(); if (v.size() >= 2) { uiUVTranslate[0] = v[0]; uiUVTranslate[1] = v[1]; } }

	// 2. 球体 (Sphere) 復元
	if (j.contains("sphereTransform")) { sphereTransform = j["sphereTransform"].get<struct Transform>(); }
	if (j.contains("showSphere")) { showSphere = j["showSphere"].get<bool>(); }
	if (j.contains("sphereRotate")) { auto v = j["sphereRotate"].get<std::vector<float>>(); if (v.size() >= 3) { sphereRotate[0] = v[0]; sphereRotate[1] = v[1]; sphereRotate[2] = v[2]; } }
	if (j.contains("sphereTextureIndex")) { sphereTextureIndex = j["sphereTextureIndex"].get<int>(); }
	if (j.contains("sphereBlendMode")) { sphereBlendMode_ = static_cast<BlendMode>(j["sphereBlendMode"].get<int>()); }
	if (j.contains("uiSphereUVScale")) { auto v = j["uiSphereUVScale"].get<std::vector<float>>(); if (v.size() >= 2) { uiSphereUVScale[0] = v[0]; uiSphereUVScale[1] = v[1]; } }
	if (j.contains("uiSphereUVRotate")) { uiSphereUVRotate = j["uiSphereUVRotate"].get<float>(); }
	if (j.contains("uiSphereUVTranslate")) { auto v = j["uiSphereUVTranslate"].get<std::vector<float>>(); if (v.size() >= 2) { uiSphereUVTranslate[0] = v[0]; uiSphereUVTranslate[1] = v[1]; } }

	// 3. スプライト (Sprite) 復元
	if (j.contains("spriteTransform")) { spriteTransform = j["spriteTransform"].get<struct Transform>(); }
	if (j.contains("showSprite")) { showSprite = j["showSprite"].get<bool>(); }
	if (j.contains("spriteTextureIndex")) { spriteTextureIndex = j["spriteTextureIndex"].get<int>(); }
	if (j.contains("spriteBlendMode")) { spriteBlendMode_ = static_cast<BlendMode>(j["spriteBlendMode"].get<int>()); }
	if (j.contains("uiSpritePosition")) { auto v = j["uiSpritePosition"].get<std::vector<float>>(); if (v.size() >= 2) { uiSpritePosition[0] = v[0]; uiSpritePosition[1] = v[1]; } }
	if (j.contains("uiSpriteSize")) { auto v = j["uiSpriteSize"].get<std::vector<float>>(); if (v.size() >= 2) { uiSpriteSize[0] = v[0]; uiSpriteSize[1] = v[1]; } }
	if (j.contains("uiSpriteUVScale")) { auto v = j["uiSpriteUVScale"].get<std::vector<float>>(); if (v.size() >= 2) { uiSpriteUVScale[0] = v[0]; uiSpriteUVScale[1] = v[1]; } }
	if (j.contains("uiSpriteUVRotate")) { uiSpriteUVRotate = j["uiSpriteUVRotate"].get<float>(); }
	if (j.contains("uiSpriteUVTranslate")) { auto v = j["uiSpriteUVTranslate"].get<std::vector<float>>(); if (v.size() >= 2) { uiSpriteUVTranslate[0] = v[0]; uiSpriteUVTranslate[1] = v[1]; } }

	// 4. ライト復元
	if (j.contains("uiLightDirection")) { auto v = j["uiLightDirection"].get<std::vector<float>>(); if (v.size() >= 3) { uiLightDirection[0] = v[0]; uiLightDirection[1] = v[1]; uiLightDirection[2] = v[2]; } }
	if (directionalLightData) {
		if (j.contains("lightColor")) { auto col = j["lightColor"].get<Vector4>(); directionalLightData->color = { col.x, col.y, col.z, col.w }; }
		if (j.contains("lightIntensity")) directionalLightData->intensity = j["lightIntensity"].get<float>();
	}
}

void GameScene::Update() {
	input_->Update();

	bool blockGameKeyboard = false;
#ifdef USE_IMGUI
	const ImGuiIO& io = ImGui::GetIO();
	// DockSpace環境では io.WantCaptureKeyboard が常時 true になるため、
	// 文字入力中・ウィジェットドラッグ中・ポップアップ表示中のみブロックする
	blockGameKeyboard =
		io.WantTextInput ||
		ImGui::IsAnyItemActive() ||
		ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
#endif

	if (!blockGameKeyboard) {
		// 演出モード切替(1~7キー)
		for (int i = 0; i < 7; ++i) {
			if (input_->TriggerKey(static_cast<uint8_t>(DIK_1 + i))) {
				sceneMode_ = i;
			}
		}
		if (input_->TriggerKey(DIK_S)) {
			SaveGameData();
		}
		if (input_->TriggerKey(DIK_L)) {
			LoadGameData();
		}
		if (input_->TriggerKey(DIK_ESCAPE)) {
			SceneManager::GetInstance()->ChangeScene("TITLE");
		}
		if (input_->TriggerKey(DIK_TAB)) {
			isDebugCamera = !isDebugCamera;
		}
	}

	if (isDebugCamera && !blockGameKeyboard) {
		debugCamera.Update(input_.get());
		viewMatrix = debugCamera.GetViewMatrix();
		projectionMatrix = debugCamera.GetProjectionMatrix();
	}

	if (gamePad) {
		gamePad->Update();
		Vector2 lStick = gamePad->GetLeftStick();
		transform.translate.x += lStick.x * 0.1f;
		transform.translate.y += lStick.y * 0.1f;
	}

	spriteUVScale.x = textureCutSize.x / textureSize.x;
	spriteUVScale.y = textureCutSize.y / textureSize.y;
	spriteUVTranslate.x = textureLeftTop.x / textureSize.x;
	spriteUVTranslate.y = textureLeftTop.y / textureSize.y;
	spriteMaterialData->uvTransform = MakeUVTransformMatrix(spriteUVScale, spriteUVRotate, spriteUVTranslate);

	if (particle_) {
		particle_->SetMode(sceneMode_ == 6 ? 0 : sceneMode_);

		// シーン上の球体(Sphere)と3Dパーティクルの当たり判定を同期
		if (showSphere) {
			float maxScale = std::max({ sphereTransform.scale.x, sphereTransform.scale.y, sphereTransform.scale.z });
			particle_->SetColliderSphere(sphereTransform.translate, maxScale);
		}

		float mx = 0.0f, my = 0.0f;
		input_->GetMousePos(mx, my);
		bool mouseDown = input_->PushMouseLeft();
		bool spaceDown = !blockGameKeyboard && input_->PushKey(DIK_SPACE);
#ifdef USE_IMGUI
		if (sceneViewport_.isHovered && sceneViewport_.imageSize[0] > 1.0f && sceneViewport_.imageSize[1] > 1.0f) {
			ImVec2 imguiMouse = ImGui::GetMousePos();
			float u = (imguiMouse.x - sceneViewport_.imageMin[0]) / sceneViewport_.imageSize[0];
			float v = (imguiMouse.y - sceneViewport_.imageMin[1]) / sceneViewport_.imageSize[1];
			if (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f) {
				mx = u * static_cast<float>(WinApp::kWindowWidth);
				my = v * static_cast<float>(WinApp::kWindowHeight);
				mouseDown = ImGui::IsMouseDown(ImGuiMouseButton_Left);
			}
			else {
				mx = my = -10000.0f;
				mouseDown = false;
			}
		}
		else if (ImGui::GetIO().WantCaptureMouse) {
			mx = my = -10000.0f;
			mouseDown = false;
		}
#endif
		particle_->SetMouse(mx, my, mouseDown);
		particle_->SetTornado(spaceDown);

		// モード1(砂漠)ではplayerモデルの3Dワールド座標・半径を算出してパーティクルと当たり判定を同期
		if (sceneMode_ == 1 && playerModel_ && !playerModel_->instances.empty()) {
			auto& inst = playerModel_->instances[0];

			// モデルのワールド中心座標と半径を算出して3D球体コライダーに設定
			Vector3 worldCenter = {
				inst.transform.translate.x + playerColliderOffset_.x * inst.transform.scale.x,
				inst.transform.translate.y + playerColliderOffset_.y * inst.transform.scale.y,
				inst.transform.translate.z + playerColliderOffset_.z * inst.transform.scale.z
			};
			float maxScale = std::max({ inst.transform.scale.x, inst.transform.scale.y, inst.transform.scale.z });
			float worldRadius = playerColliderBaseRadius_ * maxScale;

			particle_->SetColliderSphere(worldCenter, worldRadius);
			particle_->SetDesertModelCollider({ worldCenter.x, worldCenter.z }, worldRadius, true);

			// カメラのViewProjection逆行列からマウスカーソルの3D空間位置を算出
			if (mx > -5000.0f) {
				Matrix4x4 vp = Multiply(viewMatrix, projectionMatrix);
				auto Invert4x4 = [](const Matrix4x4& m, Matrix4x4& outInv) -> bool {
					float inv[16]{};
					const float* a = &m.m[0][0];
					inv[0] = a[5] * a[10] * a[15] - a[5] * a[11] * a[14] - a[9] * a[6] * a[15] + a[9] * a[7] * a[14] + a[13] * a[6] * a[11] - a[13] * a[7] * a[10];
					inv[4] = -a[4] * a[10] * a[15] + a[4] * a[11] * a[14] + a[8] * a[6] * a[15] - a[8] * a[7] * a[14] - a[12] * a[6] * a[11] + a[12] * a[7] * a[10];
					inv[8] = a[4] * a[9] * a[15] - a[4] * a[11] * a[13] - a[8] * a[5] * a[15] + a[8] * a[7] * a[13] + a[12] * a[5] * a[11] - a[12] * a[7] * a[9];
					inv[12] = -a[4] * a[9] * a[14] + a[4] * a[10] * a[13] + a[8] * a[5] * a[14] - a[8] * a[6] * a[13] - a[12] * a[5] * a[10] + a[12] * a[6] * a[9];
					inv[1] = -a[1] * a[10] * a[15] + a[1] * a[11] * a[14] + a[9] * a[2] * a[15] - a[9] * a[3] * a[14] - a[13] * a[2] * a[11] + a[13] * a[3] * a[10];
					inv[5] = a[0] * a[10] * a[15] - a[0] * a[11] * a[14] - a[8] * a[2] * a[15] + a[8] * a[3] * a[14] + a[12] * a[2] * a[11] - a[12] * a[3] * a[10];
					inv[9] = -a[0] * a[9] * a[15] + a[0] * a[11] * a[13] + a[8] * a[1] * a[15] - a[8] * a[3] * a[13] - a[12] * a[1] * a[11] + a[12] * a[3] * a[9];
					inv[13] = a[0] * a[9] * a[14] - a[0] * a[10] * a[13] - a[8] * a[1] * a[14] + a[8] * a[2] * a[13] + a[12] * a[1] * a[10] - a[12] * a[2] * a[9];
					inv[2] = a[1] * a[6] * a[15] - a[1] * a[7] * a[14] - a[5] * a[2] * a[15] + a[5] * a[3] * a[14] + a[13] * a[2] * a[7] - a[13] * a[3] * a[6];
					inv[6] = -a[0] * a[6] * a[15] + a[0] * a[7] * a[14] + a[4] * a[2] * a[15] - a[4] * a[3] * a[14] - a[12] * a[2] * a[7] + a[12] * a[3] * a[6];
					inv[10] = a[0] * a[5] * a[15] - a[0] * a[7] * a[13] - a[4] * a[1] * a[15] + a[4] * a[3] * a[13] + a[12] * a[1] * a[7] - a[12] * a[3] * a[5];
					inv[14] = -a[0] * a[5] * a[14] + a[0] * a[6] * a[13] + a[4] * a[1] * a[14] - a[4] * a[2] * a[13] - a[12] * a[1] * a[6] + a[12] * a[2] * a[5];
					inv[3] = -a[1] * a[6] * a[11] + a[1] * a[7] * a[10] + a[5] * a[2] * a[11] - a[5] * a[3] * a[10] - a[9] * a[2] * a[7] + a[9] * a[3] * a[6];
					inv[7] = a[0] * a[6] * a[11] - a[0] * a[7] * a[10] - a[4] * a[2] * a[11] + a[4] * a[3] * a[10] + a[8] * a[2] * a[7] - a[8] * a[3] * a[6];
					inv[11] = -a[0] * a[5] * a[11] + a[0] * a[7] * a[9] + a[4] * a[1] * a[11] - a[4] * a[3] * a[9] - a[8] * a[1] * a[7] + a[8] * a[3] * a[5];
					inv[15] = a[0] * a[5] * a[10] - a[0] * a[6] * a[9] - a[4] * a[1] * a[10] + a[4] * a[2] * a[9] + a[8] * a[1] * a[6] - a[8] * a[2] * a[5];
					float det = a[0] * inv[0] + a[1] * inv[4] + a[2] * inv[8] + a[3] * inv[12];
					if (std::abs(det) < 1e-6f) return false;
					float invDet = 1.0f / det;
					float* dst = &outInv.m[0][0];
					for (int i = 0; i < 16; ++i) dst[i] = inv[i] * invDet;
					return true;
					};

				Matrix4x4 invVP{};
				if (Invert4x4(vp, invVP)) {
					float ndcX = (mx / static_cast<float>(WinApp::kWindowWidth)) * 2.0f - 1.0f;
					float ndcY = 1.0f - (my / static_cast<float>(WinApp::kWindowHeight)) * 2.0f;
					auto Unproject = [&](float nx, float ny, float nz) -> Vector3 {
						float x = nx * invVP.m[0][0] + ny * invVP.m[1][0] + nz * invVP.m[2][0] + invVP.m[3][0];
						float y = nx * invVP.m[0][1] + ny * invVP.m[1][1] + nz * invVP.m[2][1] + invVP.m[3][1];
						float z = nx * invVP.m[0][2] + ny * invVP.m[1][2] + nz * invVP.m[2][2] + invVP.m[3][2];
						float w = nx * invVP.m[0][3] + ny * invVP.m[1][3] + nz * invVP.m[2][3] + invVP.m[3][3];
						if (std::abs(w) > 1e-6f) { x /= w; y /= w; z /= w; }
						return { x, y, z };
						};
					Vector3 nearPt = Unproject(ndcX, ndcY, 0.0f);
					Vector3 farPt = Unproject(ndcX, ndcY, 1.0f);
					Vector3 dir = { farPt.x - nearPt.x, farPt.y - nearPt.y, farPt.z - nearPt.z };
					float planeY = particle_->GetCollider().groundY + 0.5f;
					float tHit = (std::abs(dir.y) > 1e-4f) ? ((planeY - nearPt.y) / dir.y) : 10.0f;
					tHit = std::clamp(tHit, 1.0f, 35.0f);
					Vector3 mouseWorld = {
						nearPt.x + dir.x * tHit,
						nearPt.y + dir.y * tHit,
						nearPt.z + dir.z * tHit
					};
					particle_->SetDesertMouseWorld(mouseWorld, true);
				}
			}
			else {
				particle_->SetDesertMouseWorld({ 0.0f, -10000.0f, 0.0f }, false);
			}
		}
		else {
			particle_->SetDesertModelCollider({ -10000.0f, -10000.0f }, 0.0f, false);
			particle_->SetDesertMouseWorld({ 0.0f, -10000.0f, 0.0f }, false);
		}
	} // ← if (particle_) をここで閉じる

	transform.rotate.x = sphereRotate[0] * (std::numbers::pi_v<float> / 180.0f);
	transform.rotate.y = sphereRotate[1] * (std::numbers::pi_v<float> / 180.0f);
	transform.rotate.z = sphereRotate[2] * (std::numbers::pi_v<float> / 180.0f);

	// 逆転置行列を求めるヘルパー（部分ピボット選択付き・90度回転時の破綻回避）
	auto MakeInverseTranspose = [](const Matrix4x4& m) -> Matrix4x4 {
		double a[4][8]{};
		for (int i = 0; i < 4; ++i) {
			for (int j = 0; j < 4; ++j) {
				a[i][j] = static_cast<double>(m.m[i][j]);
			}
			a[i][4 + i] = 1.0;
		}
		for (int i = 0; i < 4; ++i) {
			int pivotRow = i;
			double maxVal = std::abs(a[i][i]);
			for (int r = i + 1; r < 4; ++r) {
				double v = std::abs(a[r][i]);
				if (v > maxVal) {
					maxVal = v;
					pivotRow = r;
				}
			}
			if (maxVal < 1e-12) {
				return MakeIdentity4x4();
			}
			if (pivotRow != i) {
				for (int j = 0; j < 8; ++j) {
					std::swap(a[i][j], a[pivotRow][j]);
				}
			}
			double pivot = a[i][i];
			for (int j = 0; j < 8; ++j) {
				a[i][j] /= pivot;
			}
			for (int k = 0; k < 4; ++k) {
				if (k == i) continue;
				double factor = a[k][i];
				for (int j = 0; j < 8; ++j) {
					a[k][j] -= factor * a[i][j];
				}
			}
		}
		Matrix4x4 result{};
		for (int r = 0; r < 4; ++r) {
			for (int c = 0; c < 4; ++c) {
				result.m[r][c] = static_cast<float>(a[c][4 + r]);
			}
		}
		return result;
		};

	Matrix4x4 worldMatrix = MakeAffineMatrix(transform.scale, transform.rotate, transform.translate);
	Matrix4x4 worldViewProjectionMatrix = Multiply(worldMatrix, Multiply(viewMatrix, projectionMatrix));
	wvpData->WVP = worldViewProjectionMatrix;
	wvpData->World = worldMatrix;
	wvpData->WorldInverseTranspose = MakeInverseTranspose(worldMatrix);

	float length = std::sqrt(uiLightDirection[0] * uiLightDirection[0] +
		uiLightDirection[1] * uiLightDirection[1] +
		uiLightDirection[2] * uiLightDirection[2]);
	if (length > 0.0f) {
		directionalLightData->direction.x = uiLightDirection[0] / length;
		directionalLightData->direction.y = uiLightDirection[1] / length;
		directionalLightData->direction.z = uiLightDirection[2] / length;
	}
	else {
		directionalLightData->direction = { 0.0f, -1.0f, 0.0f };
	}

	uvScale.x = uiUVScale[0];
	uvScale.y = uiUVScale[1];
	uvRotate.z = uiUVRotate * (std::numbers::pi_v<float> / 180.0f);
	uvTranslate.x = uiUVTranslate[0];
	uvTranslate.y = uiUVTranslate[1];
	materialData->uvTransform = MakeUVTransformMatrix(uvScale, uvRotate, uvTranslate);

	spriteUVScale.x = uiSpriteUVScale[0];
	spriteUVScale.y = uiSpriteUVScale[1];
	spriteUVRotate.z = uiSpriteUVRotate * (std::numbers::pi_v<float> / 180.0f);
	spriteUVTranslate.x = uiSpriteUVTranslate[0];
	spriteUVTranslate.y = uiSpriteUVTranslate[1];
	spriteMaterialData->uvTransform = MakeUVTransformMatrix(spriteUVScale, spriteUVRotate, spriteUVTranslate);

	spriteTransform.translate.x = uiSpritePosition[0];
	spriteTransform.translate.y = uiSpritePosition[1];
	spriteTransform.scale.x = uiSpriteSize[0];
	spriteTransform.scale.y = uiSpriteSize[1];

	Matrix4x4 spriteWorldMatrix = MakeAffineMatrix(spriteTransform.scale, spriteTransform.rotate, spriteTransform.translate);
	Matrix4x4 sprite2DViewMatrix = MakeIdentity4x4();
	Matrix4x4 sprite2DProjectionMatrix = MakeOrthographicMatrix(0.0f, 1280.0f, 0.0f, 720.0f, 0.0f, 100.0f);
	spriteWvpData->WVP = Multiply(spriteWorldMatrix, Multiply(sprite2DViewMatrix, sprite2DProjectionMatrix));
	spriteWvpData->World = spriteWorldMatrix;
	spriteWvpData->WorldInverseTranspose = MakeInverseTranspose(spriteWorldMatrix);

	Matrix4x4 sphereWorldMatrix = MakeAffineMatrix(sphereTransform.scale, sphereTransform.rotate, sphereTransform.translate);
	sphereWvpData->WVP = Multiply(sphereWorldMatrix, Multiply(viewMatrix, projectionMatrix));
	sphereWvpData->World = sphereWorldMatrix;
	sphereWvpData->WorldInverseTranspose = MakeInverseTranspose(sphereWorldMatrix);

	sphereUVScale.x = uiSphereUVScale[0];
	sphereUVScale.y = uiSphereUVScale[1];
	sphereUVRotate.z = uiSphereUVRotate * (std::numbers::pi_v<float> / 180.0f);
	sphereUVTranslate.x = uiSphereUVTranslate[0];
	sphereUVTranslate.y = uiSphereUVTranslate[1];
	sphereMaterialData->uvTransform = MakeUVTransformMatrix(sphereUVScale, sphereUVRotate, sphereUVTranslate);

	float animDeltaTime = Time::GetDeltaTime();

	std::unordered_set<Model*> updatedAnimModels;
	for (auto& model : modelEntries) {
		if (!model) { continue; }
		if (updatedAnimModels.insert(model.get()).second) {
			model->UpdateAnimation(animDeltaTime);
		}
		for (auto& inst : model->instances) {
			if (inst.materialData) {
				inst.uvScale.x = inst.uiUVScale[0];
				inst.uvScale.y = inst.uiUVScale[1];
				inst.uvRotate.z = inst.uiUVRotate * (std::numbers::pi_v<float> / 180.0f);
				inst.uvTranslate.x = inst.uiUVTranslate[0];
				inst.uvTranslate.y = inst.uiUVTranslate[1];
				inst.materialData->uvTransform = MakeUVTransformMatrix(inst.uvScale, inst.uvRotate, inst.uvTranslate);
			}
			if (inst.wvpData) {
				Matrix4x4 mWorld = MakeAffineMatrix(inst.transform.scale, inst.transform.rotate, inst.transform.translate);
				inst.wvpData->WVP = Multiply(mWorld, Multiply(viewMatrix, projectionMatrix));
				inst.wvpData->World = mWorld;
				inst.wvpData->WorldInverseTranspose = MakeInverseTranspose(mWorld);
			}
		}
	}
}

void GameScene::OnDrawFileMenu() {
#ifdef USE_IMGUI
	if (ImGui::MenuItem("Save Scene", "S")) { SaveGameData(); }
	if (ImGui::MenuItem("Load Scene", "L")) { LoadGameData(); }
#endif
}

void GameScene::OnDrawWindowMenu() {
#ifdef USE_IMGUI
	ImGui::MenuItem("Toolbar", nullptr, &showToolbar_);
	ImGui::MenuItem("Hierarchy", nullptr, &showHierarchy_);
	ImGui::MenuItem("Inspector", nullptr, &showInspector_);
	ImGui::MenuItem("Content Browser", nullptr, &showContentBrowser_);
#endif
}

void GameScene::OnDrawEditorPanels() {
#ifdef USE_IMGUI
	DrawToolbarPanel();
	DrawHierarchyPanel();
	DrawInspectorPanel();
	contentBrowser_.Draw(&showContentBrowser_);
#endif
}

void GameScene::DrawToolbarPanel() {
#ifdef USE_IMGUI
	if (!showToolbar_) { return; }
	if (ImGui::Begin("Toolbar", &showToolbar_)) {

		if (ImGui::Button("Save", ImVec2(64, 24))) {
			SaveGameData();
		}
		ImGui::SameLine();
		if (ImGui::Button("Load", ImVec2(64, 24))) {
			LoadGameData();
		}
		ImGui::SameLine();
		ImGui::Checkbox("Debug Camera (Tab)", &isDebugCamera);
		ImGui::SameLine();

		ImGui::SetNextItemWidth(200.0f);
		const char* sceneModeNames[] = {
			"0: Default (Models)",
			"1: Desert",
			"2: Spring Petals",
			"3: Night Storm",
			"4: Snowscape",
			"5: Cyberpunk",
			"6: World"
		};
		ImGui::Combo("Scene Mode (1-7)", &sceneMode_, sceneModeNames, IM_ARRAYSIZE(sceneModeNames));

		ImGui::SameLine();
		ImGui::Checkbox("ImGui Demo (All Features)", &showDemoWindow_);

		ImGui::SameLine();
		if (ImGui::Button("Reset Layout")) {
			resetDockLayout_ = true;
		}

		ImGui::SameLine();
		bool paused = Time::IsPaused();
		if (ImGui::Button(paused ? "Resume" : "Pause", ImVec2(68, 24))) {
			Time::SetPaused(!paused);
		}
		ImGui::SameLine();
		float timeScale = Time::GetTimeScale();
		ImGui::SetNextItemWidth(90.0f);
		if (ImGui::SliderFloat("Speed", &timeScale, 0.0f, 3.0f, "%.2fx")) {
			Time::SetTimeScale(timeScale);
		}
		ImGui::SameLine();
		ImGui::Text("FPS: %.1f", Time::GetFPS());
	}
	ImGui::End();
#endif
}

void GameScene::DrawHierarchyPanel() {
#ifdef USE_IMGUI
	ImGui::Begin("Hierarchy");

	// クイック追加メニュー（Unityの「+」ボタン風）
	if (ImGui::Button("+ Add OBJ Model")) {
		ImGui::OpenPopup("AddModelPopup");
	}
	if (ImGui::BeginPopup("AddModelPopup")) {
		static const char* presetModels[] = {
			"suzanne", "player", "enemy", "teapot", "multiMaterial", "bunny", "multiMesh", "fence", "plane", "world"
		};
		for (const char* name : presetModels) {
			if (ImGui::MenuItem(name)) {
				auto newModel = Model::CreateFromOBJ(name, true);
				if (newModel) {
					modelEntries.push_back(newModel);
					selectedTarget_ = InspectorTarget::Model;
					selectedModelIndex_ = static_cast<int>(modelEntries.size()) - 1;
					selectedMeshIndex_ = 0;
				}
			}
		}
		ImGui::EndPopup();
	}
	ImGui::Separator();

	// --- OBJ モデル一覧 ---
	if (ImGui::CollapsingHeader("OBJ Models", ImGuiTreeNodeFlags_DefaultOpen)) {
		for (int i = 0; i < static_cast<int>(modelEntries.size()); ++i) {
			ImGui::PushID(i);
			bool isSelected = (selectedTarget_ == InspectorTarget::Model && selectedModelIndex_ == i);
			std::string label = std::format("{} [{}]", modelEntries[i]->name, i);

			if (ImGui::Selectable(label.c_str(), isSelected)) {
				selectedTarget_ = InspectorTarget::Model;
				selectedModelIndex_ = i;
				selectedMeshIndex_ = 0;
			}

			// 右クリックメニュー（複製・削除）
			if (ImGui::BeginPopupContextItem()) {
				if (ImGui::MenuItem("Duplicate")) {
					auto dup = !modelEntries[i]->sourcePath.empty()
						? Model::CreateFromFile(modelEntries[i]->sourcePath, modelEntries[i]->name)
						: Model::CreateFromOBJ(modelEntries[i]->name, true);
					if (dup) {
						modelEntries.push_back(dup);
						selectedTarget_ = InspectorTarget::Model;
						selectedModelIndex_ = static_cast<int>(modelEntries.size()) - 1;
						selectedMeshIndex_ = 0;
					}
				}
				if (ImGui::MenuItem("Delete")) {
					if (modelEntries[i] == playerModel_) {
						playerModel_.reset();
					}
					if (modelEntries[i] == worldModel_) {
						worldModel_.reset();
					}
					modelEntries.erase(modelEntries.begin() + i);
					if (selectedModelIndex_ == i) {
						selectedTarget_ = InspectorTarget::None;
						selectedModelIndex_ = -1;
					}
					else if (selectedModelIndex_ > i) {
						selectedModelIndex_--;
					}
					ImGui::EndPopup();
					ImGui::PopID();
					break;
				}
				ImGui::EndPopup();
			}
			ImGui::PopID();
		}
	}

	// --- シーン内オブジェクト一覧 ---
	if (ImGui::CollapsingHeader("Scene Objects", ImGuiTreeNodeFlags_DefaultOpen)) {
		if (ImGui::Selectable("Central Model (Plane)", selectedTarget_ == InspectorTarget::CentralPlane)) {
			selectedTarget_ = InspectorTarget::CentralPlane;
		}
		if (ImGui::Selectable("Sphere", selectedTarget_ == InspectorTarget::Sphere)) {
			selectedTarget_ = InspectorTarget::Sphere;
		}
		if (ImGui::Selectable("Sprite (2D)", selectedTarget_ == InspectorTarget::Sprite)) {
			selectedTarget_ = InspectorTarget::Sprite;
		}
		if (ImGui::Selectable("Directional Light", selectedTarget_ == InspectorTarget::DirectionalLight)) {
			selectedTarget_ = InspectorTarget::DirectionalLight;
		}
		if (ImGui::Selectable("Point Light", selectedTarget_ == InspectorTarget::PointLight)) {
			selectedTarget_ = InspectorTarget::PointLight;
		}
		if (ImGui::Selectable("Spot Light", selectedTarget_ == InspectorTarget::SpotLight)) {
			selectedTarget_ = InspectorTarget::SpotLight;
		}
		if (ImGui::Selectable("Particle System", selectedTarget_ == InspectorTarget::Particle)) {
			selectedTarget_ = InspectorTarget::Particle;
		}
		if (ImGui::Selectable("Post Process", selectedTarget_ == InspectorTarget::PostProcess)) {
			selectedTarget_ = InspectorTarget::PostProcess;
		}
		if (ImGui::Selectable("Audio (Sound)", selectedTarget_ == InspectorTarget::Sound)) {
			selectedTarget_ = InspectorTarget::Sound;
		}
	}

	// 余白への .obj / .gltf / .glb ドラッグ&ドロップでモデル追加
	ImGui::Separator();
	ImGui::TextDisabled("Drop .obj / .gltf / .glb here to add model");
	ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, std::max(40.0f, ImGui::GetContentRegionAvail().y)));
	if (ImGui::BeginDragDropTarget()) {
		if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM")) {
			std::string droppedPath(static_cast<const char*>(payload->Data));
			std::filesystem::path p(droppedPath);
			std::string ext = p.extension().string();
			std::transform(ext.begin(), ext.end(), ext.begin(),
				[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

			if (ext == ".obj" || ext == ".gltf" || ext == ".glb") {
				auto newModel = Model::CreateFromFile(droppedPath);
				if (newModel) {
					modelEntries.push_back(newModel);
					selectedTarget_ = InspectorTarget::Model;
					selectedModelIndex_ = static_cast<int>(modelEntries.size()) - 1;
					selectedMeshIndex_ = 0;
				}
			}
		}
		ImGui::EndDragDropTarget();
	}

	ImGui::End();
#endif
}

void GameScene::DrawInspectorPanel() {
#ifdef USE_IMGUI
	static const char* blendModeNames[] = {
		"None", "Normal", "Add", "Subtract", "Multiply", "Screen"
	};
	static const char* lightingTypes3[] = { "None (0)", "Lambert (1)", "Half Lambert (2)" };
	static const char* lightingTypes5[] = { "None (0)", "Lambert (1)", "Half Lambert (2)", "Phong (3)", "Blinn-Phong (4)" };

	auto DrawTextureDropTarget = [](const char* label, D3D12_GPU_DESCRIPTOR_HANDLE& targetHandle, int* resetIndex = nullptr) {
		ImGui::Button(label, ImVec2(220.0f, 30.0f));
		if (ImGui::BeginDragDropTarget()) {
			if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("CONTENT_BROWSER_ITEM")) {
				std::string droppedPath(static_cast<const char*>(payload->Data));
				std::filesystem::path p(droppedPath);
				std::string ext = p.extension().string();
				std::transform(ext.begin(), ext.end(), ext.begin(),
					[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

				if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp") {
					targetHandle = TextureManager::GetInstance()->LoadTextureAndCreateSRV(droppedPath);
					if (resetIndex) { *resetIndex = 0; }
				}
			}
			ImGui::EndDragDropTarget();
		}
		if (targetHandle.ptr != 0 && !resetIndex) {
			ImGui::SameLine();
			if (ImGui::Button((std::string("Reset##") + label).c_str())) {
				targetHandle.ptr = 0;
			}
		}
		};

	ImGui::Begin("Inspector");

	switch (selectedTarget_) {
	case InspectorTarget::None:
		ImGui::TextDisabled("Select an object in Hierarchy.");
		ImGui::TextDisabled("Drag & drop .obj from Content Browser into Hierarchy to spawn.");
		break;

	case InspectorTarget::Model:
		if (selectedModelIndex_ >= 0 && selectedModelIndex_ < static_cast<int>(modelEntries.size())) {
			auto& model = modelEntries[selectedModelIndex_];
			ImGui::Text("OBJ Model: %s", model->name.c_str());
			ImGui::Separator();

			if (!model->instances.empty()) {
				if (model->instances.size() > 1) {
					ImGui::SliderInt("Mesh Index", &selectedMeshIndex_, 0, static_cast<int>(model->instances.size()) - 1);
				}
				selectedMeshIndex_ = std::clamp(selectedMeshIndex_, 0, static_cast<int>(model->instances.size()) - 1);
				auto& inst = model->instances[selectedMeshIndex_];

				ImGui::Checkbox("Visible", &inst.visible);
				int blendIdx = static_cast<int>(inst.blendMode);
				if (ImGui::Combo("Blend Mode", &blendIdx, blendModeNames, IM_ARRAYSIZE(blendModeNames))) {
					inst.blendMode = static_cast<BlendMode>(blendIdx);
				}

				if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::DragFloat3("Position", &inst.transform.translate.x, 0.05f);
					ImGui::DragFloat3("Rotation", &inst.transform.rotate.x, 0.02f);
					ImGui::DragFloat3("Scale", &inst.transform.scale.x, 0.02f, 0.01f, 50.0f);
				}
				if (inst.materialData && ImGui::CollapsingHeader("Material & Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::ColorEdit4("Color", &inst.materialData->color.x);
					int lighting = inst.materialData->enableLighting;
					if (ImGui::Combo("Lighting Mode", &lighting, lightingTypes5, IM_ARRAYSIZE(lightingTypes5))) {
						inst.materialData->enableLighting = lighting;
					}
					ImGui::DragFloat("Shininess", &inst.materialData->shininess, 0.5f, 1.0f, 256.0f);
				}
				if (ImGui::CollapsingHeader("UV Transform")) {
					ImGui::DragFloat2("UV Scale", inst.uiUVScale, 0.05f, 0.1f, 10.0f);
					ImGui::DragFloat("UV Rotate", &inst.uiUVRotate, 1.0f, -360.0f, 360.0f);
					ImGui::DragFloat2("UV Translate", inst.uiUVTranslate, 0.05f, -5.0f, 5.0f);
				}
				if (ImGui::CollapsingHeader("Texture", ImGuiTreeNodeFlags_DefaultOpen)) {
					ImGui::RadioButton("Default / Dropped", &inst.textureIndex, 0); ImGui::SameLine();
					ImGui::RadioButton("MonsterBall", &inst.textureIndex, 1); ImGui::SameLine();
					ImGui::RadioButton("uvChecker", &inst.textureIndex, 2);
					DrawTextureDropTarget("Drop PNG Here (Model)", inst.defaultSrvGpuHandle, &inst.textureIndex);
				}

				if (model->hasSkinning || !model->animations.empty()) {
					if (ImGui::CollapsingHeader("Animation", ImGuiTreeNodeFlags_DefaultOpen)) {
						ImGui::Text("Skinning: %s | Bones: %zu | Clips: %zu",
							model->hasSkinning ? "Yes" : "No",
							model->skeleton.joints.size(),
							model->animations.size());

						if (model->skeleton.joints.size() > kMaxBones) {
							ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
								"Warning: Bones exceed kMaxBones (%u).", kMaxBones);
						}

						if (!model->animations.empty()) {
							size_t safeIdx = std::min(model->currentAnimationIndex, model->animations.size() - 1);
							std::string currentName = model->GetAnimationName(safeIdx);
							if (ImGui::BeginCombo("Clip", currentName.c_str())) {
								for (size_t aIdx = 0; aIdx < model->animations.size(); ++aIdx) {
									bool isSelected = (safeIdx == aIdx);
									std::string clipLabel = std::format("{}##anim_{}", model->GetAnimationName(aIdx), aIdx);
									if (ImGui::Selectable(clipLabel.c_str(), isSelected)) {
										model->PlayAnimation(aIdx, model->loopAnimation, true);
									}
									if (isSelected) {
										ImGui::SetItemDefaultFocus();
									}
								}
								ImGui::EndCombo();
							}

							if (ImGui::Button(model->isPlayingAnimation ? "Pause" : "Play", ImVec2(72.0f, 0.0f))) {
								model->isPlayingAnimation = !model->isPlayingAnimation;
							}
							ImGui::SameLine();
							if (ImGui::Button("Restart", ImVec2(72.0f, 0.0f))) {
								model->PlayAnimation(safeIdx, model->loopAnimation, true);
							}
							ImGui::SameLine();
							ImGui::Checkbox("Loop", &model->loopAnimation);

							float duration = model->animations[safeIdx].duration;
							if (duration > 0.0f) {
								if (ImGui::SliderFloat("Time (s)", &model->animationTime, 0.0f, duration, "%.2f")) {
									model->UpdateAnimation(0.0f);
								}
							}
						}
						else {
							ImGui::TextDisabled("Rigged mesh (no animation clips found).");
						}
					}
				}

				// 砂漠モード時の playerModel_ コライダー設定
				if (sceneMode_ == 1 && model == playerModel_) {
					if (ImGui::CollapsingHeader("Desert Collider", ImGuiTreeNodeFlags_DefaultOpen)) {
						ImGui::DragFloat3("Collider Offset", &playerColliderOffset_.x, 0.05f, -10.0f, 10.0f);
						ImGui::DragFloat("Collider Radius", &playerColliderBaseRadius_, 0.05f, 0.1f, 10.0f);
						if (particle_) {
							ImGui::Text("Sand Hit Count: %u", particle_->GetCollisionHitCount());
						}
					}
				}
			}
		}
		break;

	case InspectorTarget::CentralPlane:
		ImGui::Checkbox("Show Central Model", &showModel);
		if (showModel) {
			int blendIdx = static_cast<int>(planeBlendMode_);
			if (ImGui::Combo("Blend Mode", &blendIdx, blendModeNames, IM_ARRAYSIZE(blendModeNames))) {
				planeBlendMode_ = static_cast<BlendMode>(blendIdx);
			}
			if (ImGui::CollapsingHeader("Material & Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::ColorEdit4("Color", &materialData->color.x);
				int lightingType = materialData->enableLighting;
				if (ImGui::Combo("Lighting Mode", &lightingType, lightingTypes5, IM_ARRAYSIZE(lightingTypes5))) {
					materialData->enableLighting = lightingType;
				}
				ImGui::DragFloat("Shininess", &materialData->shininess, 0.5f, 1.0f, 256.0f);
			}
			if (ImGui::CollapsingHeader("Transform & UV", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::DragFloat3("Rotate", sphereRotate, 1.0f, 0.0f, 360.0f);
				ImGui::DragFloat2("UV Scale", uiUVScale, 0.05f, 0.1f, 10.0f);
				ImGui::DragFloat("UV Rotate", &uiUVRotate, 1.0f, -360.0f, 360.0f);
				ImGui::DragFloat2("UV Translate", uiUVTranslate, 0.05f, -5.0f, 5.0f);
			}
			if (ImGui::CollapsingHeader("Texture", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::Checkbox("Use MonsterBall Texture", &useMonsterBall)) {
					customPlaneTexture_.ptr = 0;
				}
				DrawTextureDropTarget("Drop PNG Here (Plane)", customPlaneTexture_);
			}
		}
		break;

	case InspectorTarget::Sphere:
		ImGui::Checkbox("Show Sphere", &showSphere);
		if (showSphere) {
			int blendIdx = static_cast<int>(sphereBlendMode_);
			if (ImGui::Combo("Blend Mode", &blendIdx, blendModeNames, IM_ARRAYSIZE(blendModeNames))) {
				sphereBlendMode_ = static_cast<BlendMode>(blendIdx);
			}
			if (ImGui::CollapsingHeader("Material & Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::ColorEdit4("Color", &sphereMaterialData->color.x);
				int sphereLighting = sphereMaterialData->enableLighting;
				if (ImGui::Combo("Lighting Mode", &sphereLighting, lightingTypes5, IM_ARRAYSIZE(lightingTypes5))) {
					sphereMaterialData->enableLighting = sphereLighting;
				}
				ImGui::DragFloat("Shininess", &sphereMaterialData->shininess, 0.5f, 1.0f, 256.0f);
			}
			if (ImGui::CollapsingHeader("Transform & UV", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::DragFloat3("Position", &sphereTransform.translate.x, 0.05f);
				ImGui::DragFloat3("Scale", &sphereTransform.scale.x, 0.05f, 0.1f, 10.0f);
				ImGui::DragFloat2("UV Scale", uiSphereUVScale, 0.05f, 0.1f, 10.0f);
				ImGui::DragFloat("UV Rotate", &uiSphereUVRotate, 1.0f, -360.0f, 360.0f);
				ImGui::DragFloat2("UV Translate", uiSphereUVTranslate, 0.05f, -5.0f, 5.0f);
			}
			if (ImGui::CollapsingHeader("Texture", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::RadioButton("uvChecker", &sphereTextureIndex, 0)) { customSphereTexture_.ptr = 0; } ImGui::SameLine();
				if (ImGui::RadioButton("MonsterBall", &sphereTextureIndex, 1)) { customSphereTexture_.ptr = 0; } ImGui::SameLine();
				if (ImGui::RadioButton("Model", &sphereTextureIndex, 2)) { customSphereTexture_.ptr = 0; }
				DrawTextureDropTarget("Drop PNG Here (Sphere)", customSphereTexture_);
			}
		}
		break;

	case InspectorTarget::Sprite:
		ImGui::Checkbox("Show Sprite", &showSprite);
		if (showSprite) {
			int blendIdx = static_cast<int>(spriteBlendMode_);
			if (ImGui::Combo("Blend Mode", &blendIdx, blendModeNames, IM_ARRAYSIZE(blendModeNames))) {
				spriteBlendMode_ = static_cast<BlendMode>(blendIdx);
			}
			if (ImGui::CollapsingHeader("Material & Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::ColorEdit4("Color", &spriteMaterialData->color.x);
				int spriteLighting = spriteMaterialData->enableLighting;
				if (ImGui::Combo("Lighting Mode", &spriteLighting, lightingTypes3, IM_ARRAYSIZE(lightingTypes3))) {
					spriteMaterialData->enableLighting = spriteLighting;
				}
			}
			if (ImGui::CollapsingHeader("Screen Position & Size", ImGuiTreeNodeFlags_DefaultOpen)) {
				ImGui::DragFloat2("Position (px)", uiSpritePosition, 1.0f, 0.0f, 1280.0f);
				ImGui::DragFloat2("Size (px)", uiSpriteSize, 1.0f, 1.0f, 1280.0f);
			}
			if (ImGui::CollapsingHeader("UV Transform")) {
				ImGui::DragFloat2("UV Scale", uiSpriteUVScale, 0.05f, 0.1f, 10.0f);
				ImGui::DragFloat("UV Rotate", &uiSpriteUVRotate, 1.0f, -360.0f, 360.0f);
				ImGui::DragFloat2("UV Translate", uiSpriteUVTranslate, 0.05f, -5.0f, 5.0f);
			}
			if (ImGui::CollapsingHeader("Texture", ImGuiTreeNodeFlags_DefaultOpen)) {
				if (ImGui::RadioButton("uvChecker", &spriteTextureIndex, 0)) { customSpriteTexture_.ptr = 0; } ImGui::SameLine();
				if (ImGui::RadioButton("MonsterBall", &spriteTextureIndex, 1)) { customSpriteTexture_.ptr = 0; } ImGui::SameLine();
				if (ImGui::RadioButton("Model", &spriteTextureIndex, 2)) { customSpriteTexture_.ptr = 0; }
				DrawTextureDropTarget("Drop PNG Here (Sprite)", customSpriteTexture_);
			}
		}
		break;

	case InspectorTarget::DirectionalLight:
		ImGui::Text("Directional Light");
		ImGui::Separator();
		ImGui::ColorEdit4("Color", &directionalLightData->color.x);
		ImGui::SliderFloat3("Direction", uiLightDirection, -1.0f, 1.0f);
		ImGui::SliderFloat("Intensity", &directionalLightData->intensity, 0.0f, 5.0f);
		break;

	case InspectorTarget::PointLight:
		LightManger::GetInstance()->DrawPointLightImGui();
		break;
	
	case InspectorTarget::SpotLight:
		LightManger::GetInstance()->DrawSpotLightImGui();
		break;

	case InspectorTarget::Particle:
		ImGui::Checkbox("Show Particle", &showParticles);
		if (showParticles && particle_) {
			particle_->DrawImGui();
		}
		break;

	case InspectorTarget::PostProcess:
		PostProcessManager::GetInstance()->DrawImGui();
		break;

	case InspectorTarget::Sound:
		ImGui::Text("Audio Control");
		ImGui::Separator();
		if (ImGui::Button("Play Fanfare", ImVec2(140, 32))) {
			soundManager->SoundPlayWave(soundData);
		}
		break;
	}

	ImGui::End();
#endif
}

void GameScene::Draw() {
	ID3D12GraphicsCommandList* commandList = ctx_.dxCommon->GetCommandList();

	// PreDraw() 後の開いているコマンドリストで Compute Shader を実行する
	if (particle_ && (showParticles || sceneMode_ != 0)) {
		particle_->Update(commandList, viewMatrix, projectionMatrix);
	}

	LightManger::GetInstance()->SetCameraPosition(debugCamera.GetTranslation());

	// モード1~6: 専用演出モード
	if (sceneMode_ != 0) {
		// Worldモード(6)の描画
		if (sceneMode_ == 6) {
			if (worldModel_) {
				Model::PreDraw();
				worldModel_->Draw();
				Model::PostDraw();
			}
			return;
		}

		if (sceneMode_ != 1) {
			DrawBackground(commandList);
		}
		if (sceneMode_ == 1 && playerModel_) {
			Model::PreDraw();
			playerModel_->Draw();
			Model::PostDraw();
		}
		if (particle_) {
			particle_->Draw(commandList, whiteTextureHandle);
			commandList->SetGraphicsRootSignature(rootSignature_);
		}
		return;
	}

	for (auto& model : modelEntries) {
		Model::PreDraw();
		model->Draw();
		Model::PostDraw();
	}

	if (showModel && planeModel && !planeModel->instances.empty()) {
		BlendManager::GetInstance()->SetPipelineState(commandList, planeBlendMode_);

		auto& inst = planeModel->instances[0];
		D3D12_GPU_DESCRIPTOR_HANDLE currentTextureHandle = useMonsterBall ? textureSrvHandleGPU2 : textureSrvHandleGPU1;
		if (customPlaneTexture_.ptr != 0) {
			currentTextureHandle = customPlaneTexture_;
		}
		LightManger::GetInstance()->Bind(commandList);
		commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		commandList->SetGraphicsRootConstantBufferView(0, materialResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootConstantBufferView(1, directionalLightResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootConstantBufferView(2, wvpResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootDescriptorTable(3, currentTextureHandle);
		commandList->SetGraphicsRootConstantBufferView(7, defaultSkinningResource_->GetGPUVirtualAddress());
		commandList->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
		commandList->DrawInstanced(inst.vertexCount, 1, 0, 0);
	}

	if (showSphere) {
		BlendManager::GetInstance()->SetPipelineState(commandList, sphereBlendMode_);
		LightManger::GetInstance()->SetCameraPosition(debugCamera.GetTranslation());
		LightManger::GetInstance()->Bind(commandList);

		D3D12_GPU_DESCRIPTOR_HANDLE currentSphereTextureHandle = textureSrvHandleGPU3;
		if (sphereTextureIndex == 1) {
			currentSphereTextureHandle = textureSrvHandleGPU2;
		}
		else if (sphereTextureIndex == 2) {
			currentSphereTextureHandle = textureSrvHandleGPU1;
		}
		if (customSphereTexture_.ptr != 0) {
			currentSphereTextureHandle = customSphereTexture_;
		}

		commandList->SetGraphicsRootConstantBufferView(0, sphereMaterialResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootConstantBufferView(1, directionalLightResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootConstantBufferView(2, sphereWvpResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootDescriptorTable(3, currentSphereTextureHandle);
		commandList->SetGraphicsRootConstantBufferView(7, defaultSkinningResource_->GetGPUVirtualAddress());
		commandList->IASetVertexBuffers(0, 1, &sphereVertexBufferView);
		commandList->DrawInstanced(static_cast<UINT>(sphereVertices.size()), 1, 0, 0);
	}

	if (particle_ && showParticles) {
		// 引数を省略することで particle.obj に設定されたマテリアル(circle.png)を使用
		particle_->Draw(commandList);
		commandList->SetGraphicsRootSignature(rootSignature_);
	}

	if (showSprite && planeModel && !planeModel->instances.empty()) {
		BlendManager::GetInstance()->SetPipelineState(commandList, spriteBlendMode_);

		auto& inst = planeModel->instances[0];
		D3D12_GPU_DESCRIPTOR_HANDLE currentSpriteTextureHandle = textureSrvHandleGPU3;
		if (spriteTextureIndex == 1) {
			currentSpriteTextureHandle = textureSrvHandleGPU2;
		}
		else if (spriteTextureIndex == 2) {
			currentSpriteTextureHandle = textureSrvHandleGPU1;
		}
		if (customSpriteTexture_.ptr != 0) {
			currentSpriteTextureHandle = customSpriteTexture_;
		}

		LightManger::GetInstance()->Bind(commandList);
		commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		commandList->SetGraphicsRootConstantBufferView(0, spriteMaterialResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootConstantBufferView(1, directionalLightResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootConstantBufferView(2, spriteWvpResource->GetGPUVirtualAddress());
		commandList->SetGraphicsRootDescriptorTable(3, currentSpriteTextureHandle);
		commandList->SetGraphicsRootConstantBufferView(7, defaultSkinningResource_->GetGPUVirtualAddress());
		commandList->IASetVertexBuffers(0, 1, &inst.vertexBufferView);
		commandList->DrawInstanced(inst.vertexCount, 1, 0, 0);
	}
}

void GameScene::InitializeBackground(ID3D12Device* device) {
	// white1x1.png が存在すれば読み込み、無ければメモリ上で1x1白テクスチャを生成する
	std::error_code ec;
	if (std::filesystem::exists("Resources/white1x1.png", ec) && !ec) {
		whiteTextureHandle = TextureManager::GetInstance()->LoadTextureAndCreateSRV("Resources/white1x1.png");
	}
	else {
		D3D12_RESOURCE_DESC resourceDesc{};
		resourceDesc.Width = 1;
		resourceDesc.Height = 1;
		resourceDesc.MipLevels = 1;
		resourceDesc.DepthOrArraySize = 1;
		resourceDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
		resourceDesc.SampleDesc.Count = 1;
		resourceDesc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;

		D3D12_HEAP_PROPERTIES heapProperties{};
		heapProperties.Type = D3D12_HEAP_TYPE_CUSTOM;
		heapProperties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
		heapProperties.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;

		HRESULT hr = device->CreateCommittedResource(
			&heapProperties,
			D3D12_HEAP_FLAG_NONE,
			&resourceDesc,
			D3D12_RESOURCE_STATE_GENERIC_READ,
			nullptr,
			IID_PPV_ARGS(&whiteTextureResource_));
		assert(SUCCEEDED(hr));

		uint32_t whitePixel = 0xFFFFFFFF;
		hr = whiteTextureResource_->WriteToSubresource(0, nullptr, &whitePixel, sizeof(uint32_t), sizeof(uint32_t));
		assert(SUCCEEDED(hr));

		whiteSrvIndex_ = srvManager_->Allocate();
		srvManager_->CreateSRVforTexture2D(whiteSrvIndex_, whiteTextureResource_.Get(), DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 1);
		whiteTextureHandle = srvManager_->GetGPUDescriptorHandle(whiteSrvIndex_);
	}

	// クリップ空間(-1~1)いっぱいの板 = 1xのテクスチャを1280x720に引き伸ばす。
	// z=0.99 でパーティクル(z=0.5)より奥。時計回りなのでカリングされない
	const Vector3 n = { 0.0f, 0.0f, -1.0f };
	VertexData v[6] = {
		{ { -1.0f,  1.0f, 0.99f, 1.0f }, 0.0f, 0.0f, n },
		{ {  1.0f,  1.0f, 0.99f, 1.0f }, 1.0f, 0.0f, n },
		{ { -1.0f, -1.0f, 0.99f, 1.0f }, 0.0f, 1.0f, n },
		{ { -1.0f, -1.0f, 0.99f, 1.0f }, 0.0f, 1.0f, n },
		{ {  1.0f,  1.0f, 0.99f, 1.0f }, 1.0f, 0.0f, n },
		{ {  1.0f, -1.0f, 0.99f, 1.0f }, 1.0f, 1.0f, n },
	};
	bgVertexResource = CreateBufferResource(device, sizeof(v));
	bgVertexBufferView.BufferLocation = bgVertexResource->GetGPUVirtualAddress();
	bgVertexBufferView.SizeInBytes = sizeof(v);
	bgVertexBufferView.StrideInBytes = sizeof(VertexData);
	VertexData* vertData = nullptr;
	bgVertexResource->Map(0, nullptr, reinterpret_cast<void**>(&vertData));
	std::memcpy(vertData, v, sizeof(v));

	bgMaterialResource = CreateBufferResource(device, sizeof(Material));
	bgMaterialResource->Map(0, nullptr, reinterpret_cast<void**>(&bgMaterialData));
	bgMaterialData->color = Vector4(1.0f, 1.0f, 1.0f, 1.0f);
	bgMaterialData->enableLighting = 0;
	bgMaterialData->uvTransform = MakeIdentity4x4();

	bgWvpResource = CreateBufferResource(device, sizeof(TransformationMatrix));
	TransformationMatrix* wvp = nullptr;
	bgWvpResource->Map(0, nullptr, reinterpret_cast<void**>(&wvp));
	wvp->WVP = MakeIdentity4x4();
	wvp->World = MakeIdentity4x4();
	wvp->WorldInverseTranspose = MakeIdentity4x4();
}

void GameScene::DrawBackground(ID3D12GraphicsCommandList* commandList) {
	bgMaterialData->color = particle_->GetBackground();

	BlendManager::GetInstance()->SetPipelineState(commandList, kBlendModeNormal);
	commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	LightManger::GetInstance()->Bind(commandList);
	commandList->SetGraphicsRootConstantBufferView(0, bgMaterialResource->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(1, directionalLightResource->GetGPUVirtualAddress());
	commandList->SetGraphicsRootConstantBufferView(2, bgWvpResource->GetGPUVirtualAddress());
	commandList->SetGraphicsRootDescriptorTable(3, whiteTextureHandle);
	commandList->SetGraphicsRootConstantBufferView(7, defaultSkinningResource_->GetGPUVirtualAddress());
	commandList->IASetVertexBuffers(0, 1, &bgVertexBufferView);
	commandList->DrawInstanced(6, 1, 0, 0);
}