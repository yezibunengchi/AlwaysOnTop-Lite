#pragma once

#include "pch.h"
#include <shobjidl.h>

// Extracted directly from Microsoft PowerToys AlwaysOnTop/VirtualDesktopUtils.h
class VirtualDesktopUtils
{
public:
    VirtualDesktopUtils();
    ~VirtualDesktopUtils();

    bool IsWindowOnCurrentDesktop(HWND window) const;
    std::optional<GUID> GetDesktopId(HWND window) const;

private:
    IVirtualDesktopManager* m_vdManager = nullptr;
};
