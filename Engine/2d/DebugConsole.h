#pragma once
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>

enum class LogLevel : uint8_t {
	Info,
	Warning,
	Error,
};

class DebugConsole {
public:
	struct LogEntry {
		std::string timestamp;
		LogLevel level = LogLevel::Info;
		std::string text;
	};

public:
	static DebugConsole* GetInstance();

	// 便利な静的ログ出力（OutputDebugStringA + Console 両対応）
	static void LogInfo(const std::string& message);
	static void LogWarning(const std::string& message);
	static void LogError(const std::string& message);

	// 本体操作
	void AddLog(LogLevel level, const std::string& message, bool outputDebugString = true);
	void AddLogAutoLevel(const std::string& message, bool outputDebugString = false);
	void Clear();
	void Draw();

	// 表示状態（Window メニュー連携用）
	bool IsOpen() const { return showWindow_; }
	void SetOpen(bool open) { showWindow_ = open; }
	bool* GetOpenPtr() { return &showWindow_; }

	size_t GetMaxEntries() const { return maxEntries_; }
	void SetMaxEntries(size_t maxEntries) { maxEntries_ = maxEntries; }

private:
	DebugConsole() = default;
	~DebugConsole() { sDestroyed_ = true; }
	DebugConsole(const DebugConsole&) = delete;
	DebugConsole& operator=(const DebugConsole&) = delete;

	static std::string TrimTrailingNewlines(const std::string& message);
	static LogLevel DetectLevel(const std::string& message);
	static std::string MakeTimestamp();
	static const char* LevelToTag(LogLevel level);
	bool MatchesFilter(const LogEntry& entry) const;

private:
	inline static bool sDestroyed_ = false;

	std::mutex mutex_;
	std::deque<LogEntry> entries_;
	size_t maxEntries_ = 2000;

	bool showWindow_ = true;
	bool autoScroll_ = true;
	bool scrollToBottom_ = false;

	bool showInfo_ = true;
	bool showWarning_ = true;
	bool showError_ = true;
	char filterBuffer_[128] = {};
};