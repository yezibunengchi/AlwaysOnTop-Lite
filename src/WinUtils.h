#pragma once

#include "pch.h"
#include <shellscalingapi.h>

// Extracted & adapted from Microsoft PowerToys src/common/Display/dpi_aware.cpp
// and src/common/utils/{game_mode,process_path,excluded_apps}.h

namespace DPIAware
{
    constexpr UINT DEFAULT_DPI = 96;

    inline void EnableDPIAwarenessForThisProcess() noexcept
    {
        using SetProcessDpiAwarenessContextFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
        if (HMODULE user32 = GetModuleHandleW(L"user32.dll"))
        {
            auto fn = reinterpret_cast<SetProcessDpiAwarenessContextFn>(
                GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
            if (fn)
            {
                fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
                return;
            }
        }
        SetProcessDPIAware();
    }

    inline HRESULT GetScreenDPIForMonitor(HMONITOR targetMonitor, UINT& dpi) noexcept
    {
        if (targetMonitor != nullptr)
        {
            UINT dummy = 0;
            return GetDpiForMonitor(targetMonitor, MDT_EFFECTIVE_DPI, &dpi, &dummy);
        }
        dpi = DEFAULT_DPI;
        return E_FAIL;
    }

    inline HRESULT GetScreenDPIForWindow(HWND hwnd, UINT& dpi) noexcept
    {
        HMONITOR targetMonitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
        return GetScreenDPIForMonitor(targetMonitor, dpi);
    }
}

namespace WinUtils
{
    inline bool DetectGameMode() noexcept
    {
        QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
        if (SHQueryUserNotificationState(&state) != S_OK)
        {
            return false;
        }
        return state == QUNS_RUNNING_D3D_FULL_SCREEN;
    }

    inline std::wstring GetModuleFilePath(HMODULE mod = nullptr)
    {
        std::wstring buf(MAX_PATH, L'\0');
        DWORD len = GetModuleFileNameW(mod, buf.data(), static_cast<DWORD>(buf.size()));
        while (len == buf.size() && GetLastError() == ERROR_INSUFFICIENT_BUFFER)
        {
            buf.resize(buf.size() * 2);
            len = GetModuleFileNameW(mod, buf.data(), static_cast<DWORD>(buf.size()));
        }
        buf.resize(len);
        return buf;
    }

    inline std::wstring GetModuleDirectory(HMODULE mod = nullptr)
    {
        std::wstring path = GetModuleFilePath(mod);
        size_t pos = path.find_last_of(L"\\/");
        if (pos != std::wstring::npos)
        {
            path.resize(pos);
        }
        return path;
    }

    inline std::wstring GetProcessPath(DWORD pid) noexcept
    {
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process)
        {
            process = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
        }
        std::wstring name;
        if (process && process != INVALID_HANDLE_VALUE)
        {
            name.resize(MAX_PATH);
            DWORD nameLen = static_cast<DWORD>(name.length());
            if (QueryFullProcessImageNameW(process, 0, name.data(), &nameLen) == 0)
            {
                nameLen = 0;
            }
            name.resize(nameLen);
            CloseHandle(process);
        }
        return name;
    }

    inline std::wstring GetProcessPath(HWND window) noexcept
    {
        static const std::wstring appFrameHost = L"ApplicationFrameHost.exe";
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        auto name = GetProcessPath(pid);

        if (name.length() >= appFrameHost.length() &&
            _wcsicmp(name.c_str() + (name.length() - appFrameHost.length()), appFrameHost.c_str()) == 0)
        {
            DWORD newPid = pid;
            EnumChildWindows(
                window,
                [](HWND hwnd, LPARAM param) -> BOOL {
                    auto newPidPtr = reinterpret_cast<DWORD*>(param);
                    DWORD childPid = 0;
                    GetWindowThreadProcessId(hwnd, &childPid);
                    if (childPid != *newPidPtr)
                    {
                        *newPidPtr = childPid;
                        return FALSE;
                    }
                    return TRUE;
                },
                reinterpret_cast<LPARAM>(&newPid));
            if (newPid != pid)
            {
                return GetProcessPath(newPid);
            }
        }
        return name;
    }

    inline bool FindAppNameInPath(const std::wstring& whereUpper, const std::vector<std::wstring>& whatUpper)
    {
        const auto lastSlash = whereUpper.rfind(L'\\');
        for (const auto& row : whatUpper)
        {
            if (row.empty())
            {
                continue;
            }
            const auto pos = whereUpper.rfind(row);
            if (pos != std::wstring::npos &&
                (lastSlash == std::wstring::npos || (pos <= lastSlash + 1 && pos + row.length() > lastSlash)))
            {
                return true;
            }
        }
        return false;
    }

