#include "pch.h"
#include "ScalingUtils.h"
#include "WinUtils.h"

// Extracted directly from Microsoft PowerToys AlwaysOnTop/ScalingUtils.cpp
float ScalingUtils::ScalingFactor(HWND window) noexcept
{
    UINT dpi = 96;
    HRESULT res = DPIAware::GetScreenDPIForWindow(window, dpi);
    if (res != S_OK)
    {
        return 1.0f;
    }

    return dpi / 96.0f;
}
