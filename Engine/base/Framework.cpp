#include "Engine/Base/Framework.h"
#include "Engine/Base/SceneManager.h"
#include "Engine/3d/DebugDraw.h"
#include "Engine/3d/SceneEnvironment.h"
#include "Engine/3d/EffectRenderer.h"
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ScreenEffect.h"

void Framework::Initialize()
{
	CoInitializeEx(0, COINIT_MULTITHREADED);
	SetUnhandledExceptionFilter(ExportDump);

	// WinApp
	winApp_ = std::make_unique<WinApp>();
	winApp_->Initialize();

	// DirectXCommon
	dxCommon_ = std::make_unique<DirectXCommon>();
	dxCommon_->Initialize(winApp_.get());

	// SRVマネージャ
	srvManager_ = std::make_unique<SrvManager>();
	srvManager_->Initialize(dxCommon_.get());

	// Unity風 Scene ビュー用オフスクリーンレンダーターゲット初期化
	dxCommon_->InitializeSceneRenderTarget(srvManager_.get());

	// TextureManager
	TextureManager::GetInstance()->Initialize(dxCommon_.get(), srvManager_.get());

	// LightManger
	LightManger::GetInstance()->Initialize(dxCommon_->GetDevice());

	// ImGui(USE_IMGUI未定義のビルドでは中身が空)
	imguiManager_ = std::make_unique<ImGuiManager>();
	imguiManager_->Initialize(winApp_.get(), dxCommon_.get(), srvManager_.get());

	// DXC
	HRESULT hr = DxcCreateInstance(CLSID_DxcUtils, IID_PPV_ARGS(&dxcUtils_));
	assert(SUCCEEDED(hr));
	hr = DxcCreateInstance(CLSID_DxcCompiler, IID_PPV_ARGS(&dxcCompiler_));
	assert(SUCCEEDED(hr));
	hr = dxcUtils_->CreateDefaultIncludeHandler(&dxcIncludeHandler_);
	assert(SUCCEEDED(hr));

	// RootSignature・シェーダー・ブレンドPSO
	CreateRootSignature();

	Microsoft::WRL::ComPtr<IDxcBlob> vertexShaderBlob = CompileShader(L"Engine/Shaders/Object3D.VS.hlsl", L"vs_6_0", dxcUtils_.Get(), dxcCompiler_.Get(), dxcIncludeHandler_.Get());
	Microsoft::WRL::ComPtr<IDxcBlob> pixelShaderBlob = CompileShader(L"Engine/Shaders/Object3D.PS.hlsl", L"ps_6_0", dxcUtils_.Get(), dxcCompiler_.Get(), dxcIncludeHandler_.Get());

	BlendManager::GetInstance()->Initialize(
		dxCommon_->GetDevice(),
		rootSignature_.Get(),
		vertexShaderBlob.Get(),
		pixelShaderBlob.Get(),
		kSceneColorFormat,
		DXGI_FORMAT_D24_UNORM_S8_UINT
	);

	// 影・空・霧・水面の演出（Object3D シェーダーが参照するため、描画前に必ず初期化する）
	SceneEnvironment::GetInstance()->Initialize(
		dxCommon_.get(),
		srvManager_.get(),
		rootSignature_.Get(),
		dxcUtils_.Get(),
		dxcCompiler_.Get(),
		dxcIncludeHandler_.Get()
	);
	EffectRenderer::GetInstance()->Initialize(
		dxCommon_.get(),
		rootSignature_.Get(),
		dxcUtils_.Get(),
		dxcCompiler_.Get(),
		dxcIncludeHandler_.Get()
	);
	ScreenEffect::GetInstance()->Initialize(
		dxCommon_.get(),
		rootSignature_.Get(),
		dxcUtils_.Get(),
		dxcCompiler_.Get(),
		dxcIncludeHandler_.Get()
	);

	Time::Initialize();

	PostProcessManager::GetInstance()->Initialize(
		dxCommon_.get(),
		srvManager_.get(),
		dxcUtils_.Get(),
		dxcCompiler_.Get(),
		dxcIncludeHandler_.Get()
	);
	dxCommon_->SetSceneDisplaySrvHandle(PostProcessManager::GetInstance()->GetOutputSrvHandle());

	DebugDraw::GetInstance()->Initialize(
		dxCommon_.get(),
		dxcUtils_.Get(),
		dxcCompiler_.Get(),
		dxcIncludeHandler_.Get()
	);

	input_ = std::make_unique<Input>();
	input_->Initialize(winApp_->GetHInstance(), winApp_->GetHwnd());

	gamePad_ = std::make_unique<DirectInput>();
	gamePad_->Initialize();

	sound_ = Sound::GetInstance();
	sound_->Initialize();

	// シーンへ渡すエンジン層の機能
	sceneContext_ =
	{
		winApp_.get(), dxCommon_.get(),
		srvManager_.get(), dxcUtils_.Get(),
		dxcCompiler_.Get(), dxcIncludeHandler_.Get(),
		rootSignature_.Get()
	};

	// その後に Input / GamePad / Sound を代入する
	sceneContext_.input = input_.get();
	sceneContext_.gamePad = gamePad_.get();
	sceneContext_.sound = sound_;

	DebugConsole::LogInfo("Framework initialized (Input / GamePad / Sound ready).");
}

void Framework::Finalize()
{
	BlendManager::GetInstance()->Finalize();

	// GPU実行完了を待ってから安全に破棄（Multi-Viewport含む）
	if (dxCommon_) {
		dxCommon_->WaitForGPU();
	}

	SceneManager::GetInstance()->Finalize();
	ModelLoader::Finalize();
	LightManger::GetInstance()->Finalize();
	ScreenEffect::GetInstance()->Finalize();
	EffectRenderer::GetInstance()->Finalize();
	SceneEnvironment::GetInstance()->Finalize();
	PostProcessManager::GetInstance()->Finalize();
	DebugDraw::GetInstance()->Finalize();
	sceneFactory_.reset();
	imguiManager_->Finalize();
	TextureManager::GetInstance()->Finalize();
	if (dxCommon_) {
		dxCommon_->Finalize();
	}
	winApp_->Finalize();

	gamePad_.reset();
	input_.reset();
	// Sound 側に Finalize() / 終了関数を実装している場合はここで呼び出す
	sound_ = nullptr;

	CoUninitialize();
}

void Framework::Update()
{
	// ウィンドウが閉じられたら即終了リクエスト（余計なImGuiフレームを回さない）
	if (winApp_->ProcessMessage()) {
		endRequest_ = true;
		return;
	}

	// メインウィンドウがリサイズされたらスワップチェーンを追従
	uint32_t newW = 0, newH = 0;
	if (winApp_->ConsumeResize(newW, newH)) {
		dxCommon_->ResizeSwapChain(newW, newH);
	}

	Time::Update();

	DebugDraw::GetInstance()->Clear();

	// ImGui受付 → シーンマネージャの更新(切り替え + 実行中シーン) → 受付終了
	imguiManager_->Begin();

	if (input_) {
		input_->Update();
	}
	if (gamePad_) {
		gamePad_->Update();
	}

	SceneManager::GetInstance()->Update();
	imguiManager_->End();
}

void Framework::Run()
{
	// ゲームの初期化
	Initialize();

	while (true) {
		// 毎フレーム更新
		Update();
		// 終了リクエストが来たら抜ける
		if (IsEndRequest()) {
			break;
		}
		// 描画
		Draw();
	}

	// ゲームの終了
	Finalize();
}

