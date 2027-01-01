#pragma once
#include "content.h"
#include "player.h"
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

namespace preview {
struct Panels {
    Microsoft::WRL::ComPtr<IDWriteTextLayout> layout;
    float scroll{},limit{},fontSize=16;
    bool seeking=false;
    void shift(float dy) { scroll=std::clamp(scroll+dy,0.f,limit); }
    void zoom(float delta) {
        fontSize=std::clamp(fontSize+delta,10.f,40.f);
        layout.Reset();
    }
    void drawTextPage(IDWriteFactory* fonts,ID2D1RenderTarget* canvas,ID2D1SolidColorBrush* ink,
                      const Details& info,float width,float height,float dpi);
    void seek(Player& player,float x,float width,float dpi);
};
struct PanelDraw {
    ID2D1RenderTarget* canvas;
    ID2D1SolidColorBrush* ink;
    IDWriteTextFormat* text;
    IDWriteTextFormat* caption;
    float width,height,dpi;
    void label(const std::wstring& value,D2D1_RECT_F bounds,bool minor=false);
    void card(const std::wstring& filename,const std::wstring& description,const std::wstring& error);
    void controls(const Player& player);
    void badge(const std::wstring& value);
};
}
