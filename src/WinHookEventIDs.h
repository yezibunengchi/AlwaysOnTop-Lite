#pragma once

#include "pch.h"

// Extracted & adapted from Microsoft PowerToys AlwaysOnTop/WinHookEventIDs.h
struct WinHookEvent
{
    DWORD event;
    HWND hwnd;
    LONG idObject;
    LONG idChild;
    DWORD idEventThread;
    DWORD dwmsEventTime;
};

extern UINT WM_PRIV_SETTINGS_CHANGED;
extern UINT WM_PRIV_SHOW_SETTINGS;
extern UINT WM_TASKBAR_CREATED;

void InitializeWinhookEventIds();
