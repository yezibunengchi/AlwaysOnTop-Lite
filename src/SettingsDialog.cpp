#include "pch.h"
#include "SettingsDialog.h"
#include "WinUtils.h"
#include "resource.h"

namespace
{
    const wchar_t* kSettingsWndClass = L"AlwaysOnTopLite_SettingsWindow";

    constexpr int IDC_BTN_HOTKEY_PIN = 3001;
    constexpr int IDC_BTN_HOTKEY_INC = 3002;
    constexpr int IDC_BTN_HOTKEY_DEC = 3003;
    constexpr int IDC_CHK_FRAME      = 3010;
    constexpr int IDC_CHK_ACCENT     = 3011;
    constexpr int IDC_SWATCH_COLOR   = 3012;
    constexpr int IDC_BTN_PICK_COLOR = 3013;
    constexpr int IDC_SLD_THICKNESS  = 3014;
    constexpr int IDC_SLD_OPACITY    = 3015;
    constexpr int IDC_CHK_ROUND      = 3016;
    constexpr int IDC_CHK_SOUND      = 3020;
    constexpr int IDC_CHK_GAMEMODE   = 3021;
    constexpr int IDC_CHK_SYSMENU    = 3022;
    constexpr int IDC_CHK_STARTUP    = 3023;
    constexpr int IDC_EDT_EXCLUDED   = 3024;
    constexpr int IDC_BTN_RESET      = 3030;
    constexpr int IDC_BTN_APPLY      = 3031;
    constexpr int IDC_BTN_OK         = 3032;
    constexpr int IDC_BTN_CANCEL     = 3033;

    bool IsModifierVk(UINT vk) noexcept
    {
        return vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
               vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
               vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
               vk == VK_LWIN || vk == VK_RWIN;
    }

    std::wstring NormalizeToCrlf(const std::wstring& in)
    {
        std::wstring out;
        out.reserve(in.size() + 16);
        for (size_t i = 0; i < in.size(); ++i)
        {
            if (in[i] == L'\r')
            {
                if (i + 1 < in.size() && in[i + 1] == L'\n')
                {
                    out += L"\r\n";
                    ++i;
                }
                else
                {
                    out += L"\r\n";
                }
            }
            else if (in[i] == L'\n')
            {
                out += L"\r\n";
            }
            else
            {
                out.push_back(in[i]);
            }
        }
        return out;
    }
}

SettingsDialog::SettingsDialog(HINSTANCE hInstance) :
    m_hInstance(hInstance)
{
    m_bgBrush = CreateSolidBrush(GetSysColor(COLOR_WINDOW));
}

SettingsDialog::~SettingsDialog()
{
    Close();
    if (m_font) DeleteObject(m_font);
    if (m_boldFont) DeleteObject(m_boldFont);
    if (m_bgBrush) DeleteObject(m_bgBrush);
    if (m_colorSwatchBrush) DeleteObject(m_colorSwatchBrush);
}

void SettingsDialog::Show(HWND parentOwner, HotkeyCheckCallback checkHotkeys)
{
    m_checkHotkeys = std::move(checkHotkeys);

    if (IsOpen())
    {
        m_draft = *AlwaysOnTopSettings::settings();
        m_draftStartup = WinUtils::IsStartupEnabled();
        SyncFromDraft();
        ShowWindow(m_hwnd, SW_RESTORE);
        SetForegroundWindow(m_hwnd);
        return;
    }

    m_draft = *AlwaysOnTopSettings::settings();
    m_draftStartup = WinUtils::IsStartupEnabled();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = StaticWndProc;
    wc.hInstance = m_hInstance;
    wc.hIcon = LoadIconW(m_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = static_cast<HICON>(LoadImageW(m_hInstance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = m_bgBrush;
    wc.lpszClassName = kSettingsWndClass;
    RegisterClassExW(&wc);

    // Determine DPI for primary / cursor monitor
    POINT pt{};
    GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTOPRIMARY);
    UINT dpi = 96;
    if (SUCCEEDED(DPIAware::GetScreenDPIForMonitor(mon, dpi)) && dpi >= 96)
    {
        m_dpi = dpi;
    }
    else
    {
        m_dpi = 96;
    }

    if (m_font) { DeleteObject(m_font); m_font = nullptr; }
    if (m_boldFont) { DeleteObject(m_boldFont); m_boldFont = nullptr; }

    m_font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                         L"Microsoft YaHei UI");
    m_boldFont = CreateFontW(-S(14), 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                             L"Microsoft YaHei UI");

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc{ 0, 0, S(500), S(590) };
    AdjustWindowRectEx(&rc, style, FALSE, 0);
    int winW = rc.right - rc.left;
    int winH = rc.bottom - rc.top;

    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - winW) / 2;
    int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - winH) / 2;

    m_hwnd = CreateWindowExW(
        0,
        kSettingsWndClass,
        L"AlwaysOnTop Lite - 设置",
        style,
        x, y, winW, winH,
        parentOwner,
        nullptr,
        m_hInstance,
        this);

    if (m_hwnd)
    {
        CreateControls();
        SyncFromDraft();
        ShowWindow(m_hwnd, SW_SHOW);
        UpdateWindow(m_hwnd);
        SetForegroundWindow(m_hwnd);
    }
}

