#pragma once

#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NTDDI_VERSION
#define NTDDI_VERSION 0x0A000000
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif

#include <windows.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <commctrl.h>
#include <commdlg.h>
#include <mmsystem.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

// Minimal RAII COM pointer (replaces winrt::com_ptr without WinRT runtime dependency)
template <typename T>
class ComPtr
{
public:
    ComPtr() noexcept = default;
    ComPtr(std::nullptr_t) noexcept : m_ptr(nullptr) {}

    ComPtr(const ComPtr& other) noexcept : m_ptr(other.m_ptr)
    {
        if (m_ptr)
        {
            m_ptr->AddRef();
        }
    }

    ComPtr(ComPtr&& other) noexcept : m_ptr(other.m_ptr)
    {
        other.m_ptr = nullptr;
    }

    ~ComPtr() noexcept
    {
        Reset();
    }

    ComPtr& operator=(std::nullptr_t) noexcept
    {
        Reset();
        return *this;
    }

    ComPtr& operator=(const ComPtr& other) noexcept
    {
        if (this != &other)
        {
            Reset();
            m_ptr = other.m_ptr;
            if (m_ptr)
            {
                m_ptr->AddRef();
            }
        }
        return *this;
    }

    ComPtr& operator=(ComPtr&& other) noexcept
    {
        if (this != &other)
        {
            Reset();
            m_ptr = other.m_ptr;
            other.m_ptr = nullptr;
        }
        return *this;
    }

    void Reset() noexcept
    {
        if (m_ptr)
        {
            m_ptr->Release();
            m_ptr = nullptr;
        }
    }

    T* get() const noexcept { return m_ptr; }
    T* operator->() const noexcept { return m_ptr; }
    explicit operator bool() const noexcept { return m_ptr != nullptr; }

    T** put() noexcept
    {
        Reset();
        return &m_ptr;
    }

    template <typename U>
    ComPtr<U> as() const noexcept
    {
        ComPtr<U> result;
        if (m_ptr)
        {
            m_ptr->QueryInterface(__uuidof(U), reinterpret_cast<void**>(result.put()));
        }
        return result;
    }

private:
    T* m_ptr = nullptr;
};

// Minimal RAII HRGN guard (replaces wil::unique_hrgn)
struct UniqueHrgn
{
    HRGN handle = nullptr;
    explicit UniqueHrgn(HRGN h = nullptr) noexcept : handle(h) {}
    ~UniqueHrgn() noexcept
    {
        if (handle)
        {
            DeleteObject(handle);
        }
    }
    UniqueHrgn(const UniqueHrgn&) = delete;
    UniqueHrgn& operator=(const UniqueHrgn&) = delete;
    explicit operator bool() const noexcept { return handle != nullptr; }
    HRGN get() const noexcept { return handle; }
};

// Lightweight debug-only logger stub (zero runtime bloat in Release)
namespace Logger
{
    template <typename... Args>
    inline void trace(Args&&...) noexcept {}
    template <typename... Args>
    inline void debug(Args&&...) noexcept {}
    template <typename... Args>
    inline void warn(Args&&...) noexcept {}
    template <typename... Args>
    inline void error(Args&&...) noexcept {}
}
