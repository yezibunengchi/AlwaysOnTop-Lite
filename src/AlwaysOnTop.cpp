#include "pch.h"
#include "AlwaysOnTop.h"
#include "WinUtils.h"
#include "resource.h"

// Extracted & adapted from Microsoft PowerToys AlwaysOnTop/AlwaysOnTop.cpp
namespace NonLocalizable
{
    const wchar_t* TOOL_WINDOW_CLASS_NAME = L"AlwaysOnTopLite_MainWindow";
    const wchar_t* WINDOW_IS_PINNED_PROP = L"AlwaysOnTop_Pinned";
    constexpr UINT SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND = 0xEFE0;
    constexpr ULONG_PTR SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND_OWNER_TAG = 0x414F5450;
    constexpr DWORD SYSTEM_EVENT_MENU_POPUP_START = 0x0006;
    constexpr DWORD SYSTEM_EVENT_MENU_POPUP_END = 0x0007;
}

namespace
{
    void UnsubscribeEvents(std::vector<HWINEVENTHOOK>& hooks) noexcept
    {
        for (const auto hook : hooks)
        {
            if (hook)
            {
                UnhookWinEvent(hook);
            }
        }
        hooks.clear();
    }

    bool HasMenuCommand(HMENU menu, UINT commandId) noexcept
    {
        return menu && GetMenuState(menu, commandId, MF_BYCOMMAND) != static_cast<UINT>(-1);
    }

    bool IsAlwaysOnTopMenuCommand(HMENU menu) noexcept
    {
        if (!HasMenuCommand(menu, NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND))
        {
            return false;
        }

        MENUITEMINFOW menuItemInfo{};
        menuItemInfo.cbSize = sizeof(menuItemInfo);
        menuItemInfo.fMask = MIIM_DATA;

        return GetMenuItemInfoW(menu,
                                NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND,
                                FALSE,
                                &menuItemInfo) &&
               menuItemInfo.dwItemData == NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND_OWNER_TAG;
    }

    bool IsExcluded(HWND window)
    {
        if (WinUtils::IsShellOrSystemDesktopWindow(window))
        {
            return true;
        }

        const auto settings = AlwaysOnTopSettings::settings();
        if (settings->excludedApps.empty())
        {
            return false;
        }

        auto processPath = WinUtils::GetProcessPath(window);
        if (!processPath.empty())
        {
            CharUpperBuffW(processPath.data(), static_cast<DWORD>(processPath.length()));
        }

        return WinUtils::CheckExcludedApp(window, processPath, settings->excludedApps);
    }
}

AlwaysOnTop::AlwaysOnTop(HINSTANCE hInstance) :
    SettingsObserver({ SettingId::FrameEnabled, SettingId::Hotkey, SettingId::IncreaseOpacityHotkey, SettingId::DecreaseOpacityHotkey, SettingId::ExcludeApps, SettingId::ShowInSystemMenu }),
    m_settingsDialog(hInstance),
    m_hinstance(hInstance)
{
    s_instance = this;
    DPIAware::EnableDPIAwarenessForThisProcess();

    if (InitMainWindow())
    {
        InitializeWinhookEventIds();
        AlwaysOnTopSettings::instance().LoadSettings();

        RegisterHotkey();
        SubscribeToEvents();
        StartTrackingTopmostWindows();
        InitTrayIcon();

        if (HWND foregroundWindow = GetForegroundWindow())
        {
            UpdateSystemMenuItem(foregroundWindow);
        }
    }
}

AlwaysOnTop::~AlwaysOnTop()
{
    m_settingsDialog.Close();
    RemoveTrayIcon();
    CleanUp();
    if (m_trayIcon)
    {
        DestroyIcon(m_trayIcon);
        m_trayIcon = nullptr;
    }
    if (s_instance == this)
    {
        s_instance = nullptr;
    }
}

