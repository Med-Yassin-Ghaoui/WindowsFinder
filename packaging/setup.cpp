#include <windows.h>
#include <msi.h>
#include <shlobj.h>
#include <string>

namespace {
constexpr wchar_t title[]=L"Windows Preview Setup";
constexpr wchar_t product[]=L"{E8878506-FB26-4C5E-88E8-73233603CC68}";

UINT install(HINSTANCE app,bool quiet) {
    auto resource=FindResourceW(app,MAKEINTRESOURCEW(101),RT_RCDATA);
    if (!resource) return ERROR_RESOURCE_DATA_NOT_FOUND;
    auto data=LockResource(LoadResource(app,resource));
    DWORD size=SizeofResource(app,resource);
    if (!data || !size) return ERROR_INVALID_DATA;
    wchar_t temp[MAX_PATH+1]{},id[40]{};
    DWORD n=GetTempPathW(MAX_PATH,temp);
    GUID guid{};
    if (!n || n>=MAX_PATH || FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid,id,40))
        return ERROR_DIRECTORY;
    std::wstring dir=std::wstring(temp)+id;
    if (!CreateDirectoryW(dir.c_str(),nullptr)) return GetLastError();
    auto path=dir+L"\\WindowsPreview.msi";
    HANDLE file=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    UINT result=GetLastError();
    if (file!=INVALID_HANDLE_VALUE) {
        DWORD written{};
        bool ok=WriteFile(file,data,size,&written,nullptr) && written==size;
        CloseHandle(file);
        result=ERROR_WRITE_FAULT;
        if (ok) {
            MsiSetInternalUI(quiet?INSTALLUILEVEL_NONE:INSTALLUILEVEL_BASIC,nullptr);
            result=MsiInstallProductW(path.c_str(),L"REBOOT=ReallySuppress");
        }
        DeleteFileW(path.c_str());
    }
    RemoveDirectoryW(dir.c_str());
    return result;
}
}

int WINAPI wWinMain(HINSTANCE app,HINSTANCE,PWSTR args,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    bool quiet=!wcscmp(args,L"/quiet");
    if (MsiQueryProductStateW(product)==INSTALLSTATE_DEFAULT ||
        MsiQueryProductStateW(L"{C344AF9F-1160-4261-9828-13E4E8A599F2}")==INSTALLSTATE_DEFAULT) {
        if (!quiet) MessageBoxW(nullptr,L"Windows Preview is already installed. Open it from Start.\n\n"
            L"To replace a test build, quit from the tray and uninstall it in Settings first.",title,MB_ICONINFORMATION);
        return ERROR_PRODUCT_VERSION;
    }
    if (!quiet && MessageBoxW(nullptr,L"Install Windows Preview 0.6.0 for your Windows account?\n\n"
        L"Press Space in File Explorer to preview a file. Launch at sign-in is enabled on first use. You can disable it from the tray.",
        title,MB_OKCANCEL|MB_ICONINFORMATION)!=IDOK) return ERROR_INSTALL_USEREXIT;
    auto result=install(app,quiet);
    if (quiet || result==ERROR_INSTALL_USEREXIT) return result;
    if (result==ERROR_SUCCESS_REBOOT_REQUIRED) {
        MessageBoxW(nullptr,L"Installed. Restart Windows, then open Windows Preview from Start.",title,MB_ICONINFORMATION);
    } else if (result) {
        auto message=L"Installation failed (Windows error "+std::to_wstring(result)+L").";
        MessageBoxW(nullptr,message.c_str(),title,MB_ICONERROR);
    } else if (MessageBoxW(nullptr,L"Installed. Open Windows Preview now?\n\n"
        L"Select a local file in Explorer and press Space. Use the blue eye in the tray for settings or to quit.",
        title,MB_YESNO|MB_ICONINFORMATION)==IDYES) {
        PWSTR local{};
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&local))) {
            auto exe=std::wstring(local)+L"\\Programs\\Windows Preview\\WindowsPreview.exe";
            CoTaskMemFree(local);
            STARTUPINFOW startup{sizeof(STARTUPINFOW)};
            PROCESS_INFORMATION process{};
            if (CreateProcessW(exe.c_str(),nullptr,nullptr,nullptr,FALSE,0,nullptr,nullptr,&startup,&process)) {
                CloseHandle(process.hThread);
                CloseHandle(process.hProcess);
                return 0;
            }
        }
        MessageBoxW(nullptr,L"Open Windows Preview from the Start menu.",title,MB_ICONWARNING);
    }
    return result;
}
