#include "panels.h"
#include <cmath>

namespace preview {
using Microsoft::WRL::ComPtr;
void Panels::drawTextPage(IDWriteFactory* fonts,ID2D1RenderTarget* canvas,ID2D1SolidColorBrush* ink,
                          const Details& info,float width,float height,float dpi) {
    const float margin=28*dpi, top=43*dpi,bottom=height-(info.truncated?48:20)*dpi;
    if (!layout) {
        ComPtr<IDWriteTextFormat> fmt;
        if (FAILED(fonts->CreateTextFormat(L"Consolas",nullptr,DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,fontSize*dpi,L"en-us",&fmt))) return;
        fmt->SetIncrementalTabStop(fontSize*2.2f*dpi);
        fmt->SetWordWrapping(DWRITE_WORD_WRAPPING_CHARACTER);
        fmt->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,fontSize*1.5f*dpi,fontSize*1.08f*dpi);
        if (FAILED(fonts->CreateTextLayout(info.text.data(),UINT32(info.text.size()),fmt.Get(),
            std::max(1.f,width-2*margin),16777216.f,&layout))) return;
        DWRITE_TEXT_METRICS metrics{};
        layout->GetMetrics(&metrics);
        limit=std::max(0.f,metrics.height-(bottom-top));
        shift(0);
    }
    canvas->Clear(D2D1::ColorF(0x18191c));
    canvas->PushAxisAlignedClip({0,top,width,bottom},D2D1_ANTIALIAS_MODE_ALIASED);
    ink->SetColor(D2D1::ColorF(0xe6e8eb));
    canvas->DrawTextLayout({margin,top-scroll},layout.Get(),ink);
    canvas->PopAxisAlignedClip();
    if (limit>0) {
        float track=bottom-top;
        float length=std::max(22*dpi,track*track/(track+limit));
        float y=top+scroll/limit*(track-length);
        ink->SetColor(D2D1::ColorF(0x787a80));
        canvas->FillRoundedRectangle(D2D1::RoundedRect({width-9*dpi,y,width-5*dpi,y+length},2*dpi,2*dpi),ink);
    }
}
void PanelDraw::label(const std::wstring& value,D2D1_RECT_F bounds,bool minor) {
    auto f=minor?caption:text;
    f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    ink->SetColor(D2D1::ColorF(minor?0xc6c8ce:0xf6f6f8));
    canvas->DrawText(value.c_str(),UINT32(value.size()),f,bounds,ink,D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void PanelDraw::card(const std::wstring& filename,const std::wstring& description,const std::wstring& error) {
    const float x=width/2,y=height/2-35*dpi;
    canvas->Clear(D2D1::ColorF(0x191a1d));
    ink->SetColor(D2D1::ColorF(0xc4d9ea));
    auto line=[&](float ax,float ay,float bx,float by) {
        canvas->DrawLine({x+dpi*ax,y+dpi*ay},{x+dpi*bx,y+dpi*by},ink,1.6f*dpi);
    };
    line(-15,-20,5,-20); line(5,-20,15,-10); line(15,-10,15,20);
    line(15,20,-15,20); line(-15,20,-15,-20); line(5,-20,5,-10); line(5,-10,15,-10);
    line(-8,0,8,0); line(-8,7,4,7);
    auto title=filename.size()>48?filename.substr(0,28)+L"…"+filename.substr(filename.size()-16):filename;
    label(title,{10,y+28*dpi,width-10,y+55*dpi});
    label(description,{10,y+55*dpi,width-10,y+79*dpi},true);
    if (!error.empty()) label(error,{10,y+82*dpi,width-10,y+108*dpi},true);
}
void PanelDraw::badge(const std::wstring& value) {
    auto half=(13.f+float(value.size())*3.8f)*dpi;
    auto box=D2D1::RectF(width/2-half,height-39*dpi,width/2+half,height-11*dpi);
    ink->SetColor(D2D1::ColorF(0x141518,.9f));
    canvas->FillRoundedRectangle(D2D1::RoundedRect(box,14*dpi,14*dpi),ink);
    label(value,box,true);
}
static std::wstring clockText(double secs) {
    const int n=int(std::clamp(secs,0.,3599999.));
    return std::to_wstring(n/60)+(n%60<10?L":0":L":")+std::to_wstring(n%60);
}
void Panels::seek(Player& player,float x,float width,float dpi) {
    player.seek((x-72*dpi)/std::max(1.f,width-248*dpi));
}
void PanelDraw::controls(const Player& player) {
    float y=height-22*dpi,left=72*dpi,right=width-176*dpi;
    ink->SetColor(D2D1::ColorF(0x101012,.86f));
    canvas->FillRectangle({0,y-22*dpi,width,height},ink);
    ink->SetColor(D2D1::ColorF(0xf6f6f8));
    auto stroke=[&](float x,float a,float b,float c,float d,float weight=1.7f) {
        canvas->DrawLine({x+a*dpi,y+b*dpi},{x+c*dpi,y+d*dpi},ink,weight*dpi);
    };
    float x=left/2;
    if (player.paused()) {
        for (int i=0;i<13;++i) {
            float dx=float(i)-5,dy=(13-i)*.6f;
            stroke(x,dx,-dy,dx,dy,1.2f);
        }
    } else {
        stroke(x,-3,-7,-3,7,3);
        stroke(x,3,-7,3,7,3);
    }
    x=width-35*dpi;
    canvas->FillRectangle({x-10*dpi,y-3*dpi,x-6*dpi,y+3*dpi},ink);
    for (int i=0;i<6;++i) {
        float dy=3.f+i*.85f;
        stroke(x,float(i)-6,-dy,float(i)-6,dy,1.3f);
    }
    if (player.muted()) {
        stroke(x,3,-3,10,3); stroke(x,3,3,10,-3);
    } else {
        stroke(x,3,-4,5,0); stroke(x,5,0,3,4);
        stroke(x,7,-7,10,0); stroke(x,10,0,7,7);
    }
    double t=player.position(),duration=player.duration();
    label(clockText(t)+L" / "+clockText(duration),{right+4*dpi,y-22*dpi,width-70*dpi,height},true);
    if (right<=left) return;
    float end=left+float(duration>0?std::clamp(t/duration,0.,1.):0)*(right-left);
    ink->SetColor(D2D1::ColorF(0x63656a));
    canvas->DrawLine({left,y},{right,y},ink,3*dpi);
    ink->SetColor(D2D1::ColorF(0xc4e5ff));
    canvas->DrawLine({left,y},{end,y},ink,3*dpi);
    canvas->FillEllipse(D2D1::Ellipse({end,y},4*dpi,4*dpi),ink);
}
}
