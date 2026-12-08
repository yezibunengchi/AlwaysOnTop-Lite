#pragma once

#include "pch.h"
#include <d2d1.h>
#include <d2d1helper.h>

// Extracted directly from Microsoft PowerToys AlwaysOnTop/FrameDrawer.h
class FrameDrawer
{
public:
    static std::unique_ptr<FrameDrawer> Create(HWND window);

    explicit FrameDrawer(HWND window);
    FrameDrawer(FrameDrawer&& other) = default;

    bool Init();

    void Show();
    void Hide();
    void SetBorderRect(RECT windowRect, COLORREF rgb, float alpha, int thickness, float radius);

private:
    bool CreateRenderTargets(const RECT& clientRect);

    struct DrawableRect
    {
        std::optional<D2D1_RECT_F> rect;
        std::optional<D2D1_ROUNDED_RECT> roundedRect;
        D2D1_COLOR_F borderColor{};
        int thickness = 0;
    };

    static ID2D1Factory* GetD2DFactory();
    static D2D1_COLOR_F ConvertColor(COLORREF color, float alpha);
    static D2D1_ROUNDED_RECT ConvertRect(RECT rect, int thickness, float radius);
    static D2D1_RECT_F ConvertRect(RECT rect, int thickness);
    static ComPtr<ID2D1Geometry> CreateBorderGeometry(const DrawableRect& drawableRect);
    void Render();

    HWND m_window = nullptr;
    size_t m_renderTargetSizeHash = 0;
    ComPtr<ID2D1HwndRenderTarget> m_renderTarget;
    ComPtr<ID2D1SolidColorBrush> m_borderBrush;
    DrawableRect m_sceneRect = {};
};