void SettingsDialog::Close()
{
    StopRecording();
    if (m_hwnd && IsWindow(m_hwnd))
    {
        DestroyWindow(m_hwnd);
    }
    m_hwnd = nullptr;
}

void SettingsDialog::CreateControls()
{
    auto makeCtrl = [&](const wchar_t* cls, const wchar_t* text, DWORD style, DWORD exStyle,
                        int x, int y, int w, int h, int id, bool bold = false) -> HWND {
        HWND hWnd = CreateWindowExW(
            exStyle, cls, text, WS_CHILD | WS_VISIBLE | style,
            S(x), S(y), S(w), S(h),
            m_hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), m_hInstance, nullptr);
        SendMessageW(hWnd, WM_SETFONT, reinterpret_cast<WPARAM>(bold ? m_boldFont : m_font), TRUE);
        return hWnd;
    };

    int y = 14;

    // --- Section 1: Hotkeys ---
    makeCtrl(L"STATIC", L"快捷键设置（点击按钮后直接按下新组合键，Esc 取消，Backspace 清除）", 0, 0, 18, y, 464, 20, 0, true);
    y += 26;

    makeCtrl(L"STATIC", L"置顶 / 取消置顶：", SS_CENTERIMAGE, 0, 24, y, 160, 26, 0);
    m_btnHotkeyPin = makeCtrl(L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 0, 190, y, 286, 26, IDC_BTN_HOTKEY_PIN);
    y += 32;

    makeCtrl(L"STATIC", L"增加窗口不透明度：", SS_CENTERIMAGE, 0, 24, y, 160, 26, 0);
    m_btnHotkeyInc = makeCtrl(L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 0, 190, y, 286, 26, IDC_BTN_HOTKEY_INC);
    y += 32;

    makeCtrl(L"STATIC", L"降低窗口不透明度：", SS_CENTERIMAGE, 0, 24, y, 160, 26, 0);
    m_btnHotkeyDec = makeCtrl(L"BUTTON", L"", BS_PUSHBUTTON | WS_TABSTOP, 0, 190, y, 286, 26, IDC_BTN_HOTKEY_DEC);
    y += 38;

    // Separator
    makeCtrl(L"STATIC", L"", SS_ETCHEDHORZ, 0, 18, y, 464, 2, 0);
    y += 12;

    // --- Section 2: Border ---
    makeCtrl(L"STATIC", L"置顶边框样式", 0, 0, 18, y, 200, 20, 0, true);
    y += 26;

    m_chkFrameEnabled = makeCtrl(L"BUTTON", L"为置顶窗口显示高亮边框", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, y, 220, 22, IDC_CHK_FRAME);
    m_chkRoundCorners = makeCtrl(L"BUTTON", L"启用圆角边框（Win11）", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 260, y, 210, 22, IDC_CHK_ROUND);
    y += 28;

    m_chkAccentColor = makeCtrl(L"BUTTON", L"跟随 Windows 系统主题色", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, y, 220, 24, IDC_CHK_ACCENT);
    m_lblColorSwatch = makeCtrl(L"STATIC", L"", SS_NOTIFY, WS_EX_STATICEDGE, 260, y + 1, 56, 22, IDC_SWATCH_COLOR);
    m_btnPickColor = makeCtrl(L"BUTTON", L"选择颜色...", BS_PUSHBUTTON | WS_TABSTOP, 0, 326, y - 1, 100, 26, IDC_BTN_PICK_COLOR);
    y += 34;

    makeCtrl(L"STATIC", L"边框粗细：", SS_CENTERIMAGE, 0, 24, y, 90, 26, 0);
    m_sldThickness = makeCtrl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, 0, 118, y, 290, 28, IDC_SLD_THICKNESS);
    SendMessageW(m_sldThickness, TBM_SETRANGE, TRUE, MAKELONG(1, 20));
    SendMessageW(m_sldThickness, TBM_SETTICFREQ, 1, 0);
    m_lblThicknessVal = makeCtrl(L"STATIC", L"4 px", SS_CENTERIMAGE | SS_RIGHT, 0, 416, y, 60, 26, 0);
    y += 34;

    makeCtrl(L"STATIC", L"边框不透明度：", SS_CENTERIMAGE, 0, 24, y, 96, 26, 0);
    m_sldOpacity = makeCtrl(TRACKBAR_CLASSW, L"", TBS_HORZ | TBS_AUTOTICKS | WS_TABSTOP, 0, 118, y, 290, 28, IDC_SLD_OPACITY);
    SendMessageW(m_sldOpacity, TBM_SETRANGE, TRUE, MAKELONG(10, 100));
    SendMessageW(m_sldOpacity, TBM_SETTICFREQ, 10, 0);
    m_lblOpacityVal = makeCtrl(L"STATIC", L"100%", SS_CENTERIMAGE | SS_RIGHT, 0, 416, y, 60, 26, 0);
    y += 38;

    // Separator
    makeCtrl(L"STATIC", L"", SS_ETCHEDHORZ, 0, 18, y, 464, 2, 0);
    y += 12;

    // --- Section 3: Behavior ---
    makeCtrl(L"STATIC", L"行为与系统选项", 0, 0, 18, y, 200, 20, 0, true);
    y += 26;

    m_chkSound = makeCtrl(L"BUTTON", L"置顶 / 取消置顶时播放提示音", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, y, 230, 22, IDC_CHK_SOUND);
    m_chkGameMode = makeCtrl(L"BUTTON", L"全屏游戏模式下禁用", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 260, y, 210, 22, IDC_CHK_GAMEMODE);
    y += 28;

    m_chkSystemMenu = makeCtrl(L"BUTTON", L"在窗口标题栏右键菜单添加「始终置顶」", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 24, y, 290, 22, IDC_CHK_SYSMENU);
    m_chkStartup = makeCtrl(L"BUTTON", L"开机自动启动", BS_AUTOCHECKBOX | WS_TABSTOP, 0, 326, y, 140, 22, IDC_CHK_STARTUP);
    y += 30;

    makeCtrl(L"STATIC", L"排除应用（每行一个进程名如 notepad.exe 或窗口标题关键字）：", 0, 0, 24, y, 452, 20, 0);
    y += 22;

    m_edtExcluded = makeCtrl(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL | WS_TABSTOP,
                             WS_EX_CLIENTEDGE, 24, y, 452, 74, IDC_EDT_EXCLUDED);
    y += 88;

    // --- Footer Buttons ---
    makeCtrl(L"BUTTON", L"恢复默认", BS_PUSHBUTTON | WS_TABSTOP, 0, 18, y, 92, 30, IDC_BTN_RESET);
    makeCtrl(L"BUTTON", L"应用", BS_PUSHBUTTON | WS_TABSTOP, 0, 206, y, 82, 30, IDC_BTN_APPLY);
    makeCtrl(L"BUTTON", L"确定", BS_DEFPUSHBUTTON | WS_TABSTOP, 0, 298, y, 82, 30, IDC_BTN_OK);
    makeCtrl(L"BUTTON", L"取消", BS_PUSHBUTTON | WS_TABSTOP, 0, 390, y, 86, 30, IDC_BTN_CANCEL);
}

