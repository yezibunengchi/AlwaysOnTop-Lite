#include "pch.h"
#include "Settings.h"
#include "SettingsObserver.h"
#include "WinUtils.h"

#include <cstdio>

namespace
{
    std::string WideToUtf8(const std::wstring& w)
    {
        if (w.empty()) return {};
        int len = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
        if (len <= 0) return {};
        std::string s(static_cast<size_t>(len), '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), s.data(), len, nullptr, nullptr);
        return s;
    }

    std::wstring Utf8ToWide(const std::string& s)
    {
        if (s.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
        if (len <= 0) return {};
        std::wstring w(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), w.data(), len);
        return w;
    }

    std::string EscapeJsonString(const std::string& in)
    {
        std::string out;
        out.reserve(in.size() + 8);
        for (char c : in)
        {
            switch (c)
            {
            case '\"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\r': out += "\\r"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            default: out.push_back(c); break;
            }
        }
        return out;
    }

    // Minimal resilient JSON helpers for our settings.json schema
    size_t SkipWs(const std::string& s, size_t pos)
    {
        while (pos < s.size() && (s[pos] == ' ' || s[pos] == '\t' || s[pos] == '\r' || s[pos] == '\n'))
        {
            ++pos;
        }
        return pos;
    }

    std::optional<size_t> FindKeyInRange(const std::string& json, size_t start, size_t end, const std::string& key)
    {
        std::string quoted = "\"" + key + "\"";
        int depth = 0;
        bool inStr = false;
        for (size_t i = start; i < end; ++i)
        {
            char c = json[i];
            if (inStr)
            {
                if (c == '\\' && i + 1 < end) { ++i; continue; }
                if (c == '\"') inStr = false;
                continue;
            }
            if (c == '{') { ++depth; continue; }
            if (c == '}') { --depth; continue; }
            if (c == '\"')
            {
                if (depth == 1 && i + quoted.size() <= end && json.compare(i, quoted.size(), quoted) == 0)
                {
                    size_t p = SkipWs(json, i + quoted.size());
                    if (p < end && json[p] == ':')
                    {
                        return SkipWs(json, p + 1);
                    }
                }
                inStr = true;
            }
        }
        return std::nullopt;
    }

    std::optional<std::pair<size_t, size_t>> ExtractObjectRange(const std::string& json, size_t valPos, size_t end)
    {
        if (valPos >= end || json[valPos] != '{') return std::nullopt;
        int depth = 0;
        bool inStr = false;
        for (size_t i = valPos; i < end; ++i)
        {
            char c = json[i];
            if (inStr)
            {
                if (c == '\\' && i + 1 < end) { ++i; continue; }
                if (c == '\"') inStr = false;
                continue;
            }
            if (c == '\"') { inStr = true; continue; }
            if (c == '{') ++depth;
            else if (c == '}')
            {
                --depth;
                if (depth == 0)
                {
                    return std::make_pair(valPos, i + 1);
                }
            }
        }
        return std::nullopt;
    }

    std::optional<bool> ParseBoolAt(const std::string& json, size_t pos, size_t end)
    {
        if (pos + 4 <= end && json.compare(pos, 4, "true") == 0) return true;
        if (pos + 5 <= end && json.compare(pos, 5, "false") == 0) return false;
        return std::nullopt;
    }

    std::optional<int> ParseIntAt(const std::string& json, size_t pos, size_t end)
    {
        if (pos >= end) return std::nullopt;
        size_t p = pos;
        if (json[p] == '-') ++p;
        if (p >= end || json[p] < '0' || json[p] > '9') return std::nullopt;
        while (p < end && json[p] >= '0' && json[p] <= '9') ++p;
        try
        {
            return std::stoi(json.substr(pos, p - pos));
        }
        catch (...)
        {
            return std::nullopt;
        }
    }

    std::optional<std::string> ParseStringAt(const std::string& json, size_t pos, size_t end)
    {
        if (pos >= end || json[pos] != '\"') return std::nullopt;
        std::string out;
        for (size_t i = pos + 1; i < end; ++i)
        {
            char c = json[i];
            if (c == '\"') return out;
            if (c == '\\' && i + 1 < end)
            {
                char n = json[++i];
                switch (n)
                {
                case '\"': out.push_back('\"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                default: out.push_back(n); break;
                }
            }
            else
            {
                out.push_back(c);
            }
        }
        return std::nullopt;
    }

    std::optional<HotkeyData> ParseHotkeyObject(const std::string& json, size_t valPos, size_t end)
    {
        auto range = ExtractObjectRange(json, valPos, end);
        if (!range) return std::nullopt;
        HotkeyData hk{};
        if (auto p = FindKeyInRange(json, range->first, range->second, "win"))
            if (auto v = ParseBoolAt(json, *p, range->second)) hk.win = *v;
        if (auto p = FindKeyInRange(json, range->first, range->second, "ctrl"))
            if (auto v = ParseBoolAt(json, *p, range->second)) hk.ctrl = *v;
        if (auto p = FindKeyInRange(json, range->first, range->second, "alt"))
            if (auto v = ParseBoolAt(json, *p, range->second)) hk.alt = *v;
        if (auto p = FindKeyInRange(json, range->first, range->second, "shift"))
            if (auto v = ParseBoolAt(json, *p, range->second)) hk.shift = *v;
        if (auto p = FindKeyInRange(json, range->first, range->second, "code"))
            if (auto v = ParseIntAt(json, *p, range->second)) hk.code = static_cast<UINT>(*v);
        return hk;
    }
}

std::wstring HotkeyData::VkToName(UINT vk)
{
    if (vk >= 'A' && vk <= 'Z')
    {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= '0' && vk <= '9')
    {
        return std::wstring(1, static_cast<wchar_t>(vk));
    }
    if (vk >= VK_F1 && vk <= VK_F24)
    {
        return L"F" + std::to_wstring(vk - VK_F1 + 1);
    }
    switch (vk)
    {
    case 0: return L"无";
    case VK_OEM_PLUS: return L"+";
    case VK_OEM_MINUS: return L"-";
    case VK_OEM_1: return L";";
    case VK_OEM_2: return L"/";
    case VK_OEM_3: return L"`";
    case VK_OEM_4: return L"[";
    case VK_OEM_5: return L"\\";
    case VK_OEM_6: return L"]";
    case VK_OEM_7: return L"'";
    case VK_OEM_COMMA: return L",";
    case VK_OEM_PERIOD: return L".";
    case VK_SPACE: return L"Space";
    case VK_TAB: return L"Tab";
    case VK_RETURN: return L"Enter";
    case VK_BACK: return L"Backspace";
    case VK_INSERT: return L"Insert";
    case VK_DELETE: return L"Delete";
    case VK_HOME: return L"Home";
    case VK_END: return L"End";
    case VK_PRIOR: return L"PageUp";
    case VK_NEXT: return L"PageDown";
    case VK_UP: return L"Up";
    case VK_DOWN: return L"Down";
    case VK_LEFT: return L"Left";
    case VK_RIGHT: return L"Right";
    case VK_ADD: return L"Num+";
    case VK_SUBTRACT: return L"Num-";
    case VK_MULTIPLY: return L"Num*";
    case VK_DIVIDE: return L"Num/";
    default:
    {
        UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
        wchar_t name[64] = {};
        if (scan != 0 && GetKeyNameTextW(static_cast<LONG>(scan << 16), name, 64) > 0)
        {
            return name;
        }
        wchar_t hexBuf[16] = {};
        swprintf_s(hexBuf, L"0x%02X", vk);
        return hexBuf;
    }
    }
}

std::wstring HotkeyData::ToDisplayString() const
{
    if (code == 0)
    {
        return L"未设置";
    }
    std::wstring res;
    if (win) res += L"Win + ";
    if (ctrl) res += L"Ctrl + ";
    if (alt) res += L"Alt + ";
    if (shift) res += L"Shift + ";
    res += VkToName(code);
    return res;
}

AlwaysOnTopSettings::AlwaysOnTopSettings() :
    m_settings(std::make_shared<Settings>())
{
}

AlwaysOnTopSettings& AlwaysOnTopSettings::instance()
{
    static AlwaysOnTopSettings inst;
    return inst;
}

std::wstring AlwaysOnTopSettings::GetSettingsFilePath()
{
    // Portable first: try same directory as exe
    std::wstring exeDir = WinUtils::GetModuleDirectory();
    std::wstring portablePath = exeDir + L"\\settings.json";

    // Check if exe directory is writable
    if (GetFileAttributesW(portablePath.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        HANDLE h = CreateFileW(portablePath.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE)
        {
            CloseHandle(h);
            return portablePath;
        }
    }
    else
    {
        std::wstring testFile = exeDir + L"\\.aot_write_test";
        HANDLE h = CreateFileW(testFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
        if (h != INVALID_HANDLE_VALUE)
        {
            CloseHandle(h);
            return portablePath;
        }
    }

    // Fallback to %LOCALAPPDATA%\AlwaysOnTopLite\settings.json
    wchar_t appData[MAX_PATH] = {};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, appData)))
    {
        std::wstring dir = std::wstring(appData) + L"\\AlwaysOnTopLite";
        CreateDirectoryW(dir.c_str(), nullptr);
        return dir + L"\\settings.json";
    }
    return portablePath;
}

std::wstring AlwaysOnTopSettings::RGBToHex(COLORREF color)
{
    wchar_t buf[16] = {};
    swprintf_s(buf, L"#%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
    return buf;
}

COLORREF AlwaysOnTopSettings::HexToRGB(std::wstring_view hex, COLORREF fallback)
{
    while (!hex.empty() && (hex.front() == L' ' || hex.front() == L'\t' || hex.front() == L'#'))
    {
        hex.remove_prefix(1);
    }
    while (!hex.empty() && (hex.back() == L' ' || hex.back() == L'\t'))
    {
        hex.remove_suffix(1);
    }
    if (hex.empty())
    {
        return fallback;
    }
    try
    {
        unsigned long tmp = std::stoul(std::wstring(hex), nullptr, 16);
        BYTE r = static_cast<BYTE>((tmp & 0xFF0000) >> 16);
        BYTE g = static_cast<BYTE>((tmp & 0x00FF00) >> 8);
        BYTE b = static_cast<BYTE>(tmp & 0x0000FF);
        return RGB(r, g, b);
    }
    catch (...)
    {
        return fallback;
    }
}

std::vector<std::wstring> AlwaysOnTopSettings::ParseExcludedApps(const std::wstring& raw)
{
    std::vector<std::wstring> result;
    std::wstring upper = raw;
    if (!upper.empty())
    {
        CharUpperBuffW(upper.data(), static_cast<DWORD>(upper.size()));
    }

    size_t i = 0;
    while (i < upper.size())
    {
        while (i < upper.size() && (upper[i] == L'\r' || upper[i] == L'\n' || upper[i] == L' ' || upper[i] == L'\t'))
        {
            ++i;
        }
        if (i >= upper.size()) break;
        size_t end = upper.find_first_of(L"\r\n", i);
        if (end == std::wstring::npos) end = upper.size();
        size_t trimmedEnd = end;
        while (trimmedEnd > i && (upper[trimmedEnd - 1] == L' ' || upper[trimmedEnd - 1] == L'\t'))
        {
            --trimmedEnd;
        }
        if (trimmedEnd > i)
        {
            result.emplace_back(upper.substr(i, trimmedEnd - i));
        }
        i = end;
    }
    return result;
}

void AlwaysOnTopSettings::AddObserver(SettingsObserver& observer)
{
    m_observers.insert(&observer);
}

void AlwaysOnTopSettings::RemoveObserver(SettingsObserver& observer)
{
    m_observers.erase(&observer);
}

void AlwaysOnTopSettings::LoadSettings()
{
    std::wstring path = GetSettingsFilePath();
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        // Create default settings.json on first run
        SaveSettings(*settings());
        return;
    }

    LARGE_INTEGER fileSize{};
    std::string content;
    if (GetFileSizeEx(hFile, &fileSize) && fileSize.QuadPart > 0 && fileSize.QuadPart < 1024 * 1024)
    {
        content.resize(static_cast<size_t>(fileSize.QuadPart));
        DWORD bytesRead = 0;
        if (!ReadFile(hFile, content.data(), static_cast<DWORD>(content.size()), &bytesRead, nullptr))
        {
            content.clear();
        }
        else
        {
            content.resize(bytesRead);
        }
    }
    CloseHandle(hFile);

    if (content.empty())
    {
        return;
    }

    // Strip UTF-8 BOM if present
    if (content.size() >= 3 &&
        static_cast<unsigned char>(content[0]) == 0xEF &&
        static_cast<unsigned char>(content[1]) == 0xBB &&
        static_cast<unsigned char>(content[2]) == 0xBF)
    {
        content.erase(0, 3);
    }

    Settings loaded = *settings();
    const size_t end = content.size();

    if (auto p = FindKeyInRange(content, 0, end, "hotkey"))
        if (auto hk = ParseHotkeyObject(content, *p, end)) loaded.hotkey = *hk;
    if (auto p = FindKeyInRange(content, 0, end, "increase-opacity-hotkey"))
        if (auto hk = ParseHotkeyObject(content, *p, end)) loaded.increaseOpacityHotkey = *hk;
    if (auto p = FindKeyInRange(content, 0, end, "decrease-opacity-hotkey"))
        if (auto hk = ParseHotkeyObject(content, *p, end)) loaded.decreaseOpacityHotkey = *hk;

    if (auto p = FindKeyInRange(content, 0, end, "sound-enabled"))
        if (auto v = ParseBoolAt(content, *p, end)) loaded.enableSound = *v;
    if (auto p = FindKeyInRange(content, 0, end, "show-in-system-menu"))
        if (auto v = ParseBoolAt(content, *p, end)) loaded.showInSystemMenu = *v;
    if (auto p = FindKeyInRange(content, 0, end, "frame-enabled"))
        if (auto v = ParseBoolAt(content, *p, end)) loaded.enableFrame = *v;
    if (auto p = FindKeyInRange(content, 0, end, "frame-thickness"))
        if (auto v = ParseIntAt(content, *p, end)) loaded.frameThickness = std::clamp(*v, 1, 20);
    if (auto p = FindKeyInRange(content, 0, end, "frame-color"))
        if (auto v = ParseStringAt(content, *p, end)) loaded.frameColor = HexToRGB(Utf8ToWide(*v), loaded.frameColor);
    if (auto p = FindKeyInRange(content, 0, end, "frame-opacity"))
        if (auto v = ParseIntAt(content, *p, end)) loaded.frameOpacity = std::clamp(*v, 10, 100);
    if (auto p = FindKeyInRange(content, 0, end, "do-not-activate-on-game-mode"))
        if (auto v = ParseBoolAt(content, *p, end)) loaded.blockInGameMode = *v;
    if (auto p = FindKeyInRange(content, 0, end, "frame-accent-color"))
        if (auto v = ParseBoolAt(content, *p, end)) loaded.frameAccentColor = *v;
    if (auto p = FindKeyInRange(content, 0, end, "round-corners-enabled"))
        if (auto v = ParseBoolAt(content, *p, end)) loaded.roundCornersEnabled = *v;
    if (auto p = FindKeyInRange(content, 0, end, "excluded-apps"))
    {
        if (auto v = ParseStringAt(content, *p, end))
        {
            loaded.excludedAppsRaw = Utf8ToWide(*v);
            loaded.excludedApps = ParseExcludedApps(loaded.excludedAppsRaw);
        }
    }

    ApplySettings(loaded, false);
}

bool AlwaysOnTopSettings::SaveSettings(const Settings& s) const
{
    auto formatHk = [](const HotkeyData& hk) -> std::string {
        std::string res = "{ \"win\": ";
        res += (hk.win ? "true" : "false");
        res += ", \"ctrl\": ";
        res += (hk.ctrl ? "true" : "false");
        res += ", \"alt\": ";
        res += (hk.alt ? "true" : "false");
        res += ", \"shift\": ";
        res += (hk.shift ? "true" : "false");
        res += ", \"code\": ";
        res += std::to_string(hk.code);
        res += " }";
        return res;
    };

    std::string data;
    data.reserve(512);
    data += "{\n";
    data += "  \"hotkey\": " + formatHk(s.hotkey) + ",\n";
    data += "  \"increase-opacity-hotkey\": " + formatHk(s.increaseOpacityHotkey) + ",\n";
    data += "  \"decrease-opacity-hotkey\": " + formatHk(s.decreaseOpacityHotkey) + ",\n";
    data += std::string("  \"frame-enabled\": ") + (s.enableFrame ? "true" : "false") + ",\n";
    data += std::string("  \"frame-accent-color\": ") + (s.frameAccentColor ? "true" : "false") + ",\n";
    data += "  \"frame-color\": \"" + WideToUtf8(RGBToHex(s.frameColor)) + "\",\n";
    data += "  \"frame-thickness\": " + std::to_string(s.frameThickness) + ",\n";
    data += "  \"frame-opacity\": " + std::to_string(s.frameOpacity) + ",\n";
    data += std::string("  \"round-corners-enabled\": ") + (s.roundCornersEnabled ? "true" : "false") + ",\n";
    data += std::string("  \"sound-enabled\": ") + (s.enableSound ? "true" : "false") + ",\n";
    data += std::string("  \"do-not-activate-on-game-mode\": ") + (s.blockInGameMode ? "true" : "false") + ",\n";
    data += std::string("  \"show-in-system-menu\": ") + (s.showInSystemMenu ? "true" : "false") + ",\n";
    data += "  \"excluded-apps\": \"" + EscapeJsonString(WideToUtf8(s.excludedAppsRaw)) + "\"\n";
    data += "}\n";

    std::wstring path = GetSettingsFilePath();
    HANDLE hFile = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hFile == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    DWORD written = 0;
    BOOL ok = WriteFile(hFile, data.data(), static_cast<DWORD>(data.size()), &written, nullptr);
    CloseHandle(hFile);
    return ok && written == data.size();
}

void AlwaysOnTopSettings::ApplySettings(const Settings& updatedIn, bool saveToFile)
{
    Settings updated = updatedIn;
    updated.frameThickness = std::clamp(updated.frameThickness, 1, 20);
    updated.frameOpacity = std::clamp(updated.frameOpacity, 10, 100);
    updated.excludedApps = ParseExcludedApps(updated.excludedAppsRaw);

    std::vector<SettingId> changed;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        const Settings& cur = *m_settings;
        if (cur.hotkey != updated.hotkey) changed.push_back(SettingId::Hotkey);
        if (cur.increaseOpacityHotkey != updated.increaseOpacityHotkey) changed.push_back(SettingId::IncreaseOpacityHotkey);
        if (cur.decreaseOpacityHotkey != updated.decreaseOpacityHotkey) changed.push_back(SettingId::DecreaseOpacityHotkey);
        if (cur.enableSound != updated.enableSound) changed.push_back(SettingId::SoundEnabled);
        if (cur.showInSystemMenu != updated.showInSystemMenu) changed.push_back(SettingId::ShowInSystemMenu);
        if (cur.enableFrame != updated.enableFrame) changed.push_back(SettingId::FrameEnabled);
        if (cur.frameThickness != updated.frameThickness) changed.push_back(SettingId::FrameThickness);
        if (cur.frameColor != updated.frameColor) changed.push_back(SettingId::FrameColor);
        if (cur.frameOpacity != updated.frameOpacity) changed.push_back(SettingId::FrameOpacity);
        if (cur.blockInGameMode != updated.blockInGameMode) changed.push_back(SettingId::BlockInGameMode);
        if (cur.excludedApps != updated.excludedApps) changed.push_back(SettingId::ExcludeApps);
        if (cur.frameAccentColor != updated.frameAccentColor) changed.push_back(SettingId::FrameAccentColor);
        if (cur.roundCornersEnabled != updated.roundCornersEnabled) changed.push_back(SettingId::RoundCornersEnabled);

        m_settings = std::make_shared<Settings>(updated);
    }

    if (saveToFile)
    {
        SaveSettings(updated);
    }

    for (SettingId id : changed)
    {
        NotifyObservers(id);
    }
}

void AlwaysOnTopSettings::NotifyAccentColorChanged() const
{
    if (settings()->frameAccentColor)
    {
        NotifyObservers(SettingId::FrameAccentColor);
    }
}

void AlwaysOnTopSettings::NotifyObservers(SettingId id) const
{
    // Copy observer list in case an observer destroys/creates WindowBorders during callback
    std::vector<SettingsObserver*> snapshot(m_observers.begin(), m_observers.end());
    for (auto* observer : snapshot)
    {
        if (m_observers.find(observer) != m_observers.end() && observer->WantsToBeNotified(id))
        {
            observer->SettingsUpdate(id);
        }
    }
}
