#include "ContentBrowserPanel.h"
#include "Engine/2d/ImGuiManager.h"
#include "Engine/2d/TextureManager.h"
#include <algorithm>
#include <cctype>

namespace {
	bool IsImageExtension(const std::filesystem::path& path) {
		std::string ext = path.extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(),
			[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp");
	}
}

void ContentBrowserPanel::Initialize(const std::filesystem::path& rootDirectory) {
	rootDirectory_ = rootDirectory;
	currentDirectory_ = rootDirectory_;

	auto loadIconOrFallback = [](const std::string& path, const std::string& fallback) {
		std::error_code ec;
		if (std::filesystem::exists(path, ec) && !ec) {
			return TextureManager::GetInstance()->LoadTextureAndCreateSRV(path);
		}
		return TextureManager::GetInstance()->LoadTextureAndCreateSRV(fallback);
		};

	directoryIcon_ = loadIconOrFallback("Resources/Icons/DirectoryIcon.png", "Resources/uvChecker.png");
	fileIcon_ = loadIconOrFallback("Resources/Icons/FileIcon.png", "Resources/uvChecker.png");
	cacheDirty_ = true;
}

void ContentBrowserPanel::Refresh() {
	cacheDirty_ = true;
}

void ContentBrowserPanel::RebuildDirectoryCache() {
	entries_.clear();
	cacheDirty_ = false;

	std::error_code ec;
	if (!std::filesystem::exists(currentDirectory_, ec) || ec) {
		return;
	}

	for (const auto& dirEntry : std::filesystem::directory_iterator(currentDirectory_, ec)) {
		EntryCache item{};
		item.path = dirEntry.path();
		item.filename = item.path.filename().string();
		item.genericPath = item.path.generic_string();
		item.isDirectory = dirEntry.is_directory();

		if (item.isDirectory) {
			item.icon = directoryIcon_;
		}
		else if (IsImageExtension(item.path)) {
			item.icon = TextureManager::GetInstance()->LoadTextureAndCreateSRV(item.genericPath);
		}
		else {
			item.icon = fileIcon_;
		}
		entries_.push_back(std::move(item));
	}

	// フォルダ優先・名前順でソート
	std::sort(entries_.begin(), entries_.end(), [](const EntryCache& a, const EntryCache& b) {
		if (a.isDirectory != b.isDirectory) {
			return a.isDirectory > b.isDirectory;
		}
		return a.filename < b.filename;
		});
}

void ContentBrowserPanel::Draw(bool* pOpen) {
#ifdef USE_IMGUI
	if (pOpen && !(*pOpen)) {
		return;
	}

	if (!ImGui::Begin("Content Browser", pOpen)) {
		ImGui::End();
		return;
	}

	if (cacheDirty_) {
		RebuildDirectoryCache();
	}

	// --- 上部バー：戻る / 更新 / パンくずリスト / 検索 ---
	if (currentDirectory_ != rootDirectory_) {
		if (ImGui::Button("<-")) {
			currentDirectory_ = currentDirectory_.parent_path();
			cacheDirty_ = true;
		}
		ImGui::SameLine();
	}
	if (ImGui::Button("Refresh")) {
		cacheDirty_ = true;
	}
	ImGui::SameLine();

	// パンくずリスト（各階層をクリックして直接移動）
	std::filesystem::path accumPath;
	const std::filesystem::path normalizedRoot = rootDirectory_.lexically_normal();
	int partIndex = 0;
	for (const auto& part : currentDirectory_) {
		accumPath /= part;
		if (partIndex > 0) {
			ImGui::SameLine();
			ImGui::TextUnformatted("/");
			ImGui::SameLine();
		}
		ImGui::PushID(partIndex++);
		if (ImGui::SmallButton(part.string().c_str())) {
			// rootDirectory_ より上位へ出ないよう相対パスで安全に判定
			std::filesystem::path rel = accumPath.lexically_normal().lexically_relative(normalizedRoot);
			if (!rel.empty() && *rel.begin() != "..") {
				currentDirectory_ = accumPath;
				cacheDirty_ = true;
			}
		}
		ImGui::PopID();
	}

	ImGui::SameLine();
	ImGui::SetNextItemWidth(180.0f);
	searchFilter_.Draw("Filter");
	ImGui::Separator();

	// --- サムネイルグリッド（BeginTable） ---
	float cellSize = thumbnailSize_ + padding_;
	float panelWidth = ImGui::GetContentRegionAvail().x;
	int columnCount = static_cast<int>(panelWidth / cellSize);
	if (columnCount < 1) {
		columnCount = 1;
	}

	const float footerHeight = ImGui::GetFrameHeightWithSpacing() + 8.0f;
	if (ImGui::BeginChild("##ContentGridScroll", ImVec2(0.0f, -footerHeight))) {
		if (ImGui::BeginTable("##ContentBrowserTable", columnCount, ImGuiTableFlags_None)) {
			for (const auto& item : entries_) {
				if (!searchFilter_.PassFilter(item.filename.c_str())) {
					continue;
				}

				ImGui::TableNextColumn();
				ImGui::PushID(item.filename.c_str());

				ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
				ImGui::ImageButton(
					"##icon",
					static_cast<ImTextureID>(item.icon.ptr),
					ImVec2(thumbnailSize_, thumbnailSize_)
				);
				ImGui::PopStyleColor();

				// ドラッグ元（ファイルのみ）
				if (!item.isDirectory && ImGui::BeginDragDropSource()) {
					ImGui::SetDragDropPayload(
						"CONTENT_BROWSER_ITEM",
						item.genericPath.c_str(),
						item.genericPath.size() + 1
					);
					ImGui::Image(static_cast<ImTextureID>(item.icon.ptr), ImVec2(48.0f, 48.0f));
					ImGui::SameLine();
					ImGui::TextUnformatted(item.filename.c_str());
					ImGui::EndDragDropSource();
				}

				// 右クリックメニュー（パスコピー）
				if (ImGui::BeginPopupContextItem()) {
					if (ImGui::MenuItem("Copy Path")) {
						ImGui::SetClipboardText(item.genericPath.c_str());
					}
					ImGui::EndPopup();
				}

				// フォルダをダブルクリックで移動
				if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
					if (item.isDirectory) {
						currentDirectory_ /= item.path.filename();
						cacheDirty_ = true;
					}
				}

				ImGui::TextWrapped("%s", item.filename.c_str());
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
	}
	ImGui::EndChild();

	// --- 下部ステータスバー ---
	ImGui::Separator();
	ImGui::Text("%zu items", entries_.size());
	ImGui::SameLine();
	ImGui::SetNextItemWidth(140.0f);
	ImGui::SliderFloat("Size", &thumbnailSize_, 32.0f, 256.0f, "%.0f");
	ImGui::SameLine();
	ImGui::SetNextItemWidth(100.0f);
	ImGui::SliderFloat("Pad", &padding_, 4.0f, 32.0f, "%.0f");

	ImGui::End();
#else
	(void)pOpen;
#endif
}