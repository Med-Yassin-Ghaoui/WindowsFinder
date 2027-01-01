#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>

// A chrome-free host. Content supplies its preferred size in physical pixels.
struct Surface {
    HWND window{};
    bool moving=false;
    POINT anchor{};
    bool fullscreen=false;
    RECT restoreBounds{};

    void setBounds(RECT r) {
        SetWindowPos(window,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,
                     SWP_NOACTIVATE|SWP_NOZORDER);
    }
    void toggleScreen() {
        if (fullscreen) {
            fullscreen=false;
            setBounds(restoreBounds);
        } else {
            MONITORINFO screen{};
            screen.cbSize=sizeof(screen);
            if (!GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&screen)) return;
            GetWindowRect(window,&restoreBounds);
            fullscreen=true;
            setBounds(screen.rcMonitor);
        }
    }

    static SIZE fitToWorkArea(int width,int height,RECT area) {
        const double ratio=std::min({1.,.90*(area.right-area.left)/width,
                                        .90*(area.bottom-area.top)/height});
        return {std::max(1L,std::lround(width*ratio)),std::max(1L,std::lround(height*ratio))};
    }
    void place(int width,int height) {
        MONITORINFO screen{};
        screen.cbSize=sizeof(screen);
        GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&screen);
        RECT work=screen.rcWork, current{};
        if (fullscreen) current=restoreBounds;
        else GetWindowRect(window,&current);
        SIZE size=fitToWorkArea(width,height,work);
        LONG x=std::clamp((current.left+current.right-size.cx)/2,work.left,work.right-size.cx);
        LONG y=std::clamp((current.top+current.bottom-size.cy)/2,work.top,work.bottom-size.cy);
        RECT target{x,y,x+size.cx,y+size.cy};
        if (fullscreen) restoreBounds=target;
        else setBounds(target);
    }
    void beginMove(int x,int y) {
        anchor={x,y};
        moving=true;
        SetCapture(window);
    }
    void move(int x,int y) {
        POINT p{x,y};
        ClientToScreen(window,&p);
        SetWindowPos(window,nullptr,p.x-anchor.x,p.y-anchor.y,0,0,
                     SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
    }
};
