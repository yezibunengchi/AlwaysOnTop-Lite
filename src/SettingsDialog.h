#pragma once

#include "pch.h"
#include "Settings.h"

class SettingsDialog
{
public:
    using HotkeyCheckCallback = std::function<std::wstring()>;

    explicit SettingsDialog(HINSTANCE hInstance);
    ~SettingsDialog();

    void Show(HWND parentOwner, HotkeyCheckCallback checkHotkeys = nullptr);
    void Close();
    bool IsOpen() const noexcept { return m_hwnd != nullptr && IsWindow(m_hwnd); }
    HWND GetHwnd() const noexcept { return m_hwnd; }

private:
    enum class RecordTarget
    {
        None = 0,
        Pin,
        IncOpacity,
        DecOpacity
    };

    HINSTANCE m_hInstance = nullptr;
    HWND m_hwnd = nullptr;
    HFONT m_font = nullptr;
    HFONT m_boldFont = nullptr;
    HBRUSH m_bgBrush = nullptr;
    HBRUSH m_colorSwatchBrush = nullptr;
    UINT m_dpi = 96;

    Settings m_draft{};
    bool m_draftStartup = false;
    HotkeyCheckCallback m_checkHotkeys;

    // Controls
    HWND m_btnHotkeyPin = nullptr;
    HWND m_btnHotkeyInc = nullptr;
    HWND m_btnHotkeyDec = nullptr;

    HWND m_chkFrameEnabled = nullptr;
    HWND m_chkAccentColor = nullptr;
    HWND m_lblColorSwatch = nullptr;
    HWND m_btnPickColor = nullptr;
    HWND m_sldThickness = nullptr;
    HWND m_lblThicknessVal = nullptr;
    HWND m_sldOpacity = nullptr;
    HWND m_lblOpacityVal = nullptr;
    HWND m_chkRoundCorners = nullptr;

    HWND m_chkSound = nullptr;
    HWND m_chkGameMode = nullptr;
    HWND m_chkSystemMenu = nullptr;
    HWND m_chkStartup = nullptr;
    HWND m_edtExcluded = nullptr;

    // Hotkey capture state
    RecordTarget m_recording = RecordTarget::None;
    HHOOK m_kbHook = nullptr;
    bool m_recWinDown = false;
    static inline SettingsDialog* s_recordingInstance = nullptr;

    int S(int px) const noexcept { return MulDiv(px, static_cast<int>(m_dpi), 96); }

    void CreateControls();
    void SyncFromDraft();
    void ReadIntoDraft();
    void UpdateColorSwatch();
    void UpdateControlStates();
    void ApplyDraft();
    void StartRecording(RecordTarget target);
    void StopRecording();

    static LRESULT CALLBACK StaticWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) noexcept;
    LRESULT WndProc(UINT msg, WPARAM wp, LPARAM lp) noexcept;
    static LRESULT CALLBACK LowLevelKeyboardProc(int nCode, WPARAM wParam, LPARAM lParam) noexcept;
};
