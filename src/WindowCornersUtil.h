#pragma once

// Extracted directly from Microsoft PowerToys AlwaysOnTop/WindowCornersUtil.h
namespace WindowCornerUtils
{
    int CornerPreference(HWND window) noexcept;
    int CornersRadius(HWND window) noexcept;
}