void SettingsDialog::SyncFromDraft()
{
    if (!m_hwnd) return;

    auto setHkText = [](HWND btn, const HotkeyData& hk, bool rec) {
        if (rec)
        {
            SetWindowTextW(btn, L"请按下快捷键... (Esc 取消)");
        }
        else
        {
            SetWindowTextW(btn, hk.ToDisplayString().c_str());
        }
    };

    setHkText(m_btnHotkeyPin, m_draft.hotkey, m_recording == RecordTarget::Pin);
    setHkText(m_btnHotkeyInc, m_draft.increaseOpacityHotkey, m_recording == RecordTarget::IncOpacity);
    setHkText(m_btnHotkeyDec, m_draft.decreaseOpacityHotkey, m_recording == RecordTarget::DecOpacity);

    SendMessageW(m_chkFrameEnabled, BM_SETCHECK, m_draft.enableFrame ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkAccentColor, BM_SETCHECK, m_draft.frameAccentColor ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkRoundCorners, BM_SETCHECK, m_draft.roundCornersEnabled ? BST_CHECKED : BST_UNCHECKED, 0);

    SendMessageW(m_sldThickness, TBM_SETPOS, TRUE, m_draft.frameThickness);
    std::wstring thickStr = std::to_wstring(m_draft.frameThickness) + L" px";
    SetWindowTextW(m_lblThicknessVal, thickStr.c_str());

    SendMessageW(m_sldOpacity, TBM_SETPOS, TRUE, m_draft.frameOpacity);
    std::wstring opStr = std::to_wstring(m_draft.frameOpacity) + L"%";
    SetWindowTextW(m_lblOpacityVal, opStr.c_str());

    SendMessageW(m_chkSound, BM_SETCHECK, m_draft.enableSound ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkGameMode, BM_SETCHECK, m_draft.blockInGameMode ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkSystemMenu, BM_SETCHECK, m_draft.showInSystemMenu ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(m_chkStartup, BM_SETCHECK, m_draftStartup ? BST_CHECKED : BST_UNCHECKED, 0);

    std::wstring crlf = NormalizeToCrlf(m_draft.excludedAppsRaw);
    SetWindowTextW(m_edtExcluded, crlf.c_str());

    UpdateColorSwatch();
    UpdateControlStates();
}

void SettingsDialog::ReadIntoDraft()
{
    m_draft.enableFrame = (SendMessageW(m_chkFrameEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED);
    m_draft.frameAccentColor = (SendMessageW(m_chkAccentColor, BM_GETCHECK, 0, 0) == BST_CHECKED);
    m_draft.roundCornersEnabled = (SendMessageW(m_chkRoundCorners, BM_GETCHECK, 0, 0) == BST_CHECKED);
    m_draft.frameThickness = static_cast<int>(SendMessageW(m_sldThickness, TBM_GETPOS, 0, 0));
    m_draft.frameOpacity = static_cast<int>(SendMessageW(m_sldOpacity, TBM_GETPOS, 0, 0));
    m_draft.enableSound = (SendMessageW(m_chkSound, BM_GETCHECK, 0, 0) == BST_CHECKED);
    m_draft.blockInGameMode = (SendMessageW(m_chkGameMode, BM_GETCHECK, 0, 0) == BST_CHECKED);
    m_draft.showInSystemMenu = (SendMessageW(m_chkSystemMenu, BM_GETCHECK, 0, 0) == BST_CHECKED);
    m_draftStartup = (SendMessageW(m_chkStartup, BM_GETCHECK, 0, 0) == BST_CHECKED);

    int len = GetWindowTextLengthW(m_edtExcluded);
    std::wstring buf(static_cast<size_t>(len), L'\0');
    if (len > 0)
    {
        GetWindowTextW(m_edtExcluded, buf.data(), len + 1);
    }
    // Store clean LF-separated lines
    std::wstring clean;
    clean.reserve(buf.size());
    for (wchar_t c : buf)
    {
        if (c != L'\r') clean.push_back(c);
    }
    m_draft.excludedAppsRaw = std::move(clean);
}

void SettingsDialog::UpdateColorSwatch()
{
    COLORREF displayColor = m_draft.frameAccentColor ? WinUtils::GetWindowsAccentColor() : m_draft.frameColor;
    if (m_colorSwatchBrush)
    {
        DeleteObject(m_colorSwatchBrush);
    }
    m_colorSwatchBrush = CreateSolidBrush(displayColor);
    if (m_lblColorSwatch)
    {
        InvalidateRect(m_lblColorSwatch, nullptr, TRUE);
    }
}

void SettingsDialog::UpdateControlStates()
{
    BOOL frameOn = (SendMessageW(m_chkFrameEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED);
    BOOL accentOn = (SendMessageW(m_chkAccentColor, BM_GETCHECK, 0, 0) == BST_CHECKED);
    EnableWindow(m_chkAccentColor, frameOn);
    EnableWindow(m_chkRoundCorners, frameOn);
    EnableWindow(m_btnPickColor, frameOn && !accentOn);
    EnableWindow(m_sldThickness, frameOn);
    EnableWindow(m_sldOpacity, frameOn);
}

void SettingsDialog::ApplyDraft()
{
    StopRecording();
    ReadIntoDraft();
    AlwaysOnTopSettings::instance().ApplySettings(m_draft, true);
    WinUtils::SetStartupEnabled(m_draftStartup);

    if (m_checkHotkeys)
    {
        std::wstring err = m_checkHotkeys();
        if (!err.empty())
        {
            MessageBoxW(m_hwnd, err.c_str(), L"AlwaysOnTop Lite - 快捷键提示", MB_ICONWARNING | MB_OK);
        }
    }
}

void SettingsDialog::StartRecording(RecordTarget target)
{
    if (m_recording == target)
    {
        StopRecording();
        return;
    }

    StopRecording();
    m_recording = target;
    m_recWinDown = false;
    s_recordingInstance = this;
    m_kbHook = SetWindowsHookExW(WH_KEYBOARD_LL, LowLevelKeyboardProc, m_hInstance, 0);
    SyncFromDraft();
}

void SettingsDialog::StopRecording()
{
    if (m_kbHook)
    {
        UnhookWindowsHookEx(m_kbHook);
        m_kbHook = nullptr;
    }
    m_recWinDown = false;
    if (s_recordingInstance == this)
    {
        s_recordingInstance = nullptr;
    }
    if (m_recording != RecordTarget::None)
    {
        m_recording = RecordTarget::None;
        SyncFromDraft();
    }
}

LRESULT CALLBACK SettingsDialog::LowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) noexcept
{
    if (nCode == HC_ACTION && s_recordingInstance && s_recordingInstance->m_recording != RecordTarget::None)
    {
        auto* kb = reinterpret_cast<KBDLLHOOKSTRUCT*>(lParam);
        if (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN)
        {
            UINT vk = kb->vkCode;
            if (IsModifierVk(vk))
            {
                // Track & swallow Win key press while recording so Start Menu won't pop up
                if (vk == VK_LWIN || vk == VK_RWIN)
                {
                    s_recordingInstance->m_recWinDown = true;
                    return 1;
                }
                return CallNextHookEx(nullptr, nCode, wParam, lParam);
            }

            bool win = s_recordingInstance->m_recWinDown ||
                       (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0 ||
                       (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;
            bool ctrl = (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
            bool alt = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;

            auto* self = s_recordingInstance;
            if (vk == VK_ESCAPE && !win && !ctrl && !alt && !shift)
            {
                self->StopRecording();
                return 1;
            }

            HotkeyData captured{};
            if (vk == VK_BACK && !win && !ctrl && !alt && !shift)
            {
                // Clear hotkey
                captured = HotkeyData{};
            }
            else
            {
                captured.win = win;
                captured.ctrl = ctrl;
                captured.alt = alt;
                captured.shift = shift;
                captured.code = vk;
            }

            switch (self->m_recording)
            {
            case RecordTarget::Pin:
                self->m_draft.hotkey = captured;
                break;
            case RecordTarget::IncOpacity:
                self->m_draft.increaseOpacityHotkey = captured;
                break;
            case RecordTarget::DecOpacity:
                self->m_draft.decreaseOpacityHotkey = captured;
                break;
            default:
                break;
            }

            self->StopRecording();
            return 1;
        }
        else if (wParam == WM_KEYUP || wParam == WM_SYSKEYUP)
        {
            if (kb->vkCode == VK_LWIN || kb->vkCode == VK_RWIN)
            {
                s_recordingInstance->m_recWinDown = false;
                return 1;
            }
        }
    }
    return CallNextHookEx(nullptr, nCode, wParam, lParam);
}

LRESULT CALLBACK SettingsDialog::StaticWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) noexcept
{
    auto* self = reinterpret_cast<SettingsDialog*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self && msg == WM_NCCREATE)
    {
        auto* cs = reinterpret_cast<LPCREATESTRUCTW>(lp);
        self = static_cast<SettingsDialog*>(cs->lpCreateParams);
        self->m_hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    return self ? self->WndProc(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT SettingsDialog::WndProc(UINT msg, WPARAM wp, LPARAM lp) noexcept
{
    switch (msg)
    {
    case WM_CTLCOLORSTATIC:
    {
        HWND ctrl = reinterpret_cast<HWND>(lp);
        if (ctrl == m_lblColorSwatch && m_colorSwatchBrush)
        {
            return reinterpret_cast<LRESULT>(m_colorSwatchBrush);
        }
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, GetSysColor(COLOR_WINDOWTEXT));
        return reinterpret_cast<LRESULT>(m_bgBrush);
    }

    case WM_CTLCOLORBTN:
    {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetBkColor(hdc, GetSysColor(COLOR_WINDOW));
        return reinterpret_cast<LRESULT>(m_bgBrush);
    }

    case WM_HSCROLL:
    {
        HWND slider = reinterpret_cast<HWND>(lp);
        if (slider == m_sldThickness)
        {
            int pos = static_cast<int>(SendMessageW(m_sldThickness, TBM_GETPOS, 0, 0));
            m_draft.frameThickness = pos;
            std::wstring s = std::to_wstring(pos) + L" px";
            SetWindowTextW(m_lblThicknessVal, s.c_str());
        }
        else if (slider == m_sldOpacity)
        {
            int pos = static_cast<int>(SendMessageW(m_sldOpacity, TBM_GETPOS, 0, 0));
            m_draft.frameOpacity = pos;
            std::wstring s = std::to_wstring(pos) + L"%";
            SetWindowTextW(m_lblOpacityVal, s.c_str());
        }
        return 0;
    }

    case WM_COMMAND:
    {
        const int id = LOWORD(wp);
        const int code = HIWORD(wp);

        if (id == IDC_BTN_HOTKEY_PIN && code == BN_CLICKED)
        {
            StartRecording(RecordTarget::Pin);
            return 0;
        }
        if (id == IDC_BTN_HOTKEY_INC && code == BN_CLICKED)
        {
            StartRecording(RecordTarget::IncOpacity);
            return 0;
        }
        if (id == IDC_BTN_HOTKEY_DEC && code == BN_CLICKED)
        {
            StartRecording(RecordTarget::DecOpacity);
            return 0;
        }
        if (id == IDC_CHK_FRAME || id == IDC_CHK_ACCENT)
        {
            m_draft.enableFrame = (SendMessageW(m_chkFrameEnabled, BM_GETCHECK, 0, 0) == BST_CHECKED);
            m_draft.frameAccentColor = (SendMessageW(m_chkAccentColor, BM_GETCHECK, 0, 0) == BST_CHECKED);
            UpdateColorSwatch();
            UpdateControlStates();
            return 0;
        }
        if ((id == IDC_BTN_PICK_COLOR && code == BN_CLICKED) || (id == IDC_SWATCH_COLOR && code == STN_CLICKED))
        {
            if (m_draft.frameAccentColor)
            {
                return 0;
            }
            StopRecording();
            static COLORREF customColors[16] = {
                RGB(0, 173, 239), RGB(255, 64, 64), RGB(0, 200, 83), RGB(255, 193, 7),
                RGB(156, 39, 176), RGB(255, 87, 34), RGB(33, 150, 243), RGB(233, 30, 99)
            };
            CHOOSECOLORW cc{};
            cc.lStructSize = sizeof(cc);
            cc.hwndOwner = m_hwnd;
            cc.lpCustColors = customColors;
            cc.rgbResult = m_draft.frameColor;
            cc.Flags = CC_FULLOPEN | CC_RGBINIT;
            if (ChooseColorW(&cc))
            {
                m_draft.frameColor = cc.rgbResult;
                UpdateColorSwatch();
            }
            return 0;
        }
        if (id == IDC_BTN_RESET && code == BN_CLICKED)
        {
            StopRecording();
            m_draft = Settings{};
            SyncFromDraft();
            return 0;
        }
        if (id == IDC_BTN_APPLY && code == BN_CLICKED)
        {
            ApplyDraft();
            return 0;
        }
        if (id == IDC_BTN_OK && code == BN_CLICKED)
        {
            ApplyDraft();
            DestroyWindow(m_hwnd);
            return 0;
        }
        if (id == IDC_BTN_CANCEL && code == BN_CLICKED)
        {
            StopRecording();
            DestroyWindow(m_hwnd);
            return 0;
        }
        break;
    }

    case WM_ACTIVATE:
        if (LOWORD(wp) == WA_INACTIVE)
        {
            StopRecording();
        }
        return 0;

    case WM_CLOSE:
        StopRecording();
        DestroyWindow(m_hwnd);
        return 0;

    case WM_NCDESTROY:
        StopRecording();
        SetWindowLongPtrW(m_hwnd, GWLP_USERDATA, 0);
        m_hwnd = nullptr;
        return 0;
    }

    return DefWindowProcW(m_hwnd, msg, wp, lp);
}
