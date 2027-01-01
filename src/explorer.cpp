#include "explorer.h"
#include <objbase.h>
#include <exdisp.h>
#include <shlobj.h>
#include <shlguid.h>
#include <wrl/client.h>
#include <cwchar>

namespace explorer {
using Microsoft::WRL::ComPtr;
namespace {
bool hasClass(HWND hwnd,const wchar_t* name) {
    wchar_t cls[64]{};
    return GetClassNameW(hwnd,cls,64) && !wcscmp(cls,name);
}
bool localItem(const std::wstring& path) {
    if (path.size()<4 || path[1]!=L':' || path[2]!=L'\\') return false;
    auto type=GetDriveTypeW(path.substr(0,3).c_str());
    if (type!=DRIVE_FIXED && type!=DRIVE_REMOVABLE) return false;
    DWORD attr=GetFileAttributesW(path.c_str());
    return attr!=INVALID_FILE_ATTRIBUTES &&
        !(attr & (FILE_ATTRIBUTE_OFFLINE|FILE_ATTRIBUTE_REPARSE_POINT|
                  FILE_ATTRIBUTE_RECALL_ON_OPEN|FILE_ATTRIBUTE_RECALL_ON_DATA_ACCESS));
}
}
Target focusedList(bool allowListCapture) {
    HWND top=GetForegroundWindow();
    if (!top || !hasClass(top,L"CabinetWClass")) return {};
    GUITHREADINFO ui{};
    ui.cbSize=sizeof(ui);
    if (!GetGUIThreadInfo(0,&ui) || ui.hwndActive!=top ||
        (ui.hwndCapture && (!allowListCapture || ui.hwndCapture!=ui.hwndFocus)) || ui.hwndMenuOwner ||
        (ui.flags & (GUI_INMENUMODE|GUI_INMOVESIZE|GUI_POPUPMENUMODE|GUI_SYSTEMMENUMODE))) return {};
    HWND focus=ui.hwndFocus;
    if (!focus || (!hasClass(focus,L"DirectUIHWND") && !hasClass(focus,L"SysListView32"))) return {};
    HWND parent=GetAncestor(focus,GA_PARENT);
    if (!parent || !hasClass(parent,L"SHELLDLL_DefView") ||
        !IsWindowVisible(focus) || GetAncestor(parent,GA_ROOT)!=top) return {};
    return {top,parent,focus};
}
bool stillVisible(Target t) {
    return t && IsWindowVisible(t.view) && GetAncestor(t.view,GA_ROOT)==t.window &&
           hasClass(t.window,L"CabinetWClass") && hasClass(t.view,L"SHELLDLL_DefView");
}
static ComPtr<IFolderView2> folderFor(Target target) {
    if (!stillVisible(target)) return {};
    ComPtr<IShellWindows> windows;
    if (FAILED(CoCreateInstance(CLSID_ShellWindows,nullptr,CLSCTX_ALL,IID_PPV_ARGS(&windows)))) return {};
    long count=0;
    if (FAILED(windows->get_Count(&count))) return {};
    for (long i=0;i<count;++i) {
        VARIANT index{};
        index.vt=VT_I4;
        index.lVal=i;
        ComPtr<IDispatch> dispatch;
        ComPtr<IWebBrowserApp> app;
        SHANDLE_PTR host{};
        if (FAILED(windows->Item(index,&dispatch)) || !dispatch || FAILED(dispatch.As(&app)) ||
            FAILED(app->get_HWND(&host)) || HWND(host)!=target.window) continue;
        // Multiple tabs share the same top-level HWND. Match the actual shell view.
        ComPtr<IServiceProvider> services;
        ComPtr<IShellBrowser> browser;
        ComPtr<IShellView> view;
        HWND hwnd{};
        if (FAILED(dispatch.As(&services)) ||
            FAILED(services->QueryService(SID_STopLevelBrowser,IID_PPV_ARGS(&browser))) ||
            FAILED(browser->QueryActiveShellView(&view)) || !view ||
            FAILED(view->GetWindow(&hwnd)) || hwnd!=target.view) continue;
        ComPtr<IFolderView2> folder;
        if (SUCCEEDED(view.As(&folder))) return folder;
    }
    return {};
}
static std::wstring itemPath(IFolderView2* folder,int index) {
    ComPtr<IShellItem> item;
    PWSTR value=nullptr;
    if (FAILED(folder->GetItem(index,IID_PPV_ARGS(&item))) || !item ||
        FAILED(item->GetDisplayName(SIGDN_FILESYSPATH,&value)) || !value) return {};
    std::wstring path(value);
    CoTaskMemFree(value);
    return path;
}
Selection selected(Target target) {
    if (!target || focusedList()!=target) return {};
    auto folder=folderFor(target);
    int first=-1,count=0;
    if (!folder || folder->GetSelectedItem(-1,&first)!=S_OK || first<0 ||
        FAILED(folder->ItemCount(SVGIO_SELECTION,&count)) || count<=0) return {};
    auto path=itemPath(folder.Get(),first);
    if (!localItem(path) || focusedList()!=target) return {};
    return {target,std::move(path),first,count>1};
}
Selection neighbor(const Selection& from,int direction,std::stop_token stop) {
    auto folder=folderFor(from.target);
    int count=0;
    if (!folder || FAILED(folder->ItemCount(SVGIO_ALLVIEW,&count)) ||
        itemPath(folder.Get(),from.index)!=from.path) return {};
    for (int i=from.index+direction;i>=0 && i<count && !stop.stop_requested();i+=direction) {
        if (from.selectedOnly) {
            PITEMID_CHILD child=nullptr;
            if (FAILED(folder->Item(i,&child)) || !child) continue;
            DWORD state=0;
            auto hr=folder->GetSelectionState(child,&state);
            CoTaskMemFree(child);
            if (FAILED(hr) || !(state & SVSI_SELECT)) continue;
        }
        auto path=itemPath(folder.Get(),i);
        if (localItem(path) && stillVisible(from.target))
            return {from.target,std::move(path),i,from.selectedOnly};
    }
    return {};
}
}
