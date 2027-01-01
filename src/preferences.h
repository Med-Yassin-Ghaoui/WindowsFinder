#pragma once
#include <windows.h>
#include <string>

namespace settings {
inline constexpr wchar_t key[]=L"Software\\WindowsPreview\\Preferences";
inline constexpr wchar_t run[]=L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
inline constexpr wchar_t entry[]=L"WindowsPreview";
struct Preferences {
    bool control=false;
    bool warm=true;
    bool operator==(const Preferences&) const = default;
};
inline Preferences load(HKEY root=HKEY_CURRENT_USER) {
    DWORD bits{},size=sizeof(bits);
    if (RegGetValueW(root,key,L"Options",RRF_RT_REG_DWORD,nullptr,&bits,&size)!=ERROR_SUCCESS)
        return {};
    return {bool(bits&1),!(bits&2)};
}
inline bool save(Preferences prefs,HKEY root=HKEY_CURRENT_USER) {
    DWORD bits=(prefs.control?1u:0u)|(prefs.warm?0u:2u);
    return RegSetKeyValueW(root,key,L"Options",REG_DWORD,&bits,sizeof(bits))==ERROR_SUCCESS;
}
inline std::wstring command() {
    wchar_t path[32768]{};
    auto length=GetModuleFileNameW(nullptr,path,32768);
    if (!length || length>=32768) return {};
    return std::wstring(L"\"")+path+L"\"";
}
enum class Startup { off, on, unavailable };
inline Startup startup(HKEY root=HKEY_CURRENT_USER) {
    wchar_t value[1024]{};
    DWORD size=sizeof(value);
    auto result=RegGetValueW(root,run,entry,RRF_RT_REG_SZ,nullptr,value,&size);
    if (result==ERROR_FILE_NOT_FOUND || result==ERROR_PATH_NOT_FOUND) return Startup::off;
    auto cmd=command();
    if (result!=ERROR_SUCCESS || cmd.empty() || _wcsicmp(cmd.c_str(),value)) return Startup::unavailable;
    return Startup::on;
}
inline bool setStartup(bool enabled,HKEY root=HKEY_CURRENT_USER) {
    auto state=startup(root);
    if (state==Startup::unavailable) return false;
    if (enabled==(state==Startup::on)) return true;
    if (!enabled) return RegDeleteKeyValueW(root,run,entry)==ERROR_SUCCESS;
    auto cmd=command();
    return !cmd.empty() && cmd.size()<260 &&
           RegSetKeyValueW(root,run,entry,REG_SZ,cmd.c_str(),DWORD((cmd.size()+1)*sizeof(wchar_t)))==ERROR_SUCCESS;
}
// Apply the default once. Removing the Run entry in Settings or outside the
// app must be respected on every subsequent launch.
inline bool initializeStartup(HKEY root=HKEY_CURRENT_USER) {
    DWORD initialized{},size=sizeof(initialized);
    auto result=RegGetValueW(root,key,L"StartupInitialized",RRF_RT_REG_DWORD,
                             nullptr,&initialized,&size);
    if (result==ERROR_SUCCESS) return true;
    if (result!=ERROR_FILE_NOT_FOUND && result!=ERROR_PATH_NOT_FOUND) return false;
    initialized=1;
    if (RegSetKeyValueW(root,key,L"StartupInitialized",REG_DWORD,
                       &initialized,sizeof(initialized))!=ERROR_SUCCESS) return false;
    return startup(root)!=Startup::off || setStartup(true,root);
}
}
