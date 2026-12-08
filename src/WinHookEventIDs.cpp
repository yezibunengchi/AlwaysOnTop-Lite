#include "pch.h"
#include "WinHookEventIDs.h"

// Extracted & adapted from Microsoft PowerToys AlwaysOnTop/WinHookEventIDs.cpp
UINT WM_PRIV_SETTINGS_CHANGED = 0;
UINT WM_PRIV_SHOW_SETTINGS = 0;
UINT WM_TASKBAR_CREATED = 0;

static std::once_flag g_initEventIdsFlag;

void InitializeWinhookEventIds()
{
    std::call_once(g_initEventIdsFlag, [] {
        WM_PRIV_SETTINGS_CHANGED = RegisterWindowMessageW(L"{11978F7B-221A-4E65-B8A8-693F7D6E4B25}");
        WM_PRIV_SHOW_SETTINGS = RegisterWindowMessageW(L"{9C1F0A44-8E2B-45F6-B382-1A6A7C0159F2}");
        WM_TASKBAR_CREATED = RegisterWindowMessageW(L"TaskbarCreated");
    });
}