bool AlwaysOnTop::InitMainWindow()
{
    WNDCLASSEXW wcex{};
    wcex.cbSize = sizeof(WNDCLASSEXW);
    wcex.lpfnWndProc = WndProc_Helper;
    wcex.hInstance = m_hinstance;
    wcex.lpszClassName = NonLocalizable::TOOL_WINDOW_CLASS_NAME;
    RegisterClassExW(&wcex);

    m_window = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        NonLocalizable::TOOL_WINDOW_CLASS_NAME,
        L"AlwaysOnTop Lite",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, m_hinstance, this);

    return m_window != nullptr;
}

void AlwaysOnTop::InitTrayIcon()
{
    if (!m_window) return;

    if (!m_trayIcon)
    {
        m_trayIcon = static_cast<HICON>(LoadImageW(
            m_hinstance,
            MAKEINTRESOURCEW(IDI_APP_ICON),
            IMAGE_ICON,
            GetSystemMetrics(SM_CXSMICON),
            GetSystemMetrics(SM_CYSMICON),
            LR_DEFAULTCOLOR));
        if (!m_trayIcon)
        {
            m_trayIcon = LoadIconW(nullptr, IDI_APPLICATION);
        }
    }

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = m_window;
    nid.uID = TRAY_ICON_ID;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = m_trayIcon;

    const auto s = AlwaysOnTopSettings::settings();
    std::wstring tip = L"AlwaysOnTop Lite (" + s->hotkey.ToDisplayString() + L")";
    wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);

    m_trayIconAdded = (Shell_NotifyIconW(NIM_ADD, &nid) == TRUE);
    UpdateTrayTooltip();
}

void AlwaysOnTop::RemoveTrayIcon()
{
    if (m_trayIconAdded && m_window)
    {
        NOTIFYICONDATAW nid{};
        nid.cbSize = sizeof(nid);
        nid.hWnd = m_window;
        nid.uID = TRAY_ICON_ID;
        Shell_NotifyIconW(NIM_DELETE, &nid);
        m_trayIconAdded = false;
    }
}

void AlwaysOnTop::UpdateTrayTooltip()
{
    if (!m_trayIconAdded || !m_window) return;

    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = m_window;
    nid.uID = TRAY_ICON_ID;
    nid.uFlags = NIF_TIP;

    const auto s = AlwaysOnTopSettings::settings();
    std::wstring tip = L"AlwaysOnTop Lite (" + s->hotkey.ToDisplayString() + L")";
    if (!m_topmostWindows.empty())
    {
        tip += L"\n已置顶窗口: " + std::to_wstring(m_topmostWindows.size());
    }
    wcsncpy_s(nid.szTip, tip.c_str(), _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

void AlwaysOnTop::ShowSettings()
{
    m_settingsDialog.Show(nullptr, [this]() -> std::wstring {
        return m_lastHotkeyErrors;
    });
}

void AlwaysOnTop::ShowTrayMenu()
{
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    const auto s = AlwaysOnTopSettings::settings();
    const bool startupOn = WinUtils::IsStartupEnabled();

    AppendMenuW(menu, MF_STRING, IDM_TRAY_SETTINGS, L"设置(&S)...");
    SetMenuDefaultItem(menu, IDM_TRAY_SETTINGS, FALSE);

    std::wstring unpinText = L"取消全部置顶";
    if (!m_topmostWindows.empty())
    {
        unpinText += L" (" + std::to_wstring(m_topmostWindows.size()) + L")";
    }
    AppendMenuW(menu, MF_STRING | (m_topmostWindows.empty() ? MF_GRAYED : 0), IDM_TRAY_UNPIN_ALL, unpinText.c_str());

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (s->enableFrame ? MF_CHECKED : 0), IDM_TRAY_TOGGLE_BORDER, L"显示置顶边框");
    AppendMenuW(menu, MF_STRING | (s->enableSound ? MF_CHECKED : 0), IDM_TRAY_TOGGLE_SOUND, L"启用提示音");
    AppendMenuW(menu, MF_STRING | (s->showInSystemMenu ? MF_CHECKED : 0), IDM_TRAY_TOGGLE_SYSMENU, L"标题栏右键菜单显示置顶");
    AppendMenuW(menu, MF_STRING | (startupOn ? MF_CHECKED : 0), IDM_TRAY_TOGGLE_STARTUP, L"开机自动启动");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_OPEN_CONFIG, L"打开配置文件 (settings.json)");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_RELOAD_CONFIG, L"重新加载配置");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_EXIT, L"退出(&X)");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(m_window);
    TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, m_window, nullptr);
    PostMessageW(m_window, WM_NULL, 0, 0);
    DestroyMenu(menu);
}

