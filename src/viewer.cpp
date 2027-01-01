#include "view.h"
#include "raw_formats.h"
#include "session.h"
#include "surface.h"
#include "loader.h"
#include "panels.h"
#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <thread>
#include <memory>

using Microsoft::WRL::ComPtr;
namespace {
using preview::Kind;

std::filesystem::path choose(HWND owner) {
    wchar_t path[32768]{};
    OPENFILENAMEW pick{};
    pick.lStructSize=sizeof(pick);
    pick.hwndOwner=owner;
    using namespace std::string_literals;
    const auto raw=camera::rawPatterns();
    const auto filters=L"All files (*.*)\0*.*\0Images\0*.jpg;*.jpeg;*.png;*.bmp;*.tiff;*.gif;*.webp;*.heic;"s
                       +raw+L"\0Camera RAW\0"s+raw+L'\0';
    pick.lpstrFilter=filters.c_str();
    pick.lpstrFile=path;
    pick.nMaxFile=32768;
    pick.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_DONTADDTORECENT|OFN_NODEREFERENCELINKS;
    if (!GetOpenFileNameW(&pick)) return {};
    return path;
}
std::wstring wide(const std::string& text) { return {text.begin(),text.end()}; }
std::wstring profileFor(HWND window) {
    MONITORINFOEXW info{};
    info.cbSize=sizeof(info);
    GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&info);
    HDC dc=CreateDCW(info.szDevice,info.szDevice,nullptr,nullptr);
    wchar_t name[1024]{};
    DWORD len=1024;
    if (!dc) return {};
    bool ok=GetICMProfileW(dc,&len,name);
    DeleteDC(dc);
    return ok ? name : L"";
}
struct Viewer : Surface {
    session::Channel* channel{};
    explorer::Target origin;
    enum class Button { none, rotate, minimize, screen, close };
    Button hover=Button::none, pressed=Button::none;
    bool showOnLoad=false,barVisible=false;
    int turns=0;
    std::filesystem::path path;
    Loader loader;
    explorer::Selection current;
    bool prefetch=false;
    std::wstring display;
    HMONITOR monitor{};
    camera::Result result;
    preview::Details details;
    preview::Panels panels;
    bool turningPage=false;
    static constexpr UINT_PTR mediaTimer=2;
    // Explorer must keep keyboard focus so its native arrow navigation,
    // layout and selection rules keep working while the preview is visible.
    void syncStacking() {
        if (!channel || !IsWindowVisible(window)) return;
        HWND active=GetForegroundWindow();
        bool above=active==origin.window && explorer::stillVisible(origin) && !IsIconic(window);
        bool pinned=(GetWindowLongPtrW(window,GWL_EXSTYLE)&WS_EX_TOPMOST)!=0;
        if (above==pinned) return;
        constexpr UINT flags=SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOOWNERZORDER;
        SetWindowPos(window,above?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,flags);
        if (!above && active && active!=window && active!=origin.window &&
            active==GetForegroundWindow() && !(GetWindowLongPtrW(active,GWL_EXSTYLE)&WS_EX_TOPMOST))
            SetWindowPos(window,active,0,0,0,0,flags);
    }
    void silence() {
        KillTimer(window,mediaTimer);
        if (details.player) {
            details.player->stop();
            details.player.reset();
        }
    }
    ULONGLONG videoDeadline{};
    void reveal() {
        if (!showOnLoad) return;
        if (channel && InterlockedCompareExchange(&channel->stop,0,0)) {
            DestroyWindow(window);
            return;
        }
        if (origin) {
            auto now=explorer::selected(origin);
            if (!now.target) { DestroyWindow(window); return; }
            if (now.path!=path.native()) {
                // The click finished while the first item was decoding.
                current=std::move(now);
                start();
                return;
            }
        }
        showOnLoad=false;
        ShowWindow(window,SW_SHOWNORMAL);
        if (origin && GetForegroundWindow()==origin.window) SetForegroundWindow(window);
        UpdateWindow(window);
    }
    void updatePlayer() {
        if (!details.player) return;
        bool first=!result.frame.size.area();
        if (details.player->tick(result.frame,result.error)) {
            auto& frame=result.frame;
            if (first) fitWindow();
            if (bitmap && FAILED(bitmap->CopyFromMemory(nullptr,frame.pixels.data(),4*frame.size.w)))
                bitmap.Reset();
            InvalidateRect(window,nullptr,FALSE);
            if (first) reveal();
        } else if (!result.error.empty() || (first && details.kind==Kind::video &&
                                              GetTickCount64()>=videoDeadline)) {
            if (result.error.empty()) result.error="No video frame available";
            silence();
            bitmap.Reset();
            result.frame={};
            fitWindow();
            InvalidateRect(window,nullptr,FALSE);
            reveal();
        } else if (barVisible || details.kind==Kind::audio) InvalidateRect(window,nullptr,FALSE);
    }
    void turn(int direction) {
        if (!details.book || !details.count) return;
        unsigned page=unsigned(std::clamp(int(details.page)+direction,0,int(details.count)-1));
        if (page==details.page) return;
        details.page=page;
        turningPage=true;
        bitmap.Reset();
        result.frame={};
        result.error.clear();
        loaded=false;
        loader.turnPage(details,page);
        barVisible=true;
        SetTimer(window,1,1600,nullptr);
    }
    bool loaded=false,info=false;
    View view;
    POINT last{};
    float dpi=1;
    ComPtr<ID2D1Factory> graphics;
    ComPtr<IDWriteFactory> fonts;
    ComPtr<IDWriteTextFormat> normal,caption;
    ComPtr<ID2D1HwndRenderTarget> canvas;
    ComPtr<ID2D1SolidColorBrush> ink;
    ComPtr<ID2D1Bitmap> bitmap;

