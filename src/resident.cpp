#include "viewer_process.h"
#include "preferences.h"
#include "resource.h"
#include <objbase.h>
#include <shellapi.h>

#include <thread>
#include <mutex>
#include <condition_variable>
#include <utility>

namespace {
constexpr UINT trayEvent=WM_APP+1,refresh=WM_APP+2,confirmed=WM_APP+3,
               readiness=WM_APP+4,releaseKey=WM_APP+5;
constexpr UINT pauseId=101,quitId=102;
constexpr wchar_t className[]=L"WindowsPreviewResident";
HWND window{};
UINT taskbarCreated{};
NOTIFYICONDATAW icon{};
HHOOK shortcut{};
bool paused=false,held=false,ignoreHeld=false,pending=false,registered=false;
explorer::Target list,eligible,pressedIn;
ViewerProcess viewer;
settings::Preferences options;
bool warned=false;
HWND dialog{};

// Shell calls can block. A selection WinEvent can arm the shortcut before
// this fallback resolves a previously selected item in a newly focused tab.
struct Resolver {
    std::mutex lock;
    std::condition_variable changed;
    unsigned revision{},done{};
    bool stopping=false;
    explorer::Target wanted;
    explorer::Target result;
    std::thread thread;
    void request(explorer::Target t) {
        std::lock_guard guard(lock);
        wanted=t;
        ++revision;
        changed.notify_one();
    }
    void run() {
        if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return;
        std::unique_lock guard(lock);
        for (;;) {
            changed.wait(guard,[&]{return stopping || revision!=done;});
            if (stopping) break;
            auto t=wanted;
            auto id=revision;
            guard.unlock();
            auto selection=explorer::selected(t);
            guard.lock();
            if (id!=revision) continue;
            result=selection.target;
            done=id;
            PostMessageW(window,confirmed,id,0);
        }
        guard.unlock();
        CoUninitialize();
    }
    void stop() {
        {
            std::lock_guard guard(lock);
            stopping=true;
            changed.notify_one();
        }
        thread.join();
    }
} resolver;

bool pressed(int key) { return (GetAsyncKeyState(key)&0x8000)!=0; }
void unregisterSpace() {
    if (registered) UnregisterHotKey(window,1);
    registered=false;
}
LRESULT CALLBACK spaceKey(int code,WPARAM message,LPARAM data) {
    if (code==HC_ACTION && reinterpret_cast<KBDLLHOOKSTRUCT*>(data)->vkCode==VK_SPACE) {
        const bool up=message==WM_KEYUP || message==WM_SYSKEYUP;
        if (held) {
            if (!up) return 1;
            // Windows saw the hotkey down, so it must also see the release.
            held=false;
        }
        if (up) {
            ignoreHeld=false;
            PostMessageW(window,releaseKey,0,0);
        } else if (!ignoreHeld && !paused && list && message==WM_KEYDOWN &&
                 !pressed(VK_SHIFT) && pressed(VK_CONTROL)==options.control && !pressed(VK_MENU) &&
                 !pressed(VK_LWIN) && !pressed(VK_RWIN) &&
                 explorer::focusedList(true)==list) {
            pressedIn=list;
            if (registered) held=true;
            else {
                // No confirmed selection yet. Let Explorer receive its normal
                // Space. Also try the preview without consuming that keystroke.
                ignoreHeld=true;
                if (!options.control && !warned) PostMessageW(window,WM_APP+7,0,0);
            }
            // Let Windows dispatch the registered hotkey and grant foreground activation.
        } else {
            ignoreHeld=true;
            unregisterSpace();
        }
    }
    return CallNextHookEx(nullptr,code,message,data);
}
void updateShortcut() {
    bool enable=(!paused && list) || held;
    if (enable && !shortcut) {
        ignoreHeld=pressed(VK_SPACE);
        shortcut=SetWindowsHookExW(WH_KEYBOARD_LL,spaceKey,GetModuleHandleW(nullptr),0);
    } else if (!enable && shortcut) {
        UnhookWindowsHookEx(shortcut);
        shortcut=nullptr;
    }
    if (ignoreHeld && !pressed(VK_SPACE)) ignoreHeld=false;
    if (!enable || ignoreHeld || (!eligible && !held)) unregisterSpace();
    else if (!registered && !held) {
        registered=shortcut && RegisterHotKey(window,1,MOD_NOREPEAT|(options.control?MOD_CONTROL:0),VK_SPACE);
        if (!registered && !warned) {
            warned=true;
            auto balloon=icon;
            balloon.uFlags=NIF_INFO;
            balloon.dwInfoFlags=NIIF_WARNING;
            wcscpy_s(balloon.szInfoTitle,L"Preview shortcut unavailable");
            wcscpy_s(balloon.szInfo,options.control?L"Try Space in Windows Preview settings.":
                                                   L"Try Ctrl + Space in Windows Preview settings.");
            Shell_NotifyIconW(NIM_MODIFY,&balloon);
        }
    }
}
void queueRefresh() {
    if (pending || paused) return;
    pending=PostMessageW(window,refresh,0,0)!=FALSE;
}
void CALLBACK event(HWINEVENTHOOK,DWORD kind,HWND hwnd,LONG,LONG,DWORD,DWORD) {
    if (paused) return;
    if (kind!=EVENT_SYSTEM_FOREGROUND && (!hwnd || GetAncestor(hwnd,GA_ROOT)!=GetForegroundWindow())) return;
    if (kind==EVENT_OBJECT_SHOW || kind==EVENT_OBJECT_HIDE) {
        wchar_t cls[64]{};
        if (!GetClassNameW(hwnd,cls,64) || (wcscmp(cls,L"SHELLDLL_DefView") &&
            wcscmp(cls,L"ShellTabWindowClass"))) return;
    }
    // File-list focus is cheap to identify. Never wait for Shell COM or for
    // the end of a mouse capture to install the input filter.
    auto t=explorer::focusedList(true);
    if (list!=t) {
        list=t;
        eligible={};
        updateShortcut();
    }
    if (!t) {
        if (kind==EVENT_SYSTEM_FOREGROUND || kind==EVENT_OBJECT_FOCUS) SetTimer(window,1,80,nullptr);
        return;
    }
    if ((kind==EVENT_OBJECT_SELECTION || kind==EVENT_OBJECT_SELECTIONADD ||
         kind==EVENT_OBJECT_SELECTIONWITHIN) && (hwnd==t.focus || hwnd==t.view)) {
        eligible=t;
        updateShortcut();
    }
    // A newly visible Shell tab may take longer to appear in IShellWindows.
    SetTimer(window,1,150,nullptr);
    queueRefresh();
}
void toggle() {
    auto t=std::exchange(pressedIn,{});
    if (!paused && t && explorer::focusedList(true)==t) viewer.toggle(window,t);
}

HICON trayIcon() {
    // A lens on a blue tile, sized for the notification area.
    HDC dc=GetDC(nullptr),draw=CreateCompatibleDC(dc);
    HBITMAP color=CreateCompatibleBitmap(dc,32,32),mask=CreateBitmap(32,32,1,1,nullptr);
    auto old=SelectObject(draw,mask);
    PatBlt(draw,0,0,32,32,BLACKNESS);
    SelectObject(draw,color);
    SelectObject(draw,GetStockObject(DC_BRUSH));
    SelectObject(draw,GetStockObject(NULL_PEN));
    SetDCBrushColor(draw,RGB(33,102,176));
    Rectangle(draw,0,0,33,33);
    SetDCBrushColor(draw,RGB(255,255,255));
    Ellipse(draw,2,6,31,27);
    SetDCBrushColor(draw,RGB(15,51,93));
    Ellipse(draw,9,9,24,24);
    SelectObject(draw,old);
    ICONINFO info{TRUE,0,0,mask,color};
    HICON result=CreateIconIndirect(&info);
    DeleteObject(mask); DeleteObject(color); DeleteDC(draw); ReleaseDC(nullptr,dc);
    return result;
}
void notify(DWORD op) {
    wcscpy_s(icon.szTip,paused?L"Windows Preview (paused)":options.control?
              L"Windows Preview - Press Ctrl + Space in Explorer":L"Windows Preview - Press Space in Explorer");
    Shell_NotifyIconW(op,&icon);
}
void saveError(HWND owner) {
    MessageBoxW(owner,L"Could not save this setting. Check your permissions and the installation path.",
                L"Windows Preview",MB_ICONWARNING);
}
bool saveOptions(HWND owner,settings::Preferences next) {
    if (options==next) return true;
    if (!settings::save(next)) { saveError(owner); return false; }
    options=next;
    warned=false;
    unregisterSpace();
    list=eligible=pressedIn={};
    updateShortcut();
    if (!options.warm) viewer.coolDown();
    notify(NIM_MODIFY);
    queueRefresh();
    return true;
}
INT_PTR CALLBACK settingsDialog(HWND hwnd,UINT msg,WPARAM w,LPARAM) {
    if (msg==WM_INITDIALOG) {
        dialog=hwnd;
        auto startup=settings::startup();
        CheckRadioButton(hwnd,ID_SPACE,ID_CTRL_SPACE,options.control?ID_CTRL_SPACE:ID_SPACE);
        CheckDlgButton(hwnd,ID_WARM,options.warm?BST_CHECKED:BST_UNCHECKED);
        CheckDlgButton(hwnd,ID_STARTUP,startup==settings::Startup::on?BST_CHECKED:BST_UNCHECKED);
        if (startup==settings::Startup::unavailable) {
            EnableWindow(GetDlgItem(hwnd,ID_STARTUP),FALSE);
            SetDlgItemTextW(hwnd,ID_START_NOTE,L"The startup entry is unavailable or belongs to another copy.");
        }
        return TRUE;
    }
    if (msg==WM_COMMAND && (LOWORD(w)==IDOK || LOWORD(w)==IDCANCEL)) {
        if (LOWORD(w)==IDOK) {
            bool control=IsDlgButtonChecked(hwnd,ID_CTRL_SPACE)==BST_CHECKED;
            bool warm=IsDlgButtonChecked(hwnd,ID_WARM)==BST_CHECKED;
            if (!saveOptions(hwnd,{control,warm})) return TRUE;
            if (IsWindowEnabled(GetDlgItem(hwnd,ID_STARTUP)) &&
                !settings::setStartup(IsDlgButtonChecked(hwnd,ID_STARTUP)==BST_CHECKED)) {
                saveError(hwnd);
                return TRUE;
            }
        }
        EndDialog(hwnd,LOWORD(w));
        return TRUE;
    }
    if (msg==WM_DESTROY) dialog=nullptr;
    return FALSE;
}
LRESULT CALLBACK dispatch(HWND hwnd,UINT msg,WPARAM w,LPARAM l) {
    if (msg==taskbarCreated && msg) { notify(NIM_ADD); queueRefresh(); return 0; }
    switch (msg) {
    case session::changed: viewer.changed(w,options.warm); return 0;
    case readiness:
        return (registered?1:0) | (eligible?2:0) | (list && list==explorer::focusedList()?4:0)
            | (held?8:0) | (ignoreHeld?16:0) | (paused?32:0);
    case WM_TIMER:
        if (w!=1) { viewer.timer(w); return 0; }
        KillTimer(hwnd,1);
        queueRefresh();
        return 0;
    case refresh: {
        pending=false;
        auto t=paused?explorer::Target{}:explorer::focusedList(true);
        if (list!=t) {
            list=t;
            eligible={};
            updateShortcut();
        }
        resolver.request(t);
        return 0;
    }
    case confirmed: {
        std::lock_guard guard(resolver.lock);
        if (!paused && w==resolver.revision && resolver.done==w) {
            eligible=resolver.result;
            if (eligible!=list || eligible!=explorer::focusedList(true)) eligible={};
            if (eligible) viewer.followSelection();
            updateShortcut();
        }
        return 0;
    }
    case WM_APP+7: toggle(); return 0;
    case WM_HOTKEY: if (w==1) toggle(); return 0;
    case releaseKey: updateShortcut(); return 0;
    case trayEvent:
        if (l==NIN_BALLOONUSERCLICK) PostMessageW(hwnd,WM_COMMAND,ID_SETTINGS,0);
        if (l==WM_RBUTTONUP || l==WM_LBUTTONUP) {
            if (dialog) { SetForegroundWindow(dialog); return 0; }
            HMENU menu=CreatePopupMenu();
            AppendMenuW(menu,MF_STRING,pauseId,paused?L"Resume previews":L"Pause previews");
            HMENU shortcuts=CreatePopupMenu();
            AppendMenuW(shortcuts,MF_STRING,ID_SPACE,L"Space");
            AppendMenuW(shortcuts,MF_STRING,ID_CTRL_SPACE,L"Ctrl + Space");
            CheckMenuRadioItem(shortcuts,ID_SPACE,ID_CTRL_SPACE,options.control?ID_CTRL_SPACE:ID_SPACE,MF_BYCOMMAND);
            AppendMenuW(menu,MF_POPUP,UINT_PTR(shortcuts),L"Preview shortcut");
            auto startup=settings::startup();
            UINT flag=startup==settings::Startup::on?MF_CHECKED:
                      startup==settings::Startup::unavailable?MF_GRAYED:MF_UNCHECKED;
            AppendMenuW(menu,MF_STRING|flag,ID_STARTUP,L"Launch at sign-in");
            AppendMenuW(menu,MF_STRING,ID_SETTINGS,L"Settings...");
            AppendMenuW(menu,MF_SEPARATOR,0,nullptr);
            AppendMenuW(menu,MF_STRING,quitId,L"Quit Windows Preview");
            POINT p{};
            GetCursorPos(&p);
            SetForegroundWindow(hwnd);
            int id=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,hwnd,nullptr);
            DestroyMenu(menu);
            PostMessageW(hwnd,WM_NULL,0,0);
            if (id) PostMessageW(hwnd,WM_COMMAND,id,0);
        }
        return 0;
    case WM_COMMAND:
        if (w==ID_SETTINGS) {
            if (dialog) SetForegroundWindow(dialog);
            else DialogBoxW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(ID_SETTINGS),hwnd,settingsDialog);
        } else if (w==ID_SPACE || w==ID_CTRL_SPACE) {
            saveOptions(hwnd,{w==ID_CTRL_SPACE,options.warm});
        } else if (w==ID_STARTUP) {
            if (!settings::setStartup(settings::startup()!=settings::Startup::on)) saveError(hwnd);
        } else if (w==pauseId) {
            paused=!paused;
            list=eligible=pressedIn={};
            updateShortcut();
            notify(NIM_MODIFY);
            queueRefresh();
        } else if (w==quitId) DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        Shell_NotifyIconW(NIM_DELETE,&icon);
        PostQuitMessage(0);
        return 0;
    default: return DefWindowProcW(hwnd,msg,w,l);
    }
}
}

