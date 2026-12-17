#pragma once
#include "Engine/Base/Common.h"
#include <d3d12.h>
#include <wrl.h>

class Model;

// ライティング方式の定義
enum LightingMode {
	kLightingNone = 0,        // ライティングなし
	kLightingLambert = 1,     // Lambert反射
	kLightingHalfLambert = 2, // Half Lambert反射
	kLightingPhong = 3,       // Phong Reflection Model (拡散反射 + 鏡面反射)
	kLightingBlinnPhong = 4,  // Blinn-Phong Reflection Model (ハーフベクトルによる鏡面反射)
};

class LightManger {
public:
	static LightManger* GetInstance();

	/// <summary>
	/// 初期化（平行光源・カメラ・ポイントライト・スポットライト用定数バッファの生成）
	/// </summary>
	void Initialize(ID3D12Device* device);

	/// <summary>
	/// 終了処理（定数バッファの解放）
	/// </summary>
	void Finalize();

	/// <summary>
	/// 描画コマンドリストへライティング用定数バッファ（b1: 平行光源, b2: カメラ座標, b3: ポイントライト, b4: スポットライト）をセット
	/// </summary>
	void Bind(ID3D12GraphicsCommandList* commandList);

	/// <summary>
	/// ImGuiによるライティング・鏡面反射パラメータの調整UI
	/// </summary>
	void DrawImGui(Model* targetModel = nullptr);

	/// <summary>
	/// ImGuiによるポイントライトパラメータ単体の調整UI
	/// </summary>
	void DrawPointLightImGui();

	/// <summary>
	/// ImGuiによるスポットライトパラメータ単体の調整UI
	/// </summary>
	void DrawSpotLightImGui();

	// =========================================================
	// 平行光源（DirectionalLight）の設定・取得
	// =========================================================
	void SetLightColor(const Vector4& color);
	void SetLightDirection(const Vector3& direction);
	void SetLightIntensity(float intensity);

	const Vector4& GetLightColor() const { return directionalLightData_->color; }
	const Vector3& GetLightDirection() const { return directionalLightData_->direction; }
	float GetLightIntensity() const { return directionalLightData_->intensity; }
	ID3D12Resource* GetDirectionalLightResource() const { return directionalLightResource_.Get(); }

	// 外部で作成した平行光源リソースを使用する場合の登録用
	void SetExternalDirectionalLightResource(ID3D12Resource* lightResource) { externalLightResource_ = lightResource; }

	// =========================================================
	// ポイントライト（PointLight）の設定・取得
	// =========================================================
	void SetPointLightColor(const Vector4& color);
	void SetPointLightPosition(const Vector3& position);
	void SetPointLightIntensity(float intensity);
	void SetPointLightRadius(float radius);
	void SetPointLightDecay(float decay);

	const Vector4& GetPointLightColor() const { return pointLightData_->color; }
	const Vector3& GetPointLightPosition() const { return pointLightData_->position; }
	float GetPointLightIntensity() const { return pointLightData_->intensity; }
	float GetPointLightRadius() const { return pointLightData_->radius; }
	float GetPointLightDecay() const { return pointLightData_->decay; }
	ID3D12Resource* GetPointLightResource() const { return pointLightResource_.Get(); }

	// 外部で作成したポイントライトリソースを使用する場合の登録用
	void SetExternalPointLightResource(ID3D12Resource* pointLightResource) { externalPointLightResource_ = pointLightResource; }

	// =========================================================
	// スポットライト（SpotLight）の設定・取得
	// =========================================================
	void SetSpotLightColor(const Vector4& color);
	void SetSpotLightPosition(const Vector3& position);
	void SetSpotLightIntensity(float intensity);
	void SetSpotLightDirection(const Vector3& direction);
	void SetSpotLightDistance(float distance);
	void SetSpotLightDecay(float decay);
	void SetSpotLightCosAngle(float cosAngle);
	void SetSpotLightCosFalloffStart(float cosFalloffStart);

	const Vector4& GetSpotLightColor() const { return spotLightData_->color; }
	const Vector3& GetSpotLightPosition() const { return spotLightData_->position; }
	float GetSpotLightIntensity() const { return spotLightData_->intensity; }
	const Vector3& GetSpotLightDirection() const { return spotLightData_->direction; }
	float GetSpotLightDistance() const { return spotLightData_->distance; }
	float GetSpotLightDecay() const { return spotLightData_->decay; }
	float GetSpotLightCosAngle() const { return spotLightData_->cosAngle; }
	float GetSpotLightCosFalloffStart() const { return spotLightData_->cosFalloffStart; }
	ID3D12Resource* GetSpotLightResource() const { return spotLightResource_.Get(); }

	// 外部で作成したスポットライトリソースを使用する場合の登録用
	void SetExternalSpotLightResource(ID3D12Resource* spotLightResource) { externalSpotLightResource_ = spotLightResource; }

	// =========================================================
	// カメラ座標・鏡面反射（Phong / Blinn-Phong）パラメータの設定・取得
	// =========================================================
	void SetCameraPosition(const Vector3& worldPosition);
	const Vector3& GetCameraPosition() const { return cameraData_->worldPosition; }

	void SetDefaultLightingMode(int32_t mode) { defaultLightingMode_ = mode; }
	int32_t GetDefaultLightingMode() const { return defaultLightingMode_; }

	void SetDefaultShininess(float shininess) { defaultShininess_ = shininess; }
	float GetDefaultShininess() const { return defaultShininess_; }

	// 指定したモデルの全メッシュにライティング設定と光沢度を反映
	void ApplyMaterialSettings(Model* model, int32_t lightingMode, float shininess);

private:
	LightManger() = default;
	~LightManger() = default;
	LightManger(const LightManger&) = delete;
	LightManger& operator=(const LightManger&) = delete;

private:
	// 平行光源用リソース (register(b1))
	Microsoft::WRL::ComPtr<ID3D12Resource> directionalLightResource_;
	DirectionalLight* directionalLightData_ = nullptr;
	ID3D12Resource* externalLightResource_ = nullptr;

	// カメラ座標用リソース (register(b2))
	Microsoft::WRL::ComPtr<ID3D12Resource> cameraResource_;
	CameraForGPU* cameraData_ = nullptr;

	// ポイントライト用リソース (register(b3))
	Microsoft::WRL::ComPtr<ID3D12Resource> pointLightResource_;
	PointLight* pointLightData_ = nullptr;
	ID3D12Resource* externalPointLightResource_ = nullptr;

	// スポットライト用リソース (register(b4))
	Microsoft::WRL::ComPtr<ID3D12Resource> spotLightResource_;
	SpotLight* spotLightData_ = nullptr;
	ID3D12Resource* externalSpotLightResource_ = nullptr;

	// デフォルトのライティング設定（Blinn-Phong / 光沢度）
	int32_t defaultLightingMode_ = kLightingBlinnPhong;
	float defaultShininess_ = 40.0f;
};