    void clear() {
        silence();
        details={};
        panels={};
        turningPage=false;
        loaded=prefetch=false;
        turns=0;
        hideBar();
        bitmap.Reset();
        result={};
        view.image={};
        SetWindowTextW(window,L"Windows Preview");
        InvalidateRect(window,nullptr,FALSE);
    }
    void start() {
        clear();
        monitor=MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST);
        display=profileFor(window);
        loader.open(window,current,display);
    }
    void step(int delta) {
        if (!current.target || !explorer::stillVisible(current.target)) return;
        clear();
        loader.step(delta,display);
    }
    void checkMonitor() {
        auto next=MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST);
        if (next==monitor || !loaded) return;
        monitor=next;
        auto profile=profileFor(window);
        if (profile!=display) {
            display=profile;
            if (result.source) loader.recolor(result.source,display);
            else if (details.kind==Kind::image) start();
        }
    }
    void release() { bitmap.Reset(); ink.Reset(); canvas.Reset(); }
    void layout() {
        RECT r{};
        GetClientRect(window,&r);
        dpi=GetDpiForWindow(window)/96.f;
        view.resize(std::max(1L,r.right),std::max(1L,r.bottom));
        if (canvas && FAILED(canvas->Resize(D2D1::SizeU(UINT32(view.width),UINT32(view.height)))))
            release();
        normal.Reset(); caption.Reset(); panels.layout.Reset();
    }
    bool setup() {
        auto fmt=[&](float px,ComPtr<IDWriteTextFormat>& f) {
            if (f) return true;
            if (FAILED(fonts->CreateTextFormat(L"Segoe UI",nullptr,DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,px*dpi,L"en-us",&f))) return false;
            f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            return true;
        };
        if (!fmt(15,normal) || !fmt(12,caption)) return false;
        RECT rect{};
        GetClientRect(window,&rect);
        if (!canvas) {
            if (FAILED(graphics->CreateHwndRenderTarget(
                    D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT,D2D1::PixelFormat(),96,96),
                    D2D1::HwndRenderTargetProperties(window,D2D1::SizeU(rect.right,rect.bottom)),&canvas)))
                return false;
        }
        if (!ink && FAILED(canvas->CreateSolidColorBrush(D2D1::ColorF(0xffffff),&ink))) return false;
        if (loaded && !result.frame.pixels.empty() && result.error.empty() && !bitmap) {
            auto& frame=result.frame;
            auto s=frame.size;
            auto props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,details.media()?D2D1_ALPHA_MODE_IGNORE:D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
            if (FAILED(canvas->CreateBitmap(D2D1::SizeU(s.w,s.h),frame.pixels.data(),s.w*4,props,&bitmap)))
                result.error="Unable to display this image";
        }
        return true;
    }
    void fill(D2D1_RECT_F box,unsigned color,float alpha=1) {
        ink->SetColor(D2D1::ColorF(color,alpha));
        canvas->FillRectangle(box,ink.Get());
    }
    void label(const std::wstring& text,D2D1_RECT_F box,unsigned color,bool minor=false,bool center=false) {
        auto f=minor?caption.Get():normal.Get();
        f->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        f->SetParagraphAlignment(center?DWRITE_PARAGRAPH_ALIGNMENT_CENTER:DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        ink->SetColor(D2D1::ColorF(color));
        canvas->DrawText(text.c_str(),UINT32(text.size()),f,box,ink.Get(),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void fitWindow() {
        const auto size=result.frame.size;
        view.image=size;
        if (turns%2) std::swap(view.image.w,view.image.h);
        if (details.kind==Kind::video && result.error.empty()) {
            double aspect=size.area()?double(size.w)/size.h:16./9;
            int width=int(std::clamp(double(size.w),640.*dpi,1280.*dpi));
            place(width,std::max(1,int(width/aspect)));
        } else if (size.area()) place(size.w,size.h);
        else if (details.kind==Kind::audio && result.error.empty()) place(int(460*dpi),int(98*dpi));
        else if (details.kind==Kind::text && result.error.empty()) place(int(820*dpi),int(640*dpi));
        else place(int(500*dpi),int(240*dpi));
        view.fit();
    }
    void rotate(int delta) {
        if (!loaded || !details.photo() || !view.image.area()) return;
        turns=(turns+delta+4)%4;
        std::swap(view.image.w,view.image.h);
        view.fit();
    }
    float buttonWidth() const { return std::min(46*dpi,float(view.width)/4); }
    float barHeight() const { return std::min(34*dpi,buttonWidth()); }
    Button hit(int x,int y) const {
        if (x<0 || x>=view.width || y<0 || y>=barHeight()) return Button::none;
        const float w=buttonWidth();
        if (x>=view.width-w) return Button::close;
        if (x>=view.width-2*w) return Button::screen;
        if (x>=view.width-3*w) return Button::minimize;
        if (x<w && bitmap && details.photo()) return Button::rotate;
        return Button::none;
    }
    void hideBar() {
        KillTimer(window,1);
        barVisible=false;
        hover=Button::none;
    }
    void changeScreen() {
        hideBar();
        toggleScreen();
        view.allowEnlargement=fullscreen;
        view.fit();
    }
    void drawBar() {
        const float w=float(view.width), b=buttonWidth(), h=barHeight();
        const float unit=std::min(dpi,h/27.f), y=h/2;
        fill({0,0,w,h},0x101012,.71f);
        for (Button button:{Button::rotate,Button::minimize,Button::screen,Button::close}) {
            float left=button==Button::rotate ? 0 : w-b*(button==Button::close?1:button==Button::screen?2:3);
            if (hover==button)
                fill({left,0,left+b,h},button==Button::close?0xc42b1c:0xffffff,
                     button==Button::close?1.f:pressed==button?.28f:.16f);
            float x=left+b/2;
            ink->SetColor(D2D1::ColorF(0xffffff));
            auto line=[&](float ax,float ay,float bx,float by) {
                canvas->DrawLine({x+ax*unit,y+ay*unit},{x+bx*unit,y+by*unit},ink.Get(),1.3f*unit);
            };
            if (button==Button::close) {
                line(-5,-5,5,5); line(-5,5,5,-5);
            } else if (button==Button::minimize) {
                line(-5,0,5,0);
            } else if (button==Button::screen) {
                if (fullscreen) {
                    line(-2,-3,-2,-6); line(-2,-6,6,-6);
                    line(6,-6,6,2); line(6,2,3,2);
                }
                float edge=fullscreen?3.f:5.f;
                line(-5,-edge,edge,-edge); line(edge,-edge,edge,5);
                line(edge,5,-5,5); line(-5,5,-5,-edge);
            } else if (bitmap && details.photo()) drawRotate(x,y,unit);
        }
    }
    void drawRotate(float x,float y,float unit) {
        ink->SetColor(D2D1::ColorF(0xffffff));
        auto point=[&](float dx,float dy) { return D2D1::Point2F(x+dx*unit,y+dy*unit); };
        auto previous=point(7,0);
        for (int i=1;i<=40;++i) {
            const float angle=5.50f*i/40;
            auto next=point(7*std::cos(angle),7*std::sin(angle));
            canvas->DrawLine(previous,next,ink.Get(),1.8f*unit);
            previous=next;
        }
        canvas->DrawLine(point(5,-10),point(5,-4.5f),ink.Get(),1.8f*unit);
        canvas->DrawLine(point(5,-5),point(0,-5),ink.Get(),1.8f*unit);
    }
    void drawPhoto() {
        // Rotate in the GPU drawing transform. Keep the decoded camera frame intact.
        // Only the original aspect ratio fits the popup edge to edge.
        const bool edgeToEdge=view.fitting && !fullscreen && turns%2==0 &&
            (details.photo() || std::abs(view.width/view.height-double(view.image.w)/view.image.h)<.002);
        const float x=edgeToEdge?0.f:float(view.x);
        const float y=edgeToEdge?0.f:float(view.y);
        const float w=float(edgeToEdge?view.width:view.image.w*view.scale);
        const float h=float(edgeToEdge?view.height:view.image.h*view.scale);
        const D2D1_MATRIX_3X2_F matrices[]{
            {1,0,0,1,x,y}, {0,1,-1,0,x+w,y},
            {-1,0,0,-1,x+w,y+h}, {0,-1,1,0,x,y+h}
        };
        canvas->SetTransform(matrices[turns]);
        auto dest=turns%2 ? D2D1::RectF(0,0,h,w) : D2D1::RectF(0,0,w,h);
        canvas->DrawBitmap(bitmap.Get(),dest,1,view.scale==1 ?
            D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR : D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        canvas->SetTransform(D2D1::Matrix3x2F::Identity());
    }
    void paint(HDC dc) {
        if (!setup()) { TextOutW(dc,8,8,L"Display unavailable",19); return; }
        canvas->BeginDraw();
        canvas->Clear(D2D1::ColorF(D2D1::ColorF::Black));
        float w=float(view.width),h=float(view.height),d=dpi;
        preview::PanelDraw ui{canvas.Get(),ink.Get(),normal.Get(),caption.Get(),w,h,d};
        if (bitmap) drawPhoto();
        else if (loaded && (!result.error.empty() || details.kind==Kind::details))
            ui.card(path.filename().wstring(),details.description,wide(result.error));
        else if (loaded && details.kind==Kind::text) {
            if (details.text.empty()) ui.card(path.filename().wstring(),details.description,L"Empty text file");
            else panels.drawTextPage(fonts.Get(),canvas.Get(),ink.Get(),details,w,h,d);
            if (details.truncated) ui.badge(L"First 256 KiB only");
        }
        if (details.player && (barVisible || details.kind==Kind::audio || details.player->paused()))
            ui.controls(*details.player);
        if (barVisible && details.book && loaded)
            ui.badge(std::to_wstring(details.page+1)+L" / "+std::to_wstring(details.count));
        if (info && loaded) {
            float right=std::min(w-12*d,650*d), bottom=std::min(h-12*d,300*d);
            fill({12*d,12*d,right,bottom},0x19191c,.97f);
            label(details.kind==Kind::raw?L"Camera diagnostics":L"File information",{28*d,26*d,right,51*d},0xc4e5ff);
            label(wide(result.log),{28*d,57*d,right-12*d,bottom-12*d},0xf2f2f2,true);
        }
        if (barVisible) drawBar();
        if (FAILED(canvas->EndDraw())) { release(); InvalidateRect(window,nullptr,FALSE); }
        else if (bitmap && prefetch) { prefetch=false; loader.afterPaint(); }
    }

    LRESULT message(UINT msg,WPARAM key,LPARAM data) {
        int x=GET_X_LPARAM(data),y=GET_Y_LPARAM(data);
        switch (msg) {
        case session::follow: {
            if (!channel || showOnLoad) return 0;
            auto next=explorer::selected(explorer::focusedList());
            if (!next.target) return 0;
            origin=next.target;
            syncStacking();
            if (next.target==current.target && next.path==current.path) {
                current=std::move(next);
                return 0;
            }
            current=std::move(next);
            start();
            return 0;
        }
        case Loader::ready: {
            Loader::Output out;
            if (!loader.take(key,out)) return 0;
            if (out.monitorUpdate) {
                if (out.result.error.empty()) {
                    bitmap.Reset();
                    result.frame=std::move(out.result.frame);
                    result.log+="Display: "+result.frame.color+"\n";
                } else result.log+="Display profile unavailable\n";
                break;
            }
            result=std::move(out.result);
            details=std::move(out.details);
            current=std::move(out.item);
            path=current.path;
            loaded=true;
            prefetch=bool(current.target) && details.photo();
            auto title=path.filename().wstring()+L"  —  Windows Preview";
            SetWindowTextW(window,title.c_str());
            if (turningPage && result.frame.size.area()) {
                view.image=result.frame.size;
                view.fit();
            } else fitWindow();
            turningPage=false;
            checkMonitor();
            if (details.kind==Kind::audio && showOnLoad) {
                reveal();
                if (!IsWindow(window) || !loaded) return 0;
            }
            if (details.player) {
                videoDeadline=GetTickCount64()+8000;
                details.player->start();
                SetTimer(window,mediaTimer,details.kind==Kind::audio?100:16,nullptr);
            }
            // A video is usable only once the first decoded frame is ready.
            if (!details.player || details.kind!=Kind::video) reveal();
            if (!IsWindow(window)) return 0;
            break;
        }
        case WM_MOVE:
            if (!moving) checkMonitor();
            break;
        case WM_SIZE:
            if (key!=SIZE_MINIMIZED) layout();
            break;
        case WM_DPICHANGED:
            layout();
            if (loaded && !moving) fitWindow();
            break;
        case WM_KEYDOWN:
            if (key==VK_SPACE && (data&(1<<30))) return 0;
            if (key==VK_ESCAPE && fullscreen) { changeScreen(); break; }
            if (key==VK_ESCAPE || key==VK_SPACE) { DestroyWindow(window); return 0; }
            if (key==VK_LEFT || key==VK_RIGHT) step(key==VK_LEFT?-1:1);
            if (details.kind==Kind::text) {
                if (key==VK_UP || key==VK_DOWN) panels.shift((key==VK_UP?-1.f:1.f)*panels.fontSize*1.5f*dpi);
                if (key==VK_PRIOR || key==VK_NEXT) panels.shift((key==VK_PRIOR?-1.f:1.f)*(float(view.height)-90*dpi));
                if (key==VK_HOME) panels.scroll=0;
                if (key==VK_END) panels.scroll=panels.limit;
            }
            if (details.book && (key==VK_NEXT || key==VK_PRIOR)) turn(key==VK_NEXT?1:-1);
            if (details.player && !(data&(1<<30))) {
                if (key=='K') details.player->toggle();
                if (key=='M') details.player->mute();
                if (key=='M' || key=='K') { barVisible=true; SetTimer(window,1,1600,nullptr); }
            }
            if (!details.media() && (key=='0' || key=='F')) view.fit();
            if (!details.media() && key=='1') view.zoom(1,view.width/2,view.height/2);
            if (!(data&(1<<30))) {
                if (key=='R') rotate((GetKeyState(VK_SHIFT)&0x8000)?-1:1);
                if (key=='I') { info=!info; hideBar(); }
                if (key==VK_F11) changeScreen();
                if (key=='O' && loaded && (GetKeyState(VK_CONTROL)&0x8000)) {
                    auto next=choose(window);
                    if (!next.empty()) { current={{},next.native()}; start(); }
                }
            }
            break;
        case WM_MOUSEWHEEL: {
            POINT p{x,y};
            ScreenToClient(window,&p);
            int delta=GET_WHEEL_DELTA_WPARAM(key);
            if (details.book && !(GET_KEYSTATE_WPARAM(key)&MK_CONTROL)) turn(delta>0?-1:1);
            else if (details.kind==Kind::text) {
                if (GET_KEYSTATE_WPARAM(key)&MK_CONTROL) panels.zoom(delta>0?1.f:-1.f);
                else panels.shift(-float(delta)/120*panels.fontSize*4.5f*dpi);
            } else if (details.media()) return 0;
            else if (p.y<view.height) view.zoom(view.scale*std::pow(1.2,GET_WHEEL_DELTA_WPARAM(key)/120.),p.x,p.y);
            break;
        }
        case WM_LBUTTONDBLCLK:
            if (details.player && y>=barHeight()) { changeScreen(); break; }
            if (!barVisible || y>=barHeight()) {
                if (view.scale==1) view.fit();
                else view.zoom(1,x,y);
                break;
            }
            if (hit(x,y)==Button::none) { changeScreen(); break; }
            // Windows sends a double-click instead of the second button-down.
            [[fallthrough]];
        case WM_LBUTTONDOWN:
            if (details.player && y>=view.height-44*dpi &&
                (barVisible || details.kind==Kind::audio || details.player->paused())) {
                if (x<72*dpi) details.player->toggle();
                else if (x>=view.width-70*dpi) details.player->mute();
                else if (x<=view.width-176*dpi) {
                    panels.seeking=true;
                    SetCapture(window);
                    panels.seek(*details.player,float(x),float(view.width),dpi);
                }
                barVisible=true;
                SetTimer(window,1,1600,nullptr);
                break;
            }
            if (barVisible && hit(x,y)!=Button::none) {
                pressed=hover=hit(x,y);
                KillTimer(window,1);
                SetCapture(window);
                break;
            }
            if (!fullscreen && ((barVisible && y<barHeight()) || !view.canPan() || details.media()
                || (key&MK_SHIFT) || !bitmap)) beginMove(x,y);
            else { last={x,y}; SetCapture(window); }
            hideBar();
            break;
        case WM_MOUSEMOVE:
            if (panels.seeking && details.player) {
                panels.seek(*details.player,float(x),float(view.width),dpi);
                break;
            }
            if (GetCapture()!=window || pressed!=Button::none) {
                auto button=hit(x,y);
                if (pressed==Button::none) {
                    TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};
                    TrackMouseEvent(&track);
                    SetTimer(window,1,1600,nullptr);
                }
                if (barVisible && hover==button) return 0;
                barVisible=true;
                hover=button;
            } else if (moving) {
                move(x,y);
                return 0;
            } else {
                view.x+=x-last.x; view.y+=y-last.y;
                last={x,y}; view.clamp();
            }
            break;
        case WM_TIMER:
            if (key==mediaTimer) { updatePlayer(); return 0; }
            [[fallthrough]];
        case WM_MOUSELEAVE:
            if (pressed==Button::none && !panels.seeking) hideBar();
            break;
        case WM_LBUTTONUP: {
            if (GetCapture()!=window) return 0;
            Button clicked=pressed;
            ReleaseCapture();
            if (clicked==Button::none || hit(x,y)!=clicked) return 0;
            if (clicked==Button::close) { DestroyWindow(window); return 0; }
            if (clicked==Button::minimize) ShowWindow(window,SW_MINIMIZE);
            if (clicked==Button::screen) changeScreen();
            if (clicked==Button::rotate) {
                rotate(1);
                barVisible=true;
                hover=clicked;
                SetTimer(window,1,1600,nullptr);
            }
            break;
        }
        case WM_CAPTURECHANGED:
            panels.seeking=false;
            if (moving) checkMonitor();
            moving=false;
            pressed=Button::none;
            hideBar();
            break;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            auto dc=BeginPaint(window,&ps);
            paint(dc); EndPaint(window,&ps); return 0;
        }
        case WM_DESTROY:
            if (channel) channel->publish(session::closing);
            silence();
            details.book.reset();
            if (origin && GetForegroundWindow()==window && explorer::stillVisible(origin))
                SetForegroundWindow(origin.window);
            PostQuitMessage(0);
            return 0;
        default: return DefWindowProcW(window,msg,key,data);
        }
        InvalidateRect(window,nullptr,FALSE);
        return 0;
    }
};
// Out-of-context WinEvents run on the registering UI thread. Only one
// preview is live on this thread, including across warm reopenings.
thread_local Viewer* activeViewer{};
void CALLBACK foregroundChanged(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD) {
    if (activeViewer && IsWindow(activeViewer->window)) activeViewer->syncStacking();
}
LRESULT CALLBACK dispatch(HWND window,UINT msg,WPARAM key,LPARAM data) {
    auto v=reinterpret_cast<Viewer*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if (msg==WM_NCCREATE) {
        v=static_cast<Viewer*>(reinterpret_cast<CREATESTRUCTW*>(data)->lpCreateParams);
        v->window=window;
        SetWindowLongPtrW(window,GWLP_USERDATA,LONG_PTR(v));
    }
    return v ? v->message(msg,key,data) : DefWindowProcW(window,msg,key,data);
}
// Keep only graphics factories across openings. Never cache a window, user
// pixels, file handles or the old loader in the idle process.
struct Graphics {
    ComPtr<ID2D1Factory> drawing;
    ComPtr<IDWriteFactory> writing;
    bool prepare(Viewer& v) {
        if (!drawing && FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,drawing.GetAddressOf())))
            return false;
        if (!writing && FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown**>(writing.GetAddressOf())))) return false;
        v.graphics=drawing;
        v.fonts=writing;
        return true;
    }
};
int run(HINSTANCE app,int show,bool (*test)(Viewer&)=nullptr,session::Channel* channel=nullptr,
        Graphics* shared=nullptr) {
    Viewer v;
    v.channel=channel;
    if (channel) {
        v.origin=channel->origin;
        if (!v.origin) return 0;
        // Explorer can report selection just after mouse-up or tab activation.
        // Retry only an empty result, never a different focus or tab.
        for (DWORD delay:{0u,10u,20u,40u,80u}) {
            if (delay) Sleep(delay);
            if (explorer::focusedList(true)!=v.origin || InterlockedCompareExchange(&channel->stop,0,0)) return 0;
            v.current=explorer::selected(v.origin);
            if (v.current.target) break;
        }
        if (!v.current.target) return 0;
        v.path=v.current.path;
    } else {
        int argc{};
        auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
        if (args && argc>1) v.path=args[1];
        LocalFree(args);
        if (v.path.empty()) v.path=choose(nullptr);
        if (v.path.empty()) return 0;
        v.current={{},v.path.native()};
    }
    Graphics local;
    if (!(shared?shared:&local)->prepare(v)) return 1;
    WNDCLASSW cls{};
    cls.hInstance=app; cls.lpfnWndProc=dispatch; cls.style=CS_DBLCLKS;
    cls.lpszClassName=L"WindowsPreviewSurface"; cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);
    if (!RegisterClassW(&cls) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return 1;
    RECT area{};
    SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
    if (v.origin) {
        MONITORINFO screen{};
        screen.cbSize=sizeof(screen);
        if (GetMonitorInfoW(MonitorFromWindow(v.origin.window,MONITOR_DEFAULTTONEAREST),&screen))
            area=screen.rcWork;
    }
    int dx=(area.right-area.left)/16,dy=(area.bottom-area.top)/16;
    HWND window=CreateWindowW(cls.lpszClassName,L"Windows Preview",WS_POPUP|WS_SYSMENU|WS_MINIMIZEBOX,
        area.left+dx,area.top+dy,14*dx,14*dy,nullptr,nullptr,app,&v);
    if (!window) return 1;
    if (channel) channel->publish(session::showing);
    v.layout();
    v.start();
    // Prepare the drawing target while the worker decodes the first item.
    v.setup();
    if (test) {
        bool ok=test(v);
        if (IsWindow(window)) DestroyWindow(window);
        return ok?0:1;
    }
    HWINEVENTHOOK foreground{};
    if (channel) {
        activeViewer=&v;
        foreground=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,
                                    nullptr,foregroundChanged,0,0,WINEVENT_OUTOFCONTEXT);
    }
    v.showOnLoad=show!=SW_HIDE;
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    activeViewer=nullptr;
    if (foreground) UnhookWinEvent(foreground);
    return 0;
}
// Call only after all viewer objects are destroyed, workers are joined, and
// COM is uninitialized. On the affected Intel driver the last thread can
// spin in igd10um64xe during DLL_PROCESS_DETACH following Windows.Data.Pdf.
// The viewer is read-only. Skip DLL detach for this combination only. The
// resident (including preferences and startup management) never uses this.
int finishViewer(int status) {
    if (GetModuleHandleW(L"Windows.Data.Pdf.dll") && GetModuleHandleW(L"igd10um64xe.dll"))
        TerminateProcess(GetCurrentProcess(),UINT(status));
    return status;
}
}
#ifdef VIEWER_TEST
#include "../tests/render.inl"
#else
int WINAPI wWinMain(HINSTANCE app,HINSTANCE,PWSTR,int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 1;
    int argc{},status=1;
    auto args=CommandLineToArgvW(GetCommandLineW(),&argc);
    if (args && argc==4 && !wcscmp(args[1],L"--session")) {
        HANDLE mapping=HANDLE(wcstoull(args[2],nullptr,10));
        HANDLE wake=HANDLE(wcstoull(args[3],nullptr,10));
        auto channel=static_cast<session::Channel*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(session::Channel)));
        if (channel) {
            Graphics shared;
            while (!InterlockedCompareExchange(&channel->stop,0,0)) {
                status=run(app,show,nullptr,channel,&shared);
                if (status || InterlockedCompareExchange(&channel->stop,0,0)) break;
                // The old window, worker, file handles and decoded pixels are gone.
                channel->publish(session::ready);
                DWORD result=WaitForSingleObject(wake,session::keepAliveMs);
                if (result==WAIT_TIMEOUT && InterlockedCompareExchange(&channel->phase,
                    session::exiting,session::ready)==session::opening)
                    result=WaitForSingleObject(wake,1000); // a request won the timeout race
                if (result!=WAIT_OBJECT_0) break;
            }
            channel->publish(session::exiting);
            UnmapViewOfFile(channel);
        }
        CloseHandle(mapping);
        CloseHandle(wake);
    } else status=run(app,show);
    LocalFree(args);
    CoFreeUnusedLibrariesEx(0,0);
    CoUninitialize();
    return finishViewer(status);
}
#endif