void Framework::CreateRootSignature()
{
	D3D12_ROOT_SIGNATURE_DESC descriptionRootSignature{};
	descriptionRootSignature.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;

	D3D12_DESCRIPTOR_RANGE descriptorRange[1] = {};
	descriptorRange[0].BaseShaderRegister = 0;
	descriptorRange[0].NumDescriptors = 1;
	descriptorRange[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
	descriptorRange[0].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;

	D3D12_ROOT_PARAMETER rootParameters[11] = {};
	// [0] Material (b0 / Pixel)
	rootParameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[0].Descriptor.ShaderRegister = 0;

	// [1] DirectionalLight (b1 / Pixel)
	rootParameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[1].Descriptor.ShaderRegister = 1;

	// [2] TransformationMatrix (b0 / Vertex)
	rootParameters[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	rootParameters[2].Descriptor.ShaderRegister = 0;

	// [3] Texture SRV (t0 / Pixel)
	rootParameters[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
	rootParameters[3].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[3].DescriptorTable.pDescriptorRanges = descriptorRange;
	rootParameters[3].DescriptorTable.NumDescriptorRanges = _countof(descriptorRange);

	// [4] Camera (b2 / Pixel)
	rootParameters[4].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[4].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[4].Descriptor.ShaderRegister = 2;

	// [5] PointLight (b3 / Pixel)
	rootParameters[5].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[5].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[5].Descriptor.ShaderRegister = 3;

	// [6] SpotLight (b4 / Pixel)
	rootParameters[6].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[6].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
	rootParameters[6].Descriptor.ShaderRegister = 4;

	// [7] SkinningBuffer (b1 / Vertex)
	rootParameters[7].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[7].ShaderVisibility = D3D12_SHADER_VISIBILITY_VERTEX;
	rootParameters[7].Descriptor.ShaderRegister = 1;

	// [8] Environment (b5 / 全シェーダー)
	rootParameters[8].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
	rootParameters[8].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
	rootParameters[8].Descriptor.ShaderRegister = 5;

	// [9] シャドウマップ (t1 / Pixel), [10] Scene の深度 (t2 / Pixel)
	D3D12_DESCRIPTOR_RANGE environmentRanges[2] = {};
	for (UINT i = 0; i < _countof(environmentRanges); ++i) {
		environmentRanges[i].BaseShaderRegister = 1 + i;
		environmentRanges[i].NumDescriptors = 1;
		environmentRanges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
		environmentRanges[i].OffsetInDescriptorsFromTableStart = D3D12_DESCRIPTOR_RANGE_OFFSET_APPEND;
		rootParameters[9 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
		rootParameters[9 + i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
		rootParameters[9 + i].DescriptorTable.pDescriptorRanges = &environmentRanges[i];
		rootParameters[9 + i].DescriptorTable.NumDescriptorRanges = 1;
	}

	descriptionRootSignature.pParameters = rootParameters;
	descriptionRootSignature.NumParameters = _countof(rootParameters);

	D3D12_STATIC_SAMPLER_DESC staticSamplers[2] = {};
	staticSamplers[0].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
	staticSamplers[0].AddressU = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSamplers[0].AddressV = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSamplers[0].AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP;
	staticSamplers[0].ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
	staticSamplers[0].MaxLOD = D3D12_FLOAT32_MAX;
	staticSamplers[0].ShaderRegister = 0;
	staticSamplers[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	// s1: 影の比較用（影の範囲の外は「影なし」とする）
	staticSamplers[1].Filter = D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT;
	staticSamplers[1].AddressU = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
	staticSamplers[1].AddressV = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
	staticSamplers[1].AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER;
	staticSamplers[1].BorderColor = D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE;
	staticSamplers[1].ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	staticSamplers[1].MaxLOD = D3D12_FLOAT32_MAX;
	staticSamplers[1].ShaderRegister = 1;
	staticSamplers[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

	descriptionRootSignature.pStaticSamplers = staticSamplers;
	descriptionRootSignature.NumStaticSamplers = _countof(staticSamplers);

	Microsoft::WRL::ComPtr<ID3DBlob> signatureBlob;
	Microsoft::WRL::ComPtr<ID3DBlob> errorBlob;
	HRESULT hr = D3D12SerializeRootSignature(&descriptionRootSignature, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, &errorBlob);
	assert(SUCCEEDED(hr));

	hr = dxCommon_->GetDevice()->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(), IID_PPV_ARGS(&rootSignature_));
	assert(SUCCEEDED(hr));
}
