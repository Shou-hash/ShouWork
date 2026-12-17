#include "TextureManager.h"
#include "Engine/Base/DirectXCommon.h"
#include "Engine/Base/SrvManager.h"
#include "Engine/Base/ConvertString.h"
#include <algorithm>
#include <cassert>
#include <cctype>
#include <filesystem>
#include <cstring>

TextureManager* TextureManager::GetInstance() {
    static TextureManager instance;
    return &instance;
}

void TextureManager::Initialize(DirectXCommon* dxCommon, SrvManager* srvManager) {
    assert(dxCommon);
    assert(srvManager);
    directXCommon_ = dxCommon;
    srvManager_ = srvManager;
}

std::string TextureManager::NormalizePath(const std::string& filePath) {
    return std::filesystem::path(filePath).lexically_normal().generic_string();
}

void TextureManager::LoadTexture(const std::string& filePath) {
    const std::string key = NormalizePath(filePath);

    // 読み込み済みチェック
    if (textureDatas_.contains(key)) {
        return;
    }

    assert(directXCommon_ && srvManager_ && "TextureManager::Initialize が呼び出されていません。");

    // 1. テクスチャファイルの読み込み（失敗時はクラッシュせずスキップ）
    DirectX::ScratchImage mipImages{};
    if (!LoadTextureFile(key, mipImages)) {
        return;
    }
    const DirectX::TexMetadata& metadata = mipImages.GetMetadata();

    // 2. Resource の生成
    Microsoft::WRL::ComPtr<ID3D12Resource> resource = CreateTextureResource(directXCommon_->GetDevice(), metadata);
    if (!resource) {
        return;
    }

    // 3. テクスチャデータの転送
    UploadTextureData(resource.Get(), mipImages, directXCommon_->GetDevice(), directXCommon_->GetCommandList());

    // 4. テクスチャデータをマップに追加
    TextureData& textureData = textureDatas_[key];
    textureData.metadata = metadata;
    textureData.resource = resource;

    // SrvManager から SRV インデックスを割り当ててハンドルを取得
    textureData.srvIndex = srvManager_->Allocate();
    textureData.srvHandleCPU = srvManager_->GetCPUDescriptorHandle(textureData.srvIndex);
    textureData.srvHandleGPU = srvManager_->GetGPUDescriptorHandle(textureData.srvIndex);

    // SRV の生成
    srvManager_->CreateSRVforTexture2D(
        textureData.srvIndex,
        textureData.resource.Get(),
        metadata.format,
        static_cast<UINT>(metadata.mipLevels)
    );
}

D3D12_GPU_DESCRIPTOR_HANDLE TextureManager::LoadTextureAndCreateSRV(const std::string& filePath) {
    const std::string key = NormalizePath(filePath);
    LoadTexture(key);
    auto it = textureDatas_.find(key);
    if (it == textureDatas_.end()) {
        return D3D12_GPU_DESCRIPTOR_HANDLE{ 0 };
    }
    return it->second.srvHandleGPU;
}

