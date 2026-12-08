#pragma once

#include "pch.h"
#include "SettingsObserver.h"

class FrameDrawer;

// Extracted directly from Microsoft PowerToys AlwaysOnTop/WindowBorder.h
class WindowBorder : public SettingsObserver
{
    explicit WindowBorder(HWND window);
    WindowBorder(WindowBorder&& other) = default;

public:
    static std::unique_ptr<WindowBorder> Create(HWND window, HINSTANCE hinstance);
    ~WindowBorder();

    void UpdateBorderPosition() const;
    void UpdateBorderProperties() const;

protected:
    static LRESULT CALLBACK s_WndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) noexcept
    {
        auto thisRef = reinterpret_cast<WindowBorder*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if ((thisRef == nullptr) && (message == WM_CREATE))
        {
            auto createStruct = reinterpret_cast<LPCREATESTRUCTW>(lparam);
            thisRef = static_cast<WindowBorder*>(createStruct->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(thisRef));
        }

        return (thisRef != nullptr) ? thisRef->WndProc(message, wparam, lparam) :
                                      DefWindowProcW(window, message, wparam, lparam);
    }

private:
    UINT_PTR m_timer_id = 0;
    HWND m_window = nullptr;
    HWND m_trackingWindow = nullptr;
    std::unique_ptr<FrameDrawer> m_frameDrawer;

    LRESULT WndProc(UINT message, WPARAM wparam, LPARAM lparam) noexcept;

    bool Init(HINSTANCE hinstance);
    void SettingsUpdate(SettingId id) override;
};
