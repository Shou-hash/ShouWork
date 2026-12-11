#pragma once
#include <Windows.h>
#include <cstdint>

LONG WINAPI ExportDump(EXCEPTION_POINTERS* exception);

class WinApp {
public:
	static constexpr int32_t kWindowWidth = 1280;
	static constexpr int32_t kWindowHeight = 720;

public:
	static LRESULT CALLBACK WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);

public:
	WinApp() = default;
	~WinApp();

	void Initialize(const wchar_t* title = L"LE2C_14_ショウ_ズーウェン");
	bool ProcessMessage();
	void Finalize();

	// ウィンドウリサイズ発生時に新サイズを受け取る（最小化時はfalse）
	bool ConsumeResize(uint32_t& outWidth, uint32_t& outHeight);

	HWND GetHwnd() const { return hwnd_; }
	HINSTANCE GetHInstance() const { return hInstance_; }
	uint32_t GetClientWidth() const { return clientWidth_; }
	uint32_t GetClientHeight() const { return clientHeight_; }

private:
	HWND hwnd_ = nullptr;
	WNDCLASS wc_{};
	HINSTANCE hInstance_ = nullptr;

	uint32_t clientWidth_ = kWindowWidth;
	uint32_t clientHeight_ = kWindowHeight;
	bool isResized_ = false;
};