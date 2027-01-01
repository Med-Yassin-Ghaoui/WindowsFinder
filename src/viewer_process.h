#pragma once
#include "session.h"
#include <filesystem>
#include <vector>

// Owned by the tray's message thread. No hooks or polling while idle.
class ViewerProcess {
    HANDLE child{},mapping{},wake{};
    DWORD pid{};
    session::Channel* channel{};
    HWND owner{};
    explorer::Target queued{};
    static constexpr UINT_PTR cleanupTimer=2,closeTimer=3;
    struct Retired { HANDLE process; ULONGLONG deadline; };
    std::vector<Retired> retired;

    static BOOL CALLBACK closeWindow(HWND hwnd,LPARAM expected) {
        DWORD actual{};
        GetWindowThreadProcessId(hwnd,&actual);
        wchar_t cls[64]{};
        if (actual==DWORD(expected) && GetClassNameW(hwnd,cls,64) &&
            !wcscmp(cls,L"WindowsPreviewSurface")) {
            PostMessageW(hwnd,WM_CLOSE,0,0);
            return FALSE;
        }
        return TRUE;
    }
    void reap(bool quitting=false) {
        for (auto it=retired.begin();it!=retired.end();) {
            auto now=GetTickCount64();
            auto left=now<it->deadline?DWORD(it->deadline-now):0;
            if (WaitForSingleObject(it->process,quitting?left:0)==WAIT_TIMEOUT) {
                if (left && !quitting) { ++it; continue; }
                // A PDF decoder can hang during DLL teardown. Only ever bound
                // the lifetime of our own retired, read-only child process.
                TerminateProcess(it->process,ERROR_TIMEOUT);
                WaitForSingleObject(it->process,500);
            }
            CloseHandle(it->process);
            it=retired.erase(it);
        }
        if (retired.empty()) KillTimer(owner,cleanupTimer);
        else SetTimer(owner,cleanupTimer,250,nullptr);
    }
    void retire() {
        KillTimer(owner,closeTimer);
        if (child) {
            InterlockedExchange(&channel->stop,1);
            SetEvent(wake);
            if (WaitForSingleObject(child,0)==WAIT_TIMEOUT) EnumWindows(closeWindow,pid);
            retired.push_back({child,GetTickCount64()+2500});
            child=nullptr;
            pid=0;
            reap();
        }
        if (channel) UnmapViewOfFile(channel);
        if (mapping) CloseHandle(mapping);
        if (wake) CloseHandle(wake);
        channel=nullptr;
        mapping=wake=nullptr;
    }
    bool launch(explorer::Target origin) {
        SECURITY_ATTRIBUTES attributes{sizeof(attributes),nullptr,TRUE};
        mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,&attributes,PAGE_READWRITE,0,sizeof(session::Channel),nullptr);
        wake=CreateEventW(&attributes,FALSE,FALSE,nullptr);
        if (!mapping || !wake) return false;
        channel=static_cast<session::Channel*>(MapViewOfFile(mapping,FILE_MAP_WRITE,0,0,sizeof(session::Channel)));
        if (!channel) return false;
        *channel={owner,origin,session::opening,0};
        wchar_t module[32768]{};
        if (!GetModuleFileNameW(nullptr,module,32768)) return false;
        auto exe=std::filesystem::path(module).parent_path()/L"Preview.exe";
        auto command=L"\""+exe.wstring()+L"\" --session "+std::to_wstring(UINT_PTR(mapping))+
                     L" "+std::to_wstring(UINT_PTR(wake));
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb=sizeof(startup);
        SIZE_T bytes{};
        InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
        std::vector<BYTE> buffer(bytes);
        startup.lpAttributeList=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(buffer.data());
        if (!InitializeProcThreadAttributeList(startup.lpAttributeList,1,0,&bytes)) return false;
        HANDLE allowed[]{mapping,wake};
        PROCESS_INFORMATION process{};
        bool ok=UpdateProcThreadAttribute(startup.lpAttributeList,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                allowed,sizeof(allowed),nullptr,nullptr) &&
            CreateProcessW(exe.c_str(),command.data(),nullptr,nullptr,TRUE,EXTENDED_STARTUPINFO_PRESENT,
                           nullptr,exe.parent_path().c_str(),&startup.StartupInfo,&process);
        DeleteProcThreadAttributeList(startup.lpAttributeList);
        if (!ok) return false;
        CloseHandle(process.hThread);
        child=process.hProcess;
        pid=process.dwProcessId;
        AllowSetForegroundWindow(pid);
        return true;
    }
    void open(explorer::Target origin) {
        if (!origin || explorer::focusedList(true)!=origin) return;
        if (child && WaitForSingleObject(child,0)==WAIT_TIMEOUT &&
            InterlockedCompareExchange(&channel->phase,session::opening,session::ready)==session::ready) {
            channel->origin=origin;
            AllowSetForegroundWindow(pid);
            if (SetEvent(wake)) return;
        }
        retire();
        if (!launch(origin)) {
            retire();
            MessageBoxW(owner,L"Could not start Preview.exe. Check the installation.",L"Windows Preview",MB_ICONERROR);
        }
    }
public:
    void followSelection() {
        if (!child || WaitForSingleObject(child,0)!=WAIT_TIMEOUT || channel->state()!=session::showing) return;
        EnumWindows([](HWND hwnd,LPARAM expected)->BOOL {
            DWORD actual{};
            GetWindowThreadProcessId(hwnd,&actual);
            wchar_t cls[64]{};
            if (actual==DWORD(expected) && GetClassNameW(hwnd,cls,64) &&
                !wcscmp(cls,L"WindowsPreviewSurface")) {
                PostMessageW(hwnd,session::follow,0,0);
                return FALSE;
            }
            return TRUE;
        },pid);
    }
    void toggle(HWND hwnd,explorer::Target origin) {
        owner=hwnd;
        if (child && WaitForSingleObject(child,0)==WAIT_TIMEOUT) {
            switch (channel->state()) {
            case session::opening: retire(); return;
            case session::showing: EnumWindows(closeWindow,pid); return;
            case session::closing: queued=queued?explorer::Target{}:origin; return;
            default: break;
            }
        }
        open(origin);
    }
    void changed(WPARAM from,bool keepWarm) {
        if (!child || from!=pid) return;
        auto state=channel->state();
        if (state==session::closing) {
            SetTimer(owner,closeTimer,2500,nullptr);
            return;
        }
        KillTimer(owner,closeTimer);
        if (state==session::exiting || (state==session::ready && !keepWarm)) retire();
        if (queued && (state==session::ready || state==session::exiting)) {
            auto next=queued;
            queued={};
            open(next);
        }
    }
    void coolDown() {
        if (child && channel->state()==session::ready) retire();
    }
    void timer(UINT_PTR id) {
        if (id==cleanupTimer) reap();
        if (id==closeTimer && child && channel->state()==session::closing) {
            auto next=queued;
            queued={};
            retire();
            open(next);
        }
    }
    void shutdown() {
        if (!owner) return;
        retire();
        reap(true);
    }
};
