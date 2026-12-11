#include "Input.h"
#include <cstring>
#include "Engine/Base/WinApp.h"

void Input::Initialize(HINSTANCE hInstance, HWND hwnd) {
    hwnd_ = hwnd;
    HRESULT hr = DirectInput8Create(
        hInstance, DIRECTINPUT_VERSION, IID_IDirectInput8,
        reinterpret_cast<void**>(directInput_.GetAddressOf()), nullptr);
    assert(SUCCEEDED(hr));

    hr = directInput_->CreateDevice(GUID_SysKeyboard, keyboard_.GetAddressOf(), NULL);
    assert(SUCCEEDED(hr));

    hr = keyboard_->SetDataFormat(&c_dfDIKeyboard);
    assert(SUCCEEDED(hr));

    // Multi-Viewportで別OSウィンドウへ切り出したパネル操作中も入力を受け取るため BACKGROUND を使用
    // （他アプリ操作中の誤反応は Update() 内のプロセスIDチェックで防止）
    hr = keyboard_->SetCooperativeLevel(
        hwnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE);
    assert(SUCCEEDED(hr));
}

void Input::Update() {
    // 前フレームのキー状態を保存
    std::memcpy(keyPre_, key_, sizeof(key_));

    // 自プロセスのウィンドウ（メインまたは切り出しパネル）がフォアグラウンドでない場合は無効化
    HWND fgWnd = GetForegroundWindow();
    DWORD fgPid = 0;
    if (fgWnd) {
        GetWindowThreadProcessId(fgWnd, &fgPid);
    }
    if (fgPid != GetCurrentProcessId()) {
        std::memset(key_, 0, sizeof(key_));
        return;
    }

    // キーボードの入力状態を取得（失敗時はクリアして誤残留を防止）
    keyboard_->Acquire();
    HRESULT hr = keyboard_->GetDeviceState(sizeof(key_), key_);
    if (FAILED(hr)) {
        std::memset(key_, 0, sizeof(key_));
    }
}

bool Input::PushKey(uint8_t keyNumber) const {
    return key_[keyNumber] != 0;
}

bool Input::TriggerKey(uint8_t keyNumber) const {
    return (key_[keyNumber] != 0) && (keyPre_[keyNumber] == 0);
}
void Input::GetMousePos(float& x, float& y) const {
    POINT p{};
    RECT rc{};
    GetCursorPos(&p);
    ScreenToClient(hwnd_, &p);
    GetClientRect(hwnd_, &rc);
    // ウィンドウをリサイズされてもスワップチェーン(1280x720)基準に直す
    x = rc.right > 0 ? p.x * static_cast<float>(WinApp::kWindowWidth) / rc.right : 0.0f;
    y = rc.bottom > 0 ? p.y * static_cast<float>(WinApp::kWindowHeight) / rc.bottom : 0.0f;
}

bool Input::PushMouseLeft() const {
    return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
}