    inline bool CheckExcludedAppWithTitle(HWND hwnd, const std::vector<std::wstring>& excludedUpper)
    {
        wchar_t title[256] = {};
        int len = GetWindowTextW(hwnd, title, 255);
        if (len <= 0)
        {
            return false;
        }
        std::wstring titleStr(title, static_cast<size_t>(len));
        CharUpperBuffW(titleStr.data(), static_cast<DWORD>(titleStr.length()));
        for (const auto& app : excludedUpper)
        {
            if (!app.empty() && titleStr.find(app) != std::wstring::npos)
            {
                return true;
            }
        }
        return false;
    }

    inline bool CheckExcludedApp(HWND hwnd, const std::wstring& processPathUpper, const std::vector<std::wstring>& excludedUpper)
    {
        if (excludedUpper.empty())
        {
            return false;
        }
        if (FindAppNameInPath(processPathUpper, excludedUpper))
        {
            return true;
        }
        return CheckExcludedAppWithTitle(hwnd, excludedUpper);
    }

    // Read Windows Accent Color without WinRT dependency
    inline COLORREF GetWindowsAccentColor() noexcept
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\DWM", 0, KEY_READ, &hKey) == ERROR_SUCCESS)
        {
            DWORD value = 0;
            DWORD size = sizeof(value);
            DWORD type = 0;
            if (RegQueryValueExW(hKey, L"AccentColor", nullptr, &type, reinterpret_cast<LPBYTE>(&value), &size) == ERROR_SUCCESS &&
                type == REG_DWORD)
            {
                RegCloseKey(hKey);
                // Registry AccentColor is stored as 0xAABBGGRR
                return RGB(value & 0xFF, (value >> 8) & 0xFF, (value >> 16) & 0xFF);
            }
            RegCloseKey(hKey);
        }

        DWORD colorization = 0;
        BOOL opaque = FALSE;
        if (SUCCEEDED(DwmGetColorizationColor(&colorization, &opaque)))
        {
            // DwmGetColorizationColor is 0xAARRGGBB
            return RGB((colorization >> 16) & 0xFF, (colorization >> 8) & 0xFF, colorization & 0xFF);
        }

        return RGB(0, 120, 215);
    }

    // Launch at Windows startup via HKCU Run key
    constexpr const wchar_t* STARTUP_REG_PATH = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
    constexpr const wchar_t* STARTUP_VALUE_NAME = L"AlwaysOnTopLite";

    inline bool IsStartupEnabled() noexcept
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, STARTUP_REG_PATH, 0, KEY_READ, &hKey) != ERROR_SUCCESS)
        {
            return false;
        }
        DWORD type = 0;
        DWORD size = 0;
        bool exists = (RegQueryValueExW(hKey, STARTUP_VALUE_NAME, nullptr, &type, nullptr, &size) == ERROR_SUCCESS);
        RegCloseKey(hKey);
        return exists;
    }

    inline bool SetStartupEnabled(bool enable) noexcept
    {
        HKEY hKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, STARTUP_REG_PATH, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS)
        {
            return false;
        }
        LONG res = ERROR_SUCCESS;
        if (enable)
        {
            std::wstring exePath = L"\"" + GetModuleFilePath() + L"\"";
            res = RegSetValueExW(
                hKey,
                STARTUP_VALUE_NAME,
                0,
                REG_SZ,
                reinterpret_cast<const BYTE*>(exePath.c_str()),
                static_cast<DWORD>((exePath.size() + 1) * sizeof(wchar_t)));
        }
        else
        {
            res = RegDeleteValueW(hKey, STARTUP_VALUE_NAME);
            if (res == ERROR_FILE_NOT_FOUND)
            {
                res = ERROR_SUCCESS;
            }
        }
        RegCloseKey(hKey);
        return res == ERROR_SUCCESS;
    }

    inline bool IsShellOrSystemDesktopWindow(HWND hwnd) noexcept
    {
        if (!hwnd || !IsWindow(hwnd))
        {
            return true;
        }
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        if (pid == GetCurrentProcessId())
        {
            return true;
        }
        wchar_t cls[128] = {};
        if (GetClassNameW(hwnd, cls, 127) > 0)
        {
            if (_wcsicmp(cls, L"Progman") == 0 ||
                _wcsicmp(cls, L"WorkerW") == 0 ||
                _wcsicmp(cls, L"Shell_TrayWnd") == 0 ||
                _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0 ||
                _wcsicmp(cls, L"Windows.UI.Core.CoreWindow") == 0)
            {
                return true;
            }
        }
        return false;
    }
}
