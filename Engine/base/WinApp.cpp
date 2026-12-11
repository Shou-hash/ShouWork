#include "WinApp.h"
#include <dbghelp.h>
#include <strsafe.h>

#pragma comment(lib, "Dbghelp.lib")

#include "Engine/2d/ImGuiManager.h"

#ifdef USE_IMGUI
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
#endif

LONG WINAPI ExportDump(EXCEPTION_POINTERS* exception)
{
	SYSTEMTIME time;
	GetLocalTime(&time);

	wchar_t filePath[MAX_PATH] = { 0 };
	CreateDirectory(L"./Dumps", nullptr);

	StringCchPrintfW(filePath, MAX_PATH, L"./Dumps/%04d-%02d%02d-%02d%02d.dmp",
		time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute);

	HANDLE dumpFileHandle = CreateFileW(filePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);

	DWORD processId = GetCurrentProcessId();
	DWORD threadId = GetCurrentThreadId();

	MINIDUMP_EXCEPTION_INFORMATION minidumpInformation{};
	minidumpInformation.ThreadId = threadId;
	minidumpInformation.ExceptionPointers = exception;
	minidumpInformation.ClientPointers = TRUE;

	MiniDumpWriteDump(GetCurrentProcess(), processId, dumpFileHandle, MiniDumpNormal, &minidumpInformation, nullptr, nullptr);

	CloseHandle(dumpFileHandle);
	return EXCEPTION_EXECUTE_HANDLER;
}

LRESULT CALLBACK WinApp::WindowProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
#ifdef USE_IMGUI
	if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
		return true;
	}
#endif

	if (msg == WM_NCCREATE) {
		auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lparam);
		SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
		return DefWindowProc(hwnd, msg, wparam, lparam);
	}

	auto* self = reinterpret_cast<WinApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

	switch (msg) {
	case WM_SIZE:
		if (self && wparam != SIZE_MINIMIZED) {
			uint32_t w = LOWORD(lparam);
			uint32_t h = HIWORD(lparam);
			if (w > 0 && h > 0 && (w != self->clientWidth_ || h != self->clientHeight_)) {
				self->clientWidth_ = w;
				self->clientHeight_ = h;
				self->isResized_ = true;
			}
		}
		return 0;

	case WM_DESTROY:
		PostQuitMessage(0);
		return 0;
	}

	return DefWindowProc(hwnd, msg, wparam, lparam);
}

WinApp::~WinApp() {
	Finalize();
}

void WinApp::Initialize(const wchar_t* title) {
#ifdef USE_IMGUI
	// ウィンドウ生成前にDPIスケーリングを有効化（マルチモニタでのOS別ウィンドウ化に必須）
	ImGui_ImplWin32_EnableDpiAwareness();
#endif

	hInstance_ = GetModuleHandle(nullptr);

	wc_.lpfnWndProc = WindowProc;
	wc_.lpszClassName = L"CG2WindowClass";
	wc_.hInstance = hInstance_;
	wc_.hCursor = LoadCursor(nullptr, IDC_ARROW);
	RegisterClass(&wc_);

	RECT wrc = { 0, 0, kWindowWidth, kWindowHeight };
	AdjustWindowRect(&wrc, WS_OVERLAPPEDWINDOW, false);

	hwnd_ = CreateWindow(
		wc_.lpszClassName,
		title,
		WS_OVERLAPPEDWINDOW,
		CW_USEDEFAULT,
		CW_USEDEFAULT,
		wrc.right - wrc.left,
		wrc.bottom - wrc.top,
		nullptr,
		nullptr,
		hInstance_,
		this); // WM_NCCREATE で WinApp* を紐づけ

	ShowWindow(hwnd_, SW_SHOW);
}

bool WinApp::ProcessMessage() {
	MSG msg{};
	// while で毎フレーム全メッセージを消化（Multi-Viewportドラッグ時の引っかかり防止）
	while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
		if (msg.message == WM_QUIT) {
			return true;
		}
		TranslateMessage(&msg);
		DispatchMessage(&msg);
	}
	return false;
}

bool WinApp::ConsumeResize(uint32_t& outWidth, uint32_t& outHeight) {
	if (!isResized_ || clientWidth_ == 0 || clientHeight_ == 0) {
		return false;
	}
	isResized_ = false;
	outWidth = clientWidth_;
	outHeight = clientHeight_;
	return true;
}

void WinApp::Finalize() {
	if (hwnd_) {
		DestroyWindow(hwnd_);
		hwnd_ = nullptr;
	}
	if (hInstance_) {
		UnregisterClass(wc_.lpszClassName, hInstance_);
		hInstance_ = nullptr;
	}
}