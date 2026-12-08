#pragma once

#include "pch.h"
#include "Settings.h"
#include "SettingsObserver.h"
#include "Sound.h"
#include "VirtualDesktopUtils.h"
#include "WindowBorder.h"
#include "WinHookEventIDs.h"
#include "SettingsDialog.h"

// Extracted & adapted from Microsoft PowerToys AlwaysOnTop/AlwaysOnTop.h
class AlwaysOnTop : public SettingsObserver
{
public:
    explicit AlwaysOnTop(HINSTANCE hInstance);
    ~AlwaysOnTop();

    void ShowSettings();
    HWND GetMainWindow() const noexcept { return m_window; }

protected:
    static LRESULT CALLBACK WndProc_Helper(HWND window, UINT message, WPARAM wparam, LPARAM lparam) noexcept
    {
        auto thisRef = reinterpret_cast<AlwaysOnTop*>(GetWindowLongPtrW(window, GWLP_USERDATA));

        if (!thisRef && (message == WM_CREATE))
        {
            const auto createStruct = reinterpret_cast<LPCREATESTRUCTW>(lparam);
            thisRef = static_cast<AlwaysOnTop*>(createStruct->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(thisRef));
        }

        return thisRef ? thisRef->WndProc(window, message, wparam, lparam) :
                         DefWindowProcW(window, message, wparam, lparam);
    }

private:
    enum class HotkeyId : int
    {
        Pin = 1,
        IncreaseOpacity = 2,
        DecreaseOpacity = 3,
    };

    static constexpr UINT WM_TRAYICON = WM_APP + 1;
    static constexpr UINT TRAY_ICON_ID = 1;

    static inline AlwaysOnTop* s_instance = nullptr;
    std::vector<HWINEVENTHOOK> m_staticWinEventHooks{};
    std::vector<HWINEVENTHOOK> m_systemMenuWinEventHooks{};
    Sound m_sound;
    VirtualDesktopUtils m_virtualDesktopUtils;
    SettingsDialog m_settingsDialog;

    HWND m_window = nullptr;
    HINSTANCE m_hinstance = nullptr;
    HICON m_trayIcon = nullptr;
    bool m_trayIconAdded = false;

    std::map<HWND, std::unique_ptr<WindowBorder>> m_topmostWindows{};

    // Store original window layered state for proper restoration
    struct WindowLayeredState
    {
        bool hadLayeredStyle = false;
        BYTE originalAlpha = 255;
        bool usedColorKey = false;
        COLORREF colorKey = 0;
    };
    std::map<HWND, WindowLayeredState> m_windowOriginalLayeredState{};

    HWND m_lastSystemMenuWindow = nullptr;
    std::wstring m_lastHotkeyErrors{};

    LRESULT WndProc(HWND, UINT, WPARAM, LPARAM) noexcept;
    void HandleWinHookEvent(WinHookEvent* data) noexcept;
    void UpdateSystemMenuItem(HWND window) const noexcept;

    bool InitMainWindow();
    void InitTrayIcon();
    void RemoveTrayIcon();
    void UpdateTrayTooltip();
    void ShowTrayMenu();

    void RegisterHotkey();
    void SubscribeToEvents();
    void UpdateSystemMenuEventHooks(bool enable);

    void ProcessCommand(HWND window);
    void StartTrackingTopmostWindows();
    void UnpinAll();
    void CleanUp();

    bool IsTracked(HWND window) const noexcept;
    bool IsTopmost(HWND window) const noexcept;
    bool IsPinned(HWND window) const noexcept;

    bool PinTopmostWindow(HWND window) const noexcept;
    bool UnpinTopmostWindow(HWND window) const noexcept;
    bool AssignBorder(HWND window);
    void RefreshBorders();

    // Transparency methods
    HWND ResolveTransparencyTargetWindow(HWND window);
    void StepWindowTransparency(HWND window, int delta);
    void ApplyWindowAlpha(HWND window, int percentage);
    void RestoreWindowAlpha(HWND window);

    void SettingsUpdate(SettingId type) override;

    static void CALLBACK WinHookProc(HWINEVENTHOOK winEventHook,
                                     DWORD event,
                                     HWND window,
                                     LONG object,
                                     LONG child,
                                     DWORD eventThread,
                                     DWORD eventTime)
    {
        WinHookEvent data{ event, window, object, child, eventThread, eventTime };
        if (s_instance)
        {
            s_instance->HandleWinHookEvent(&data);
        }
    }
};
