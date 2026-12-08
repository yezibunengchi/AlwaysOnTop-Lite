#include "pch.h"
#include "AlwaysOnTop.h"
#include "WinHookEventIDs.h"

namespace
{
    const wchar_t* kInstanceMutexName = L"Local\\AlwaysOnTopLite_InstanceMutex";
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int)
{
    InitializeWinhookEventIds();

    HANDLE mutex = CreateMutexW(nullptr, TRUE, kInstanceMutexName);
    if (GetLastError() == ERROR_ALREADY_EXISTS)
    {
        // Notify existing instance to open its Settings window
        if (HWND existing = FindWindowW(L"AlwaysOnTopLite_MainWindow", nullptr))
        {
            PostMessageW(existing, WM_PRIV_SHOW_SETTINGS, 0, 0);
        }
        if (mutex) CloseHandle(mutex);
        return 0;
    }

    HRESULT hrCom = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    {
        AlwaysOnTop app(hInstance);

        MSG msg{};
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (SUCCEEDED(hrCom))
    {
        CoUninitialize();
    }
    if (mutex)
    {
        ReleaseMutex(mutex);
        CloseHandle(mutex);
    }
    return 0;
}