D3D12_GPU_DESCRIPTOR_HANDLE TextureManager::LoadTextureFromMemoryAndCreateSRV(
    const std::string& cacheKey,
    const uint8_t* data,
    size_t dataSize,
    uint32_t uncompressedWidth,
    uint32_t uncompressedHeight,
    const std::string& formatHint)
{
    if (cacheKey.empty() || !data || dataSize == 0) {
        return D3D12_GPU_DESCRIPTOR_HANDLE{ 0 };
    }

    auto it = textureDatas_.find(cacheKey);
    if (it != textureDatas_.end()) {
        return it->second.srvHandleGPU;
    }

    assert(directXCommon_ && srvManager_ && "TextureManager::Initialize が呼び出されていません。");

    DirectX::ScratchImage image{};
    HRESULT hr = E_FAIL;

    if (uncompressedWidth > 0 && uncompressedHeight > 0) {
        // 非圧縮 RGBA8 データ
        hr = image.Initialize2D(DXGI_FORMAT_R8G8B8A8_UNORM, uncompressedWidth, uncompressedHeight, 1, 1);
        if (SUCCEEDED(hr)) {
            const DirectX::Image* img = image.GetImage(0, 0, 0);
            const size_t srcRowBytes = static_cast<size_t>(uncompressedWidth) * 4;
            if (img && dataSize >= srcRowBytes * uncompressedHeight) {
                for (uint32_t y = 0; y < uncompressedHeight; ++y) {
                    std::memcpy(img->pixels + static_cast<size_t>(y) * img->rowPitch, data + static_cast<size_t>(y) * srcRowBytes, srcRowBytes);
                }
            }
            else {
                hr = E_FAIL;
            }
        }
    }
    else {
        // 圧縮画像バイナリ (PNG / JPG / DDS / TGA 等)
        std::string hint = formatHint;
        std::transform(hint.begin(), hint.end(), hint.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
            });

        if (hint == "dds" || hint == ".dds") {
            hr = DirectX::LoadFromDDSMemory(data, dataSize, DirectX::DDS_FLAGS_NONE, nullptr, image);
        }
        else if (hint == "tga" || hint == ".tga") {
            hr = DirectX::LoadFromTGAMemory(data, dataSize, nullptr, image);
        }
        else {
            hr = DirectX::LoadFromWICMemory(data, dataSize, DirectX::WIC_FLAGS_NONE, nullptr, image);
        }
    }

    if (FAILED(hr)) {
        return D3D12_GPU_DESCRIPTOR_HANDLE{ 0 };
    }

    // ミップマップ生成
    DirectX::ScratchImage mipImages{};
    const DirectX::TexMetadata& srcMeta = image.GetMetadata();
    if (srcMeta.mipLevels > 1 || DirectX::IsCompressed(srcMeta.format) || (srcMeta.width <= 1 && srcMeta.height <= 1)) {
        mipImages = std::move(image);
    }
    else {
        hr = DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), srcMeta, DirectX::TEX_FILTER_DEFAULT, 0, mipImages);
        if (FAILED(hr)) {
            mipImages = std::move(image);
        }
    }

    const DirectX::TexMetadata& metadata = mipImages.GetMetadata();
    Microsoft::WRL::ComPtr<ID3D12Resource> resource = CreateTextureResource(directXCommon_->GetDevice(), metadata);
    if (!resource) {
        return D3D12_GPU_DESCRIPTOR_HANDLE{ 0 };
    }

    UploadTextureData(resource.Get(), mipImages, directXCommon_->GetDevice(), directXCommon_->GetCommandList());

    TextureData& textureData = textureDatas_[cacheKey];
    textureData.metadata = metadata;
    textureData.resource = resource;
    textureData.srvIndex = srvManager_->Allocate();
    textureData.srvHandleCPU = srvManager_->GetCPUDescriptorHandle(textureData.srvIndex);
    textureData.srvHandleGPU = srvManager_->GetGPUDescriptorHandle(textureData.srvIndex);

    srvManager_->CreateSRVforTexture2D(
        textureData.srvIndex,
        textureData.resource.Get(),
        metadata.format,
        static_cast<UINT>(metadata.mipLevels)
    );

    return textureData.srvHandleGPU;
}

const DirectX::TexMetadata& TextureManager::GetMetaData(const std::string& filePath) {
    const std::string key = NormalizePath(filePath);
    assert(textureDatas_.contains(key));
    return textureDatas_[key].metadata;
}

uint32_t TextureManager::GetSrvIndex(const std::string& filePath) {
    const std::string key = NormalizePath(filePath);
    assert(textureDatas_.contains(key));
    return textureDatas_[key].srvIndex;
}

D3D12_GPU_DESCRIPTOR_HANDLE TextureManager::GetSrvHandleGPU(const std::string& filePath) {
    const std::string key = NormalizePath(filePath);
    assert(textureDatas_.contains(key));
    return textureDatas_[key].srvHandleGPU;
}

