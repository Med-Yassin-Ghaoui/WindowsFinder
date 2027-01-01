#include <iostream>
#include "formats.inl"
#include "benchmark.inl"

// Run the production renderer with a supplied real camera file.
bool renderCheck(Viewer& v) {
    MSG msg{};
    while (!v.loaded && GetMessageW(&msg,nullptr,0,0)>0) DispatchMessageW(&msg);
    std::cout<<v.result.log;
    if (!v.loaded || !v.result.error.empty()) return false;
    auto paint=[&] {
        HDC dc=GetDC(v.window);
        v.paint(dc);
        ReleaseDC(v.window,dc);
        return v.bitmap!=nullptr;
    };
    RECT initial{};
    GetWindowRect(v.window,&initial);
    auto fitted=[&] {
        RECT outer{},client{};
        GetWindowRect(v.window,&outer);
        GetClientRect(v.window,&client);
        auto size=v.view.image;
        std::cout<<"window="<<client.right<<"x"<<client.bottom<<" turns="<<v.turns<<"\n";
        double gapX=client.right-v.view.scale*size.w, gapY=client.bottom-v.view.scale*size.h;
        bool centered=std::abs(gapX-2*v.view.x)<=1.01 && std::abs(gapY-2*v.view.y)<=1.01;
        if (v.turns%2 && size.w!=size.h) {
            if (size.w<size.h ? gapX<=1 : gapY<=1) return false;
        } else if (gapX>1.5 || gapY>1.5) return false;
        return EqualRect(&outer,&initial) && centered && v.view.fitting && !(GetWindowLongW(v.window,GWL_STYLE)&WS_CAPTION) &&
            outer.right-outer.left==client.right && outer.bottom-outer.top==client.bottom &&
            client.right==v.view.width && client.bottom==v.view.height &&
            gapX>=-.01 && gapY>=-.01;
    };
    if (!paint() || !fitted()) return false;
    auto pixels=v.result.frame.pixels.data();
    auto texture=v.bitmap.Get();
    SendMessageW(v.window,WM_KEYDOWN,'1',0);
    if (!paint() || v.view.scale!=1 || v.view.fitting || texture!=v.bitmap.Get()) return false;
    auto size=v.bitmap->GetSize();
    auto native=v.bitmap->GetPixelSize();
    float x,y;
    v.canvas->GetDpi(&x,&y);
    if (x!=96 || y!=96 || size.width!=native.width || size.height!=native.height ||
        native.width!=v.view.image.w || native.height!=v.view.image.h) return false;
    SendMessageW(v.window,WM_KEYDOWN,'I',0);
    if (!paint() || !v.info) return false;
    SendMessageW(v.window,WM_KEYDOWN,'I',0);
    for (int i=1;i<=4;++i) {
        SendMessageW(v.window,WM_KEYDOWN,'R',0);
        if (!paint() || v.turns!=i%4 || !fitted() ||
            v.view.image.w!=(i%2 ? native.height : native.width)) return false;
    }
    auto click=[&](float center, Viewer::Button expected) {
        int bx=int(center),by=int(v.barHeight()/2);
        LPARAM point=MAKELPARAM(bx,by);
        SendMessageW(v.window,WM_MOUSEMOVE,0,point);
        if (!paint() || !v.barVisible || v.hover!=expected) return false;
        SendMessageW(v.window,WM_LBUTTONDOWN,MK_LBUTTON,point);
        SendMessageW(v.window,WM_LBUTTONUP,0,point);
        return true;
    };
    SendMessageW(v.window,WM_MOUSEMOVE,0,MAKELPARAM(100,180));
    if (!paint() || !v.barVisible || !fitted()) return false;
    SendMessageW(v.window,WM_TIMER,1,0);
    if (v.barVisible) return false;
    RECT before{},after{};
    GetWindowRect(v.window,&before);
    if (!click(float(v.view.width)-1.5f*v.buttonWidth(),Viewer::Button::screen)) return false;
    MONITORINFO monitor{};
    monitor.cbSize=sizeof(monitor);
    GetMonitorInfoW(MonitorFromWindow(v.window,MONITOR_DEFAULTTONEAREST),&monitor);
    GetWindowRect(v.window,&after);
    if (!paint() || !v.fullscreen || !EqualRect(&after,&monitor.rcMonitor) ||
        v.view.scale*v.view.image.w>v.view.width+.01 ||
        v.view.scale*v.view.image.h>v.view.height+.01) return false;
    if (!click(float(v.view.width)-1.5f*v.buttonWidth(),Viewer::Button::screen)) return false;
    GetWindowRect(v.window,&after);
    if (!paint() || v.fullscreen || !EqualRect(&before,&after) || !fitted()) return false;
    if (!click(.5f*v.buttonWidth(),Viewer::Button::rotate)) return false;
    if (v.turns!=1 || !v.barVisible || !paint() || !fitted()) return false;
    LPARAM samePoint=MAKELPARAM(int(.5f*v.buttonWidth()),int(v.barHeight()/2));
    SendMessageW(v.window,WM_LBUTTONDBLCLK,MK_LBUTTON,samePoint);
    SendMessageW(v.window,WM_LBUTTONUP,0,samePoint);
    if (v.turns!=2 || !v.barVisible || !paint() || !fitted()) return false;
    POINT p{50,80};
    ClientToScreen(v.window,&p);
    SendMessageW(v.window,WM_MOUSEWHEEL,MAKEWPARAM(0,-WHEEL_DELTA),MAKELPARAM(p.x,p.y));
    GetWindowRect(v.window,&after);
    if (!paint() || !EqualRect(&before,&after) || v.view.x<=0 || v.view.y<=0 ||
        v.view.scale>=v.view.fitScale() || v.view.canPan()) return false;
    SendMessageW(v.window,WM_KEYDOWN,'1',0);
    if (!paint() || v.view.scale!=1) return false;
    SendMessageW(v.window,WM_KEYDOWN,'0',0);
    if (!paint() || !v.view.fitting || pixels!=v.result.frame.pixels.data()) return false;
    auto original=v.result.source;
    if (!original) return false;
    // Request sRGB from the monitor-managed view without reopening the RAW file.
    v.loader.recolor(original,L"");
    for (int i=0;i<200 && v.result.log.find("Display: ")==std::string::npos;++i) {
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) DispatchMessageW(&msg);
        Sleep(10);
    }
    if (v.result.log.find("Display: ")==std::string::npos || v.result.source!=original ||
        !paint() || v.turns!=2) return false;
    std::cout<<"Same JPEG retained on display conversion\n";
    if (!click(float(v.view.width)-2.5f*v.buttonWidth(),Viewer::Button::minimize) ||
        !IsIconic(v.window)) return false;
    ShowWindow(v.window,SW_SHOWNOACTIVATE);
    if (IsIconic(v.window) || !paint()) return false;
    return click(float(v.view.width)-.5f*v.buttonWidth(),Viewer::Button::close) && !IsWindow(v.window);
}

int wmain(int argc,wchar_t** argv) {
    bool formats=argc==3 && !wcscmp(argv[2],L"--formats");
    bool stress=argc==3 && !wcscmp(argv[2],L"--stress");
    int trials=argc==4 && !wcscmp(argv[2],L"--bench")?_wtoi(argv[3]):0;
    if (argc!=2 && !formats && !stress && (trials<1 || trials>501)) return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 2;
    int rc=stress || trials?bench::exercise(stress?1:trials,stress):
        run(GetModuleHandleW(nullptr),SW_HIDE,formats?formatsCheck:renderCheck);
    std::cerr<<"Viewer closed\n";
    CoFreeUnusedLibrariesEx(0,0);
    CoUninitialize();
    std::cout<<(rc?"Render check failed":"Render check passed")<<std::endl;
    return finishViewer(rc);
}
