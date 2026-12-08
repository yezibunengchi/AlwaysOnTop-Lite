#include "pch.h"
#include "VirtualDesktopUtils.h"

// Extracted & adapted from Microsoft PowerToys AlwaysOnTop/VirtualDesktopUtils.cpp
VirtualDesktopUtils::VirtualDesktopUtils()
{
    HRESULT res = CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&m_vdManager));
    if (FAILED(res))
    {
        m_vdManager = nullptr;
    }
}

VirtualDesktopUtils::~VirtualDesktopUtils()
{
    if (m_vdManager)
    {
        m_vdManager->Release();
        m_vdManager = nullptr;
    }
}

bool VirtualDesktopUtils::IsWindowOnCurrentDesktop(HWND window) const
{
    if (!m_vdManager)
    {
        return true;
    }
    std::optional<GUID> id = GetDesktopId(window);
    return id.has_value();
}

std::optional<GUID> VirtualDesktopUtils::GetDesktopId(HWND window) const
{
    GUID id{};
    BOOL isWindowOnCurrentDesktop = FALSE;
    if (m_vdManager &&
        m_vdManager->IsWindowOnCurrentVirtualDesktop(window, &isWindowOnCurrentDesktop) == S_OK &&
        isWindowOnCurrentDesktop)
    {
        // Filter windows such as Windows Start Menu, Task Switcher, etc.
        if (m_vdManager->GetWindowDesktopId(window, &id) == S_OK && id != GUID_NULL)
        {
            return id;
        }
    }

    return std::nullopt;
}
