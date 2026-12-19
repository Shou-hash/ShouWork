#pragma once
#include <d3d12.h>
#include <dxcapi.h>
#include <wrl.h>
#include <array>

// スライド資料に基づくBlendMode定義
enum BlendMode {
	//!< ブレンドなし
	kBlendModeNone,
	//!< 通常αブレンド。デフォルト。Src * SrcA + Dest * (1 - SrcA)
	kBlendModeNormal,
	//!< 加算。Src * SrcA + Dest * 1
	kBlendModeAdd,
	//!< 減算。Dest * 1 - Src * SrcA
	kBlendModeSubtract,
	//!< 乗算。Src * 0 + Dest * Src
	kBlendModeMultily,
	//!< スクリーン。Src * (1 - Dest) + Dest * 1
	kBlendModeScreen,
	// 利用してはいけない
	kCountOfBlendMode,
};

class BlendManager {
public:
	static BlendManager* GetInstance();

	// 各ブレンドモードの設定（D3D12_BLEND_DESC）を生成する関数
	static D3D12_BLEND_DESC CreateBlendDesc(BlendMode blendMode);

	// 既存シグネチャ互換（背面カリング / 両面カリングの両方を自動生成）
	void Initialize(
		ID3D12Device* device,
		ID3D12RootSignature* rootSignature,
		IDxcBlob* vertexShaderBlob,
		IDxcBlob* pixelShaderBlob,
		DXGI_FORMAT rtvFormat,
		DXGI_FORMAT dsvFormat);

	// 任意: discard を含まない不透明専用PSで Early-Z 有効の PSO を追加生成する
	void InitializeOpaquePipelineStates(
		ID3D12Device* device,
		ID3D12RootSignature* rootSignature,
		IDxcBlob* vertexShaderBlob,
		IDxcBlob* opaquePixelShaderBlob,
		DXGI_FORMAT rtvFormat,
		DXGI_FORMAT dsvFormat);

	// キャッシュ比較用に PSO ポインタを直接取得
	ID3D12PipelineState* GetPipelineState(
		BlendMode blendMode,
		bool doubleSided = false,
		bool alphaCutout = true) const;

	// コマンドリストに指定条件の Pipeline State をセット
	void SetPipelineState(
		ID3D12GraphicsCommandList* commandList,
		BlendMode blendMode,
		bool doubleSided = false,
		bool alphaCutout = true);

	// 全PSOの解放
	void Finalize();

private:
	BlendManager() = default;
	~BlendManager() = default;

	void BuildPipelineSet(
		ID3D12Device* device,
		ID3D12RootSignature* rootSignature,
		IDxcBlob* vertexShaderBlob,
		IDxcBlob* pixelShaderBlob,
		DXGI_FORMAT rtvFormat,
		DXGI_FORMAT dsvFormat,
		D3D12_CULL_MODE cullMode,
		std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, kCountOfBlendMode>& outArray);

	std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, kCountOfBlendMode> pipelineStates_;
	std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, kCountOfBlendMode> pipelineStatesNoCull_;
	std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, kCountOfBlendMode> opaquePipelineStates_;
	std::array<Microsoft::WRL::ComPtr<ID3D12PipelineState>, kCountOfBlendMode> opaquePipelineStatesNoCull_;
};