void AlwaysOnTop::SettingsUpdate(SettingId id)
{
    switch (id)
    {
    case SettingId::Hotkey:
    case SettingId::IncreaseOpacityHotkey:
    case SettingId::DecreaseOpacityHotkey:
        RegisterHotkey();
        UpdateTrayTooltip();
        break;

    case SettingId::FrameEnabled:
    {
        const auto settings = AlwaysOnTopSettings::settings();
        if (settings->enableFrame)
        {
            for (auto& iter : m_topmostWindows)
            {
                if (!iter.second)
                {
                    AssignBorder(iter.first);
                }
            }
        }
        else
        {
            for (auto& iter : m_topmostWindows)
            {
                iter.second = nullptr;
            }
        }
        break;
    }

    case SettingId::ExcludeApps:
    {
        std::vector<HWND> toErase{};
        for (const auto& [window, border] : m_topmostWindows)
        {
            if (IsExcluded(window))
            {
                UnpinTopmostWindow(window);
                RestoreWindowAlpha(window);
                toErase.push_back(window);
            }
        }
        for (const auto window : toErase)
        {
            m_topmostWindows.erase(window);
        }
        UpdateTrayTooltip();
        break;
    }

    case SettingId::ShowInSystemMenu:
    {
        const auto settings = AlwaysOnTopSettings::settings();
        UpdateSystemMenuEventHooks(settings->showInSystemMenu);
        m_lastSystemMenuWindow = nullptr;
        UpdateSystemMenuItem(GetForegroundWindow());
        break;
    }

    default:
        break;
    }
}

