#pragma once

#include "pch.h"

// Extracted & adapted from Microsoft PowerToys AlwaysOnTop/Sound.h
class Sound
{
public:
    enum class Type
    {
        On,
        Off,
        IncreaseOpacity,
        DecreaseOpacity,
    };

    void Play(Type type) const noexcept
    {
        const wchar_t* wavName = nullptr;
        switch (type)
        {
        case Type::On:
            wavName = L"\\Media\\Speech On.wav";
            break;
        case Type::Off:
            wavName = L"\\Media\\Speech Sleep.wav";
            break;
        case Type::IncreaseOpacity:
            wavName = L"\\Media\\Windows Hardware Insert.wav";
            break;
        case Type::DecreaseOpacity:
            wavName = L"\\Media\\Windows Hardware Remove.wav";
            break;
        default:
            return;
        }

        wchar_t winDir[MAX_PATH] = {};
        UINT len = GetWindowsDirectoryW(winDir, MAX_PATH);
        if (len > 0 && len < MAX_PATH)
        {
            std::wstring fullPath(winDir, len);
            fullPath += wavName;
            if (PlaySoundW(fullPath.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT))
            {
                return;
            }
        }
        // Fallback to Windows default system beep if wav is missing
        MessageBeep(MB_OK);
    }
};
