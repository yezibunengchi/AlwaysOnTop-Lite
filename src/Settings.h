#pragma once

#include "pch.h"
#include "SettingsConstants.h"

class SettingsObserver;

struct HotkeyData
{
    bool win = false;
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    UINT code = 0;

    UINT get_modifiers() const noexcept
    {
        UINT mods = 0;
        if (win) mods |= MOD_WIN;
        if (ctrl) mods |= MOD_CONTROL;
        if (alt) mods |= MOD_ALT;
        if (shift) mods |= MOD_SHIFT;
        return mods;
    }

    UINT get_code() const noexcept { return code; }
    bool is_valid() const noexcept { return code != 0; }

    bool operator==(const HotkeyData& other) const noexcept
    {
        return win == other.win && ctrl == other.ctrl && alt == other.alt &&
               shift == other.shift && code == other.code;
    }
    bool operator!=(const HotkeyData& other) const noexcept { return !(*this == other); }

    static std::wstring VkToName(UINT vk);
    std::wstring ToDisplayString() const;
};

// Extracted & adapted from Microsoft PowerToys AlwaysOnTop/Settings.h
struct Settings
{
    HotkeyData hotkey{ true, true, false, false, 'T' };                         // Win + Ctrl + T
    HotkeyData increaseOpacityHotkey{ true, true, false, false, VK_OEM_PLUS };  // Win + Ctrl + +
    HotkeyData decreaseOpacityHotkey{ true, true, false, false, VK_OEM_MINUS }; // Win + Ctrl + -

    static constexpr int minTransparencyPercentage = 20;
    static constexpr int maxTransparencyPercentage = 100;
    static constexpr int transparencyStep = 10;

    bool showInSystemMenu = false;
    bool enableFrame = true;
    bool enableSound = true;
    bool roundCornersEnabled = true;
    bool blockInGameMode = true;
    bool frameAccentColor = true;
    int frameThickness = 4;
    int frameOpacity = 100;
    COLORREF frameColor = RGB(0, 173, 239);
    std::wstring excludedAppsRaw{};
    std::vector<std::wstring> excludedApps{}; // uppercase parsed entries
};

class AlwaysOnTopSettings
{
public:
    static AlwaysOnTopSettings& instance();
    static inline std::shared_ptr<const Settings> settings()
    {
        std::lock_guard<std::mutex> lock(instance().m_mutex);
        return instance().m_settings;
    }

    static std::wstring GetSettingsFilePath();
    static std::wstring RGBToHex(COLORREF color);
    static COLORREF HexToRGB(std::wstring_view hex, COLORREF fallback = RGB(0, 173, 239));
    static std::vector<std::wstring> ParseExcludedApps(const std::wstring& raw);

    void AddObserver(SettingsObserver& observer);
    void RemoveObserver(SettingsObserver& observer);

    void LoadSettings();
    bool SaveSettings(const Settings& s) const;
    void ApplySettings(const Settings& updated, bool saveToFile = true);
    void NotifyAccentColorChanged() const;

private:
    AlwaysOnTopSettings();
    ~AlwaysOnTopSettings() = default;

    mutable std::mutex m_mutex;
    std::shared_ptr<const Settings> m_settings;
    std::unordered_set<SettingsObserver*> m_observers;

    void NotifyObservers(SettingId id) const;
};