LRESULT AlwaysOnTop::WndProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) noexcept
{
    if (message == WM_TASKBAR_CREATED && WM_TASKBAR_CREATED != 0)
    {
        m_trayIconAdded = false;
        InitTrayIcon();
        return 0;
    }
    if (message == WM_PRIV_SHOW_SETTINGS && WM_PRIV_SHOW_SETTINGS != 0)
    {
        ShowSettings();
        return 0;
    }
    if (message == WM_PRIV_SETTINGS_CHANGED && WM_PRIV_SETTINGS_CHANGED != 0)
    {
        AlwaysOnTopSettings::instance().LoadSettings();
        return 0;
    }

    switch (message)
    {
    case WM_QUERYENDSESSION:
        return TRUE;

    case WM_ENDSESSION:
        if (wparam)
        {
            PostQuitMessage(0);
        }
        return 0;

    case WM_DWMCOLORIZATIONCOLORCHANGED:
    case WM_SETTINGCHANGE:
        AlwaysOnTopSettings::instance().NotifyAccentColorChanged();
        return 0;

    case WM_HOTKEY:
    {
        int hotkeyId = static_cast<int>(wparam);
        if (HWND fw = GetForegroundWindow())
        {
            if (hotkeyId == static_cast<int>(HotkeyId::Pin))
            {
                ProcessCommand(fw);
            }
            else if (hotkeyId == static_cast<int>(HotkeyId::IncreaseOpacity))
            {
                StepWindowTransparency(fw, Settings::transparencyStep);
            }
            else if (hotkeyId == static_cast<int>(HotkeyId::DecreaseOpacity))
            {
                StepWindowTransparency(fw, -Settings::transparencyStep);
            }
        }
        return 0;
    }

    case WM_TRAYICON:
    {
        UINT evt = LOWORD(lparam);
        if (evt == WM_RBUTTONUP || evt == WM_CONTEXTMENU)
        {
            ShowTrayMenu();
        }
        else if (evt == WM_LBUTTONDBLCLK || evt == WM_LBUTTONUP)
        {
            ShowSettings();
        }
        return 0;
    }

    case WM_COMMAND:
    {
        const int id = LOWORD(wparam);
        switch (id)
        {
        case IDM_TRAY_SETTINGS:
            ShowSettings();
            break;

        case IDM_TRAY_UNPIN_ALL:
            UnpinAll();
            UpdateTrayTooltip();
            break;

        case IDM_TRAY_TOGGLE_BORDER:
        {
            Settings s = *AlwaysOnTopSettings::settings();
            s.enableFrame = !s.enableFrame;
            AlwaysOnTopSettings::instance().ApplySettings(s, true);
            break;
        }

        case IDM_TRAY_TOGGLE_SOUND:
        {
            Settings s = *AlwaysOnTopSettings::settings();
            s.enableSound = !s.enableSound;
            AlwaysOnTopSettings::instance().ApplySettings(s, true);
            break;
        }

        case IDM_TRAY_TOGGLE_SYSMENU:
        {
            Settings s = *AlwaysOnTopSettings::settings();
            s.showInSystemMenu = !s.showInSystemMenu;
            AlwaysOnTopSettings::instance().ApplySettings(s, true);
            break;
        }

        case IDM_TRAY_TOGGLE_STARTUP:
            WinUtils::SetStartupEnabled(!WinUtils::IsStartupEnabled());
            break;

        case IDM_TRAY_OPEN_CONFIG:
        {
            std::wstring cfgPath = AlwaysOnTopSettings::GetSettingsFilePath();
            if (GetFileAttributesW(cfgPath.c_str()) == INVALID_FILE_ATTRIBUTES)
            {
                AlwaysOnTopSettings::instance().SaveSettings(*AlwaysOnTopSettings::settings());
            }
            ShellExecuteW(nullptr, L"open", cfgPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }

        case IDM_TRAY_RELOAD_CONFIG:
            AlwaysOnTopSettings::instance().LoadSettings();
            break;

        case IDM_TRAY_EXIT:
            PostQuitMessage(0);
            break;

        default:
            break;
        }
        return 0;
    }
    }

    return DefWindowProcW(window, message, wparam, lparam);
}

void AlwaysOnTop::ProcessCommand(HWND window)
{
    if (!window || !IsWindow(window))
    {
        return;
    }

    bool gameMode = WinUtils::DetectGameMode();
    if (AlwaysOnTopSettings::settings()->blockInGameMode && gameMode)
    {
        return;
    }

    if (IsExcluded(window))
    {
        return;
    }

    Sound::Type soundType = Sound::Type::Off;
    bool stateChanged = false;
    bool topmost = IsTopmost(window);
    if (topmost)
    {
        if (UnpinTopmostWindow(window))
        {
            stateChanged = true;
            auto iter = m_topmostWindows.find(window);
            if (iter != m_topmostWindows.end())
            {
                m_topmostWindows.erase(iter);
            }

            RestoreWindowAlpha(window);
            m_windowOriginalLayeredState.erase(window);
        }
    }
    else
    {
        if (PinTopmostWindow(window))
        {
            stateChanged = true;
            soundType = Sound::Type::On;
            AssignBorder(window);
        }
    }

    if (stateChanged && AlwaysOnTopSettings::settings()->enableSound)
    {
        m_sound.Play(soundType);
    }

    UpdateSystemMenuItem(window);
    UpdateTrayTooltip();
}

void AlwaysOnTop::StartTrackingTopmostWindows()
{
    using result_t = std::vector<HWND>;
    result_t result;

    auto enumWindows = [](HWND hwnd, LPARAM param) -> BOOL {
        if (!IsWindowVisible(hwnd) || IsExcluded(hwnd))
        {
            return TRUE;
        }
        if (GetWindowTextLengthW(hwnd) > 0)
        {
            auto& list = *reinterpret_cast<result_t*>(param);
            list.push_back(hwnd);
        }
        return TRUE;
    };

    EnumWindows(enumWindows, reinterpret_cast<LPARAM>(&result));

    for (HWND window : result)
    {
        if (IsPinned(window))
        {
            AssignBorder(window);
        }
    }
}

bool AlwaysOnTop::AssignBorder(HWND window)
{
    if (m_virtualDesktopUtils.IsWindowOnCurrentDesktop(window) && AlwaysOnTopSettings::settings()->enableFrame)
    {
        auto border = WindowBorder::Create(window, m_hinstance);
        if (border)
        {
            m_topmostWindows[window] = std::move(border);
            return true;
        }
    }
    m_topmostWindows[window] = nullptr;
    return true;
}

void AlwaysOnTop::RegisterHotkey()
{
    UnregisterHotKey(m_window, static_cast<int>(HotkeyId::Pin));
    UnregisterHotKey(m_window, static_cast<int>(HotkeyId::IncreaseOpacity));
    UnregisterHotKey(m_window, static_cast<int>(HotkeyId::DecreaseOpacity));

    m_lastHotkeyErrors.clear();
    const auto settings = AlwaysOnTopSettings::settings();

    auto tryReg = [&](HotkeyId id, const HotkeyData& hk, const wchar_t* label) {
        if (!hk.is_valid())
        {
            return;
        }
        if (!RegisterHotKey(m_window, static_cast<int>(id), hk.get_modifiers() | MOD_NOREPEAT, hk.get_code()))
        {
            if (!m_lastHotkeyErrors.empty()) m_lastHotkeyErrors += L"\n";
            m_lastHotkeyErrors += std::wstring(label) + L" (" + hk.ToDisplayString() + L") 注册失败，可能与其他软件冲突。";
        }
    };

    tryReg(HotkeyId::Pin, settings->hotkey, L"置顶/取消置顶");
    tryReg(HotkeyId::IncreaseOpacity, settings->increaseOpacityHotkey, L"增加不透明度");
    tryReg(HotkeyId::DecreaseOpacity, settings->decreaseOpacityHotkey, L"降低不透明度");
}

void AlwaysOnTop::SubscribeToEvents()
{
    std::array<DWORD, 7> eventsToSubscribe = {
        EVENT_OBJECT_LOCATIONCHANGE,
        EVENT_SYSTEM_MINIMIZESTART,
        EVENT_SYSTEM_MINIMIZEEND,
        EVENT_SYSTEM_MOVESIZEEND,
        EVENT_SYSTEM_FOREGROUND,
        EVENT_OBJECT_DESTROY,
        EVENT_OBJECT_FOCUS,
    };

    for (const auto event : eventsToSubscribe)
    {
        HWINEVENTHOOK hook = SetWinEventHook(event, event, nullptr, WinHookProc, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        if (hook)
        {
            m_staticWinEventHooks.emplace_back(hook);
        }
    }

    UpdateSystemMenuEventHooks(AlwaysOnTopSettings::settings()->showInSystemMenu);
}

void AlwaysOnTop::UpdateSystemMenuEventHooks(bool enable)
{
    constexpr std::array<DWORD, 3> menuEvents = {
        NonLocalizable::SYSTEM_EVENT_MENU_POPUP_START,
        NonLocalizable::SYSTEM_EVENT_MENU_POPUP_END,
        EVENT_OBJECT_INVOKED,
    };

    if (enable)
    {
        if (m_systemMenuWinEventHooks.size() == menuEvents.size())
        {
            return;
        }

        UnsubscribeEvents(m_systemMenuWinEventHooks);
        for (const auto event : menuEvents)
        {
            HWINEVENTHOOK hook = SetWinEventHook(event, event, nullptr, WinHookProc, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
            if (hook)
            {
                m_systemMenuWinEventHooks.emplace_back(hook);
            }
        }
    }
    else
    {
        UnsubscribeEvents(m_systemMenuWinEventHooks);
    }
}

void AlwaysOnTop::UpdateSystemMenuItem(HWND window) const noexcept
{
    if (!window || !IsWindow(window) || WinUtils::IsShellOrSystemDesktopWindow(window))
    {
        return;
    }

    HMENU systemMenu = GetSystemMenu(window, FALSE);
    if (!systemMenu)
    {
        return;
    }

    const auto settings = AlwaysOnTopSettings::settings();
    if (!settings->showInSystemMenu)
    {
        if (IsAlwaysOnTopMenuCommand(systemMenu))
        {
            RemoveMenu(systemMenu, NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND, MF_BYCOMMAND);
        }
        return;
    }

    std::wstring text = L"始终置顶 (Always on Top)";
    MENUITEMINFOW menuItemInfo{};
    menuItemInfo.cbSize = sizeof(menuItemInfo);
    menuItemInfo.fMask = MIIM_ID | MIIM_STATE | MIIM_STRING | MIIM_DATA;
    menuItemInfo.wID = NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND;
    menuItemInfo.fState = IsPinned(window) ? MFS_CHECKED : MFS_UNCHECKED;
    menuItemInfo.dwTypeData = text.data();
    menuItemInfo.dwItemData = NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND_OWNER_TAG;

    if (!HasMenuCommand(systemMenu, NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND))
    {
        InsertMenuItemW(systemMenu, SC_CLOSE, FALSE, &menuItemInfo);
    }
    else if (IsAlwaysOnTopMenuCommand(systemMenu))
    {
        menuItemInfo.fMask = MIIM_STATE | MIIM_STRING;
        SetMenuItemInfoW(systemMenu, NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND, FALSE, &menuItemInfo);
    }
}

void AlwaysOnTop::UnpinAll()
{
    for (const auto& [topWindow, border] : m_topmostWindows)
    {
        UnpinTopmostWindow(topWindow);
        RestoreWindowAlpha(topWindow);
    }
    m_topmostWindows.clear();
    m_windowOriginalLayeredState.clear();
}

void AlwaysOnTop::CleanUp()
{
    UnsubscribeEvents(m_systemMenuWinEventHooks);
    UnsubscribeEvents(m_staticWinEventHooks);

    UnpinAll();
    if (m_window)
    {
        UnregisterHotKey(m_window, static_cast<int>(HotkeyId::Pin));
        UnregisterHotKey(m_window, static_cast<int>(HotkeyId::IncreaseOpacity));
        UnregisterHotKey(m_window, static_cast<int>(HotkeyId::DecreaseOpacity));
        DestroyWindow(m_window);
        m_window = nullptr;
    }

    UnregisterClassW(NonLocalizable::TOOL_WINDOW_CLASS_NAME, m_hinstance);
}

bool AlwaysOnTop::IsTopmost(HWND window) const noexcept
{
    LONG exStyle = GetWindowLongW(window, GWL_EXSTYLE);
    return (exStyle & WS_EX_TOPMOST) == WS_EX_TOPMOST;
}

bool AlwaysOnTop::IsPinned(HWND window) const noexcept
{
    return GetPropW(window, NonLocalizable::WINDOW_IS_PINNED_PROP) != nullptr;
}

bool AlwaysOnTop::PinTopmostWindow(HWND window) const noexcept
{
    SetPropW(window, NonLocalizable::WINDOW_IS_PINNED_PROP, reinterpret_cast<HANDLE>(1));
    return SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE) != FALSE;
}

bool AlwaysOnTop::UnpinTopmostWindow(HWND window) const noexcept
{
    RemovePropW(window, NonLocalizable::WINDOW_IS_PINNED_PROP);
    return SetWindowPos(window, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE) != FALSE;
}

bool AlwaysOnTop::IsTracked(HWND window) const noexcept
{
    return m_topmostWindows.find(window) != m_topmostWindows.end();
}

void AlwaysOnTop::HandleWinHookEvent(WinHookEvent* data) noexcept
{
    switch (data->event)
    {
    case NonLocalizable::SYSTEM_EVENT_MENU_POPUP_START:
        if (data->idObject == OBJID_SYSMENU && data->hwnd)
        {
            m_lastSystemMenuWindow = AlwaysOnTopSettings::settings()->showInSystemMenu ? data->hwnd : nullptr;
            UpdateSystemMenuItem(data->hwnd);
        }
        return;

    case NonLocalizable::SYSTEM_EVENT_MENU_POPUP_END:
        if (data->idObject == OBJID_SYSMENU && data->hwnd == m_lastSystemMenuWindow)
        {
            m_lastSystemMenuWindow = nullptr;
        }
        return;

    case EVENT_OBJECT_INVOKED:
    {
        if (!AlwaysOnTopSettings::settings()->showInSystemMenu)
        {
            return;
        }
        if (data->idChild != static_cast<LONG>(NonLocalizable::SYSTEM_MENU_TOGGLE_ALWAYS_ON_TOP_COMMAND))
        {
            return;
        }

        const bool isMenuRelatedObject = (data->idObject == OBJID_SYSMENU || data->idObject == OBJID_MENU || data->idObject == OBJID_CLIENT);
        if (!isMenuRelatedObject && (!m_lastSystemMenuWindow || !IsWindow(m_lastSystemMenuWindow)))
        {
            return;
        }

        const auto hasToggleMenuItem = [](HWND window) -> bool {
            if (!window || !IsWindow(window)) return false;
            HMENU systemMenu = GetSystemMenu(window, FALSE);
            return systemMenu && IsAlwaysOnTopMenuCommand(systemMenu);
        };

        HWND commandWindow = nullptr;
        const auto trySetCommandWindow = [&](HWND candidate) noexcept {
            if (!commandWindow && hasToggleMenuItem(candidate))
            {
                commandWindow = candidate;
            }
        };

        if (m_lastSystemMenuWindow && IsWindow(m_lastSystemMenuWindow))
        {
            trySetCommandWindow(m_lastSystemMenuWindow);
        }
        trySetCommandWindow(data->hwnd);
        trySetCommandWindow(GetForegroundWindow());

        if (commandWindow)
        {
            ProcessCommand(commandWindow);
        }
        return;
    }

    default:
        break;
    }

    if (!data->hwnd)
    {
        return;
    }

    std::vector<HWND> toErase{};
    for (const auto& [window, border] : m_topmostWindows)
    {
        if (!IsWindow(window) || !IsWindowVisible(window))
        {
            UnpinTopmostWindow(window);
            toErase.push_back(window);
        }
    }

    if (!toErase.empty())
    {
        for (const auto window : toErase)
        {
            m_topmostWindows.erase(window);
            m_windowOriginalLayeredState.erase(window);
        }
        UpdateTrayTooltip();
    }

    if (!AlwaysOnTopSettings::settings()->enableFrame && data->event != EVENT_SYSTEM_FOREGROUND && data->event != EVENT_OBJECT_FOCUS)
    {
        return;
    }

    switch (data->event)
    {
    case EVENT_OBJECT_LOCATIONCHANGE:
    case EVENT_SYSTEM_MOVESIZEEND:
    {
        auto iter = m_topmostWindows.find(data->hwnd);
        if (iter != m_topmostWindows.end() && iter->second)
        {
            iter->second->UpdateBorderPosition();
        }
        break;
    }

    case EVENT_SYSTEM_MINIMIZESTART:
    {
        auto iter = m_topmostWindows.find(data->hwnd);
        if (iter != m_topmostWindows.end())
        {
            m_topmostWindows[data->hwnd] = nullptr;
        }
        break;
    }

    case EVENT_SYSTEM_MINIMIZEEND:
    {
        auto iter = m_topmostWindows.find(data->hwnd);
        if (iter != m_topmostWindows.end())
        {
            PinTopmostWindow(data->hwnd);
            AssignBorder(data->hwnd);
        }
        break;
    }

    case EVENT_SYSTEM_FOREGROUND:
        UpdateSystemMenuItem(data->hwnd);
        RefreshBorders();
        break;

    case EVENT_OBJECT_FOCUS:
        for (const auto& [window, border] : m_topmostWindows)
        {
            if (!IsTopmost(window))
            {
                PinTopmostWindow(window);
            }
        }
        break;

    default:
        break;
    }
}

void AlwaysOnTop::RefreshBorders()
{
    for (const auto& [window, border] : m_topmostWindows)
    {
        if (m_virtualDesktopUtils.IsWindowOnCurrentDesktop(window))
        {
            if (!border && AlwaysOnTopSettings::settings()->enableFrame)
            {
                AssignBorder(window);
            }
        }
        else
        {
            if (border)
            {
                m_topmostWindows[window] = nullptr;
            }
        }
    }
}

HWND AlwaysOnTop::ResolveTransparencyTargetWindow(HWND window)
{
    if (!window || !IsWindow(window) || !IsPinned(window))
    {
        return nullptr;
    }
    return window;
}

void AlwaysOnTop::StepWindowTransparency(HWND window, int delta)
{
    HWND targetWindow = ResolveTransparencyTargetWindow(window);
    if (!targetWindow)
    {
        return;
    }

    int currentTransparency = Settings::maxTransparencyPercentage;
    LONG exStyle = GetWindowLongW(targetWindow, GWL_EXSTYLE);
    if (exStyle & WS_EX_LAYERED)
    {
        BYTE alpha = 255;
        if (GetLayeredWindowAttributes(targetWindow, nullptr, &alpha, nullptr))
        {
            currentTransparency = (alpha * 100) / 255;
        }
    }

    int newTransparency = std::clamp(currentTransparency + delta,
                                     Settings::minTransparencyPercentage,
                                     Settings::maxTransparencyPercentage);

    if (newTransparency != currentTransparency)
    {
        ApplyWindowAlpha(targetWindow, newTransparency);
        if (AlwaysOnTopSettings::settings()->enableSound)
        {
            m_sound.Play(delta > 0 ? Sound::Type::IncreaseOpacity : Sound::Type::DecreaseOpacity);
        }
    }
}

void AlwaysOnTop::ApplyWindowAlpha(HWND window, int percentage)
{
    if (!window || !IsWindow(window)) return;

    percentage = std::clamp(percentage, Settings::minTransparencyPercentage, Settings::maxTransparencyPercentage);

    LONG exStyle = GetWindowLongW(window, GWL_EXSTYLE);
    bool isCurrentlyLayered = (exStyle & WS_EX_LAYERED) != 0;

    if (m_windowOriginalLayeredState.find(window) == m_windowOriginalLayeredState.end())
    {
        WindowLayeredState state{};
        state.hadLayeredStyle = isCurrentlyLayered;
        if (isCurrentlyLayered)
        {
            BYTE alpha = 255;
            COLORREF colorKey = 0;
            DWORD flags = 0;
            if (GetLayeredWindowAttributes(window, &colorKey, &alpha, &flags))
            {
                state.originalAlpha = alpha;
                state.usedColorKey = (flags & LWA_COLORKEY) != 0;
                state.colorKey = colorKey;
            }
            else
            {
                return;
            }
        }
        m_windowOriginalLayeredState[window] = state;
    }

    if (isCurrentlyLayered)
    {
        SetWindowLongW(window, GWL_EXSTYLE, exStyle & ~WS_EX_LAYERED);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
        exStyle = GetWindowLongW(window, GWL_EXSTYLE);
    }

    BYTE alphaValue = static_cast<BYTE>((255 * percentage) / 100);
    SetWindowLongW(window, GWL_EXSTYLE, exStyle | WS_EX_LAYERED);
    SetLayeredWindowAttributes(window, 0, alphaValue, LWA_ALPHA);
}

void AlwaysOnTop::RestoreWindowAlpha(HWND window)
{
    if (!window || !IsWindow(window)) return;

    LONG exStyle = GetWindowLongW(window, GWL_EXSTYLE);
    auto it = m_windowOriginalLayeredState.find(window);
    if (it == m_windowOriginalLayeredState.end())
    {
        return;
    }

    const auto& originalState = it->second;
    if (originalState.hadLayeredStyle)
    {
        if (exStyle & WS_EX_LAYERED)
        {
            SetWindowLongW(window, GWL_EXSTYLE, exStyle & ~WS_EX_LAYERED);
            exStyle = GetWindowLongW(window, GWL_EXSTYLE);
        }
        SetWindowLongW(window, GWL_EXSTYLE, exStyle | WS_EX_LAYERED);

        DWORD flags = LWA_ALPHA;
        if (originalState.usedColorKey)
        {
            flags |= LWA_COLORKEY;
        }
        SetLayeredWindowAttributes(window, originalState.colorKey, originalState.originalAlpha, flags);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }
    else if (exStyle & WS_EX_LAYERED)
    {
        SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        SetWindowLongW(window, GWL_EXSTYLE, exStyle & ~WS_EX_LAYERED);
        SetWindowPos(window, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
    }

    m_windowOriginalLayeredState.erase(it);
}
