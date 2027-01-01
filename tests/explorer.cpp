
#include "explorer.h"
#include <iostream>
#include <filesystem>
#include <objbase.h>

namespace {
bool isViewer(HWND w) {
    wchar_t cls[80]{};
    return GetClassNameW(w,cls,80) && !wcscmp(cls,L"WindowsPreviewSurface");
}
void key(WORD k,bool up=false) {
    INPUT i{};
    i.type=INPUT_KEYBOARD;
    i.ki.wVk=k;
    i.ki.dwFlags=up?KEYEVENTF_KEYUP:0;
    SendInput(1,&i,sizeof(i));
}
void tap(WORD k) { key(k); key(k,true); }
bool waitFor(HWND viewer,const std::wstring& path) {
    auto name=std::filesystem::path(path).filename().wstring()+L"  ";
    for (int i=0;i<100;++i) {
        if (GetForegroundWindow()!=viewer) return false;
        wchar_t text[1024]{};
        GetWindowTextW(viewer,text,1024);
        if (std::wstring(text).starts_with(name)) return true;
        Sleep(25);
    }
    return false;
}
bool navigate(HWND viewer,explorer::Selection from) {
    const auto next=explorer::neighbor(from,1,{});
    const auto prev=explorer::neighbor(from,-1,{});
    std::wcout<<L"Index "<<from.index<<L" selected only="<<from.selectedOnly
              <<L" prev="<<prev.index<<L" next="<<next.index<<L"\n";
    if (!next.target && !prev.target) return false;
    auto go=[&](WORD vk) {
        if (GetForegroundWindow()!=viewer) return false;
        tap(vk);
        return true;
    };
    auto verify=[&](std::wstring path) {
        if (!waitFor(viewer,path)) return false;
        Sleep(80);
        return waitFor(viewer,path);
    };
    if (!go(VK_F11)) return false;
    Sleep(80);
    if (!go(VK_RIGHT) || !verify(next.target?next.path:from.path)) return false;
    if (next.target && (!go(VK_LEFT) || !verify(from.path))) return false;
    if (!go(VK_LEFT) || !verify(prev.target?prev.path:from.path)) return false;
    if (prev.target && (!go(VK_RIGHT) || !verify(from.path))) return false;
    auto first=next.target?VK_RIGHT:VK_LEFT;
    auto second=next.target?VK_LEFT:VK_RIGHT;
    for (int i=0;i<15;++i) if (!go(WORD(first)) || !go(WORD(second))) return false;
    Sleep(700);
    if (!verify(from.path) || !go(VK_F11)) return false;
    std::cout<<"Arrow and rapid reversal check passed\n";
    return true;
}
bool check(const wchar_t* path,bool navigation) {
    auto t=explorer::focusedList();
    auto s=explorer::selected(t);
    if (!s.target || _wcsicmp(s.path.c_str(),path)) { std::cout<<"Wrong selection\n"; return false; }
    auto same=[&]{return explorer::focusedList()==t && explorer::selected(t).path==s.path;};
    auto resident=FindWindowW(L"WindowsPreviewResident",nullptr);
    if (!resident) return false;
    for(int round=0;round<2;++round) {
        Sleep(300);
        if (!same()) return false;
        std::cout<<"Shortcut state "<<SendMessageW(resident,WM_APP+4,0,0)<<" (expected 7)\n";
        key(VK_SPACE);
        Sleep(400);
        auto viewer=GetForegroundWindow();
        if (isViewer(viewer)) key(VK_SPACE);
        key(VK_SPACE,true);
        Sleep(200);
        for (int attempt=0;attempt<50 && GetForegroundWindow()==t.window;++attempt) Sleep(50);
        viewer=GetForegroundWindow();
        if (!isViewer(viewer)) {
            HWND shown=FindWindowW(L"WindowsPreviewSurface",nullptr);
            std::cout<<"Not in foreground. Viewer exists="<<bool(shown)<<" same Explorer="<<same()<<"\n";
            return false;
        }
        wchar_t title[1024]{};
        GetWindowTextW(viewer,title,1024);
        if (!std::wstring(title).starts_with(std::filesystem::path(path).filename().wstring()+L"  ")) return false;
        std::cout<<"Correct preview and no held-key flicker\n";
        if (navigation && !round && !navigate(viewer,s)) {
            std::cout<<"Navigation failed\n";
            if (GetForegroundWindow()==viewer) tap(VK_SPACE);
            return false;
        }
        if (GetForegroundWindow()!=viewer) return false;
        tap(round?VK_ESCAPE:VK_SPACE);
        Sleep(400);
        if (IsWindow(viewer) || !same()) { std::cout<<"Close or return failed\n"; return false; }
        std::cout<<(round?"Esc":"Space")<<" closed and original tab focused\n";
    }
    return true;
}
}
int wmain(int argc,wchar_t** argv) {
    if ((argc!=2 && argc!=3) || FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 2;
    bool ok=check(argv[1],argc==3 && !wcscmp(argv[2],L"--navigate"));
    CoUninitialize();
    std::cout<<(ok?"Explorer test passed":"Explorer test failed")<<"\n";
    return ok?0:1;
}