void TextureManager::Finalize() {
    textureDatas_.clear();
    directXCommon_ = nullptr;
    srvManager_ = nullptr;
}

bool TextureManager::LoadTextureFile(const std::string& filePath, DirectX::ScratchImage& outImages) {
    DirectX::ScratchImage image{};
    std::wstring filePathW = ConvertString(filePath);

    std::string ext = std::filesystem::path(filePath).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
        });

    HRESULT hr = E_FAIL;
    if (ext == ".dds") {
        hr = DirectX::LoadFromDDSFile(filePathW.c_str(), DirectX::DDS_FLAGS_NONE, nullptr, image);
    }
    else if (ext == ".tga") {
        hr = DirectX::LoadFromTGAFile(filePathW.c_str(), nullptr, image);
    }
    else {
        hr = DirectX::LoadFromWICFile(filePathW.c_str(), DirectX::WIC_FLAGS_NONE, nullptr, image);
    }

    if (FAILED(hr)) {
        return false;
    }

    const DirectX::TexMetadata& meta = image.GetMetadata();

    // すでにミップマップを持つDDS・圧縮形式・1x1画像はそのまま返す
    if (meta.mipLevels > 1 || DirectX::IsCompressed(meta.format) || (meta.width <= 1 && meta.height <= 1)) {
        outImages = std::move(image);
        return true;
    }

    DirectX::ScratchImage mipImages{};
    hr = DirectX::GenerateMipMaps(image.GetImages(), image.GetImageCount(), meta, DirectX::TEX_FILTER_DEFAULT, 0, mipImages);
    if (FAILED(hr)) {
        // ミップ生成非対応フォーマットの場合は元画像をそのまま使用
        outImages = std::move(image);
        return true;
    }

    outImages = std::move(mipImages);
    return true;
}

Microsoft::WRL::ComPtr<ID3D12Resource> TextureManager::CreateTextureResource(ID3D12Device* device, const DirectX::TexMetadata& metadata) {
    D3D12_RESOURCE_DESC resourceDesc{};
    resourceDesc.Width = static_cast<UINT64>(metadata.width);
    resourceDesc.Height = static_cast<UINT>(metadata.height);
    resourceDesc.MipLevels = static_cast<UINT16>(metadata.mipLevels);
    resourceDesc.DepthOrArraySize = static_cast<UINT16>(metadata.arraySize);
    resourceDesc.Format = metadata.format;
    resourceDesc.SampleDesc.Count = 1;
    resourceDesc.Dimension = static_cast<D3D12_RESOURCE_DIMENSION>(metadata.dimension);

    D3D12_HEAP_PROPERTIES heapProperties{};
    heapProperties.Type = D3D12_HEAP_TYPE_CUSTOM;
    heapProperties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;
    heapProperties.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;

    Microsoft::WRL::ComPtr<ID3D12Resource> resource = nullptr;
    HRESULT hr = device->CreateCommittedResource(
        &heapProperties,
        D3D12_HEAP_FLAG_NONE,
        &resourceDesc,
        D3D12_RESOURCE_STATE_GENERIC_READ,
        nullptr,
        IID_PPV_ARGS(&resource));

    if (FAILED(hr)) {
        return nullptr;
    }

    return resource;
}

void TextureManager::UploadTextureData(ID3D12Resource* texture, const DirectX::ScratchImage& mipImages, ID3D12Device* device, ID3D12GraphicsCommandList* commandList) {
    (void)device;
    (void)commandList;
    const DirectX::TexMetadata& metadata = mipImages.GetMetadata();
    for (size_t mip = 0; mip < metadata.mipLevels; ++mip) {
        const DirectX::Image* img = mipImages.GetImage(mip, 0, 0);
        if (!img) { continue; }
        HRESULT hr = texture->WriteToSubresource(static_cast<UINT>(mip), nullptr, img->pixels, static_cast<UINT>(img->rowPitch), static_cast<UINT>(img->slicePitch));
        assert(SUCCEEDED(hr));
    }
}