int WINAPI wWinMain(HINSTANCE app,HINSTANCE,PWSTR command,int) {
    if (!wcscmp(command,L"--remove-startup")) {
        if (settings::startup()==settings::Startup::on && !settings::setStartup(false)) return 1;
        return 0;
    }
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    options=settings::load();
    HANDLE instance=CreateMutexW(nullptr,FALSE,L"Local\\WindowsPreview.Explorer.M2");
    if (!instance || GetLastError()==ERROR_ALREADY_EXISTS) return 0;
    WNDCLASSW cls{};
    cls.hInstance=app; cls.lpfnWndProc=dispatch; cls.lpszClassName=className;
    if (!RegisterClassW(&cls)) return 1;
    window=CreateWindowW(className,L"Windows Preview",WS_POPUP,0,0,0,0,nullptr,nullptr,app,nullptr);
    if (!window) return 1;
    settings::initializeStartup();
    taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    icon.cbSize=sizeof(icon); icon.uID=1; icon.hWnd=window;
    icon.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;
    icon.uCallbackMessage=trayEvent;
    icon.hIcon=trayIcon();
    notify(NIM_ADD);
    resolver.thread=std::thread(&Resolver::run,&resolver);
    auto watch=[](DWORD first,DWORD last) {
        return SetWinEventHook(first,last,nullptr,event,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
    };
    HWINEVENTHOOK hooks[]{
        watch(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND),
        watch(EVENT_OBJECT_SHOW,EVENT_OBJECT_HIDE),
        watch(EVENT_OBJECT_FOCUS,EVENT_OBJECT_SELECTIONWITHIN),
        watch(EVENT_SYSTEM_CAPTUREEND,EVENT_SYSTEM_CAPTUREEND),
        watch(EVENT_SYSTEM_MENUEND,EVENT_SYSTEM_MENUEND)
    };
    queueRefresh();
    MSG msg{};
    while (GetMessageW(&msg,nullptr,0,0)>0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    for (auto hook:hooks) if (hook) UnhookWinEvent(hook);
    if (shortcut) UnhookWindowsHookEx(shortcut);
    viewer.shutdown();
    resolver.stop();
    DestroyIcon(icon.hIcon);
    CloseHandle(instance);
    return 0;
}
