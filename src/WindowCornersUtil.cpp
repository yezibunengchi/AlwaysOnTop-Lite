#include "pch.h"
#include "WindowCornersUtil.h"

// Compatibility guards for MinGW-w64 / older Windows SDK headers
#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE static_cast<DWMWINDOWATTRIBUTE>(33)
#endif

namespace
{
    constexpr int kDwmwcpDefault = 0;
    constexpr int kDwmwcpDoNotRound = 1;
    constexpr int kDwmwcpRound = 2;
    constexpr int kDwmwcpRoundSmall = 3;
}

// Extracted directly from Microsoft PowerToys AlwaysOnTop/WindowCornersUtil.cpp
int WindowCornerUtils::CornerPreference(HWND window) noexcept
{
    int cornerPreference = -1;
    HRESULT res = DwmGetWindowAttribute(window, DWMWA_WINDOW_CORNER_PREFERENCE, &cornerPreference, sizeof(cornerPreference));
    if (res != S_OK)
    {
        return -1;
    }
    return cornerPreference;
}

int WindowCornerUtils::CornersRadius(HWND window) noexcept
{
    int cornerPreference = CornerPreference(window);

    switch (cornerPreference)
    {
    case kDwmwcpRound:
        return 8;
    case kDwmwcpRoundSmall:
        return 4;
    case kDwmwcpDefault:
        return 8;
    case kDwmwcpDoNotRound:
    default:
        return 0;
    }
}
