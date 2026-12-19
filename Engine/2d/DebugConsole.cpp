#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Engine/2d/DebugConsole.h"
#include "Engine/2d/ImGuiManager.h"

#include <Windows.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <ctime>
#include <format>
#include <vector>

DebugConsole* DebugConsole::GetInstance() {
	if (sDestroyed_) {
		return nullptr;
	}
	static DebugConsole instance;
	return &instance;
}

void DebugConsole::LogInfo(const std::string& message) {
	if (auto* console = GetInstance()) {
		console->AddLog(LogLevel::Info, message, true);
	}
}

void DebugConsole::LogWarning(const std::string& message) {
	if (auto* console = GetInstance()) {
		console->AddLog(LogLevel::Warning, message, true);
	}
}

void DebugConsole::LogError(const std::string& message) {
	if (auto* console = GetInstance()) {
		console->AddLog(LogLevel::Error, message, true);
	}
}

std::string DebugConsole::TrimTrailingNewlines(const std::string& message) {
	std::string result = message;
	while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) {
		result.pop_back();
	}
	return result;
}

LogLevel DebugConsole::DetectLevel(const std::string& message) {
	std::string lower = message;
	std::transform(lower.begin(), lower.end(), lower.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	if (lower.find("error") != std::string::npos ||
		lower.find("failed") != std::string::npos ||
		lower.find("assert") != std::string::npos) {
		return LogLevel::Error;
	}
	if (lower.find("warning") != std::string::npos ||
		lower.find("warn") != std::string::npos) {
		return LogLevel::Warning;
	}
	return LogLevel::Info;
}

std::string DebugConsole::MakeTimestamp() {
	auto now = std::chrono::system_clock::now();
	std::time_t tt = std::chrono::system_clock::to_time_t(now);
	std::tm localTm{};
	localtime_s(&localTm, &tt);
	return std::format("{:02d}:{:02d}:{:02d}", localTm.tm_hour, localTm.tm_min, localTm.tm_sec);
}

const char* DebugConsole::LevelToTag(LogLevel level) {
	switch (level) {
	case LogLevel::Warning: return "WARN";
	case LogLevel::Error:   return "ERROR";
	default:                return "INFO";
	}
}

void DebugConsole::AddLog(LogLevel level, const std::string& message, bool outputDebugString) {
	if (outputDebugString) {
		std::string debugLine = std::format("[{}] {}\n", LevelToTag(level), TrimTrailingNewlines(message));
		OutputDebugStringA(debugLine.c_str());
	}

	std::lock_guard<std::mutex> lock(mutex_);
	LogEntry entry;
	entry.timestamp = MakeTimestamp();
	entry.level = level;
	entry.text = TrimTrailingNewlines(message);
	entries_.push_back(std::move(entry));

	while (entries_.size() > maxEntries_) {
		entries_.pop_front();
	}
	scrollToBottom_ = true;
}

void DebugConsole::AddLogAutoLevel(const std::string& message, bool outputDebugString) {
	AddLog(DetectLevel(message), message, outputDebugString);
}

void DebugConsole::Clear() {
	std::lock_guard<std::mutex> lock(mutex_);
	entries_.clear();
}

bool DebugConsole::MatchesFilter(const LogEntry& entry) const {
	if (entry.level == LogLevel::Info && !showInfo_) { return false; }
	if (entry.level == LogLevel::Warning && !showWarning_) { return false; }
	if (entry.level == LogLevel::Error && !showError_) { return false; }

	if (filterBuffer_[0] == '\0') {
		return true;
	}

	std::string needle = filterBuffer_;
	std::transform(needle.begin(), needle.end(), needle.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	std::string haystack = entry.text;
	std::transform(haystack.begin(), haystack.end(), haystack.begin(),
		[](unsigned char c) { return static_cast<char>(std::tolower(c)); });

	return haystack.find(needle) != std::string::npos;
}

void DebugConsole::Draw() {
#ifdef USE_IMGUI
	if (!showWindow_) {
		return;
	}

	if (ImGui::Begin("Console", &showWindow_)) {
		std::vector<LogEntry> snapshot;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			snapshot.assign(entries_.begin(), entries_.end());
		}

		size_t infoCount = 0;
		size_t warnCount = 0;
		size_t errorCount = 0;
		for (const auto& entry : snapshot) {
			switch (entry.level) {
			case LogLevel::Info:    ++infoCount; break;
			case LogLevel::Warning: ++warnCount; break;
			case LogLevel::Error:   ++errorCount; break;
			}
		}

		if (ImGui::Button("Clear")) {
			Clear();
			snapshot.clear();
			infoCount = warnCount = errorCount = 0;
		}
		ImGui::SameLine();
		if (ImGui::Button("Copy")) {
			std::string copied;
			for (const auto& entry : snapshot) {
				if (!MatchesFilter(entry)) { continue; }
				copied += std::format("[{}] [{}] {}\n", entry.timestamp, LevelToTag(entry.level), entry.text);
			}
			ImGui::SetClipboardText(copied.c_str());
		}
		ImGui::SameLine();
		ImGui::Checkbox("Auto-scroll", &autoScroll_);

		ImGui::SameLine();
		ImGui::Checkbox(std::format("Info ({})##log_info", infoCount).c_str(), &showInfo_);
		ImGui::SameLine();
		ImGui::Checkbox(std::format("Warn ({})##log_warn", warnCount).c_str(), &showWarning_);
		ImGui::SameLine();
		ImGui::Checkbox(std::format("Error ({})##log_error", errorCount).c_str(), &showError_);

		ImGui::SameLine();
		ImGui::SetNextItemWidth(200.0f);
		ImGui::InputText("Filter", filterBuffer_, sizeof(filterBuffer_));

		ImGui::Separator();

		if (ImGui::BeginChild("LogScroll", ImVec2(0.0f, 0.0f), 0, ImGuiWindowFlags_HorizontalScrollbar)) {
			for (const auto& entry : snapshot) {
				if (!MatchesFilter(entry)) {
					continue;
				}

				ImVec4 color(0.88f, 0.88f, 0.90f, 1.0f);
				if (entry.level == LogLevel::Warning) {
					color = ImVec4(1.00f, 0.85f, 0.30f, 1.0f);
				}
				else if (entry.level == LogLevel::Error) {
					color = ImVec4(1.00f, 0.40f, 0.40f, 1.0f);
				}

				std::string line = std::format("[{}] [{}] {}", entry.timestamp, LevelToTag(entry.level), entry.text);
				ImGui::PushStyleColor(ImGuiCol_Text, color);
				ImGui::TextUnformatted(line.c_str());
				ImGui::PopStyleColor();
			}

			if (autoScroll_ && scrollToBottom_) {
				ImGui::SetScrollHereY(1.0f);
				scrollToBottom_ = false;
			}
		}
		ImGui::EndChild();
	}
	ImGui::End();
#endif
}