#include <psapi.h>
#include <iomanip>
#include <algorithm>

namespace bench {
long long ticks() {
    LARGE_INTEGER result{};
    QueryPerformanceCounter(&result);
    return result.QuadPart;
}
double ms(long long t) {
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    return 1000.*double(t)/double(frequency.QuadPart);
}
bool present(Viewer& v) {
    auto deadline=GetTickCount64()+10000;
    while (GetTickCount64()<deadline) {
        MSG msg{};
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if (msg.message==WM_QUIT) return false;
            DispatchMessageW(&msg);
        }
        if (v.loaded && v.details.kind==Kind::video && v.details.player && !v.result.frame.size.area()) {
            MsgWaitForMultipleObjects(0,nullptr,FALSE,20,QS_ALLINPUT);
            continue;
        }
        if (v.loaded) {
            if (!v.result.error.empty()) {
                std::cerr<<v.result.error<<"\n";
                return false;
            }
            HDC dc=GetDC(v.window);
            v.paint(dc);
            ReleaseDC(v.window,dc);
            return v.canvas && (v.details.kind==Kind::text ? bool(v.panels.layout):bool(v.bitmap));
        }
        MsgWaitForMultipleObjects(0,nullptr,FALSE,50,QS_ALLINPUT);
    }
    return false;
}
long long began{};
bool measure(Viewer& v) {
    if (!present(v)) return false;
    auto end=ticks();
    auto beforeClose=ticks();
    SendMessageW(v.window,WM_KEYDOWN,VK_SPACE,0);
    auto closed=ticks();
    if (IsWindow(v.window) || v.details.player || v.details.book) return false;
    std::cout<<"draw "<<end<<" "<<ms(end-began)<<" "<<ms(closed-beforeClose)<<std::endl;
    return true;
}
void snapshot(int count) {
    PROCESS_MEMORY_COUNTERS_EX info{};
    DWORD handles{};
    GetProcessHandleCount(GetCurrentProcess(),&handles);
    GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),sizeof(info));
    std::cout<<"after "<<count<<" handles "<<handles<<" privateMiB "<<info.PrivateUsage/1048576.<<std::endl;
}
bool stress(Viewer& v) {
    auto root=v.path.parent_path();
    std::vector<std::filesystem::path> files;
    for (auto& p:std::filesystem::directory_iterator(root))
        if (p.is_regular_file()) files.push_back(p.path());
    std::sort(files.begin(),files.end());
    if (files.size()!=500 || !present(v)) return false;
    int i=0;
    for (auto& path:files) {
        v.current={{},path.native()};
        v.start();
        if (++i%5!=0) { Sleep(2); continue; }
        if (!present(v) || v.path!=path) return false;
        // Drain late completions before asserting the last file still owns the result.
        Sleep(8);
        if (!present(v) || v.path!=path || v.details.kind!=preview::classify(path)) return false;
        v.clear();
        HANDLE h=CreateFileW(path.c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
        if (h==INVALID_HANDLE_VALUE) return false;
        CloseHandle(h);
        if (i%100==0) snapshot(i);
    }
    return true;
}
int exercise(int trials,bool mixed) {
    Graphics shared;
    int rc=0;
    for (int i=0;i<trials && !rc;++i) {
        began=ticks();
        rc=run(GetModuleHandleW(nullptr),SW_HIDE,mixed?stress:measure,nullptr,&shared);
        MSG quit{};
        while (PeekMessageW(&quit,nullptr,WM_QUIT,WM_QUIT,PM_REMOVE)) {}
    }
    return rc;
}
}
