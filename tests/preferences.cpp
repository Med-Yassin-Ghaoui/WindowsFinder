#include "preferences.h"
#include <iostream>

bool check(HKEY root) {
    using namespace settings;
    for (auto subkey:{key,run}) {
        HKEY created{};
        if (RegCreateKeyExW(root,subkey,0,nullptr,REG_OPTION_VOLATILE,
                KEY_ALL_ACCESS,nullptr,&created,nullptr)!=ERROR_SUCCESS) return false;
        RegCloseKey(created);
    }
    if (load(root)!=Preferences{} || startup(root)!=Startup::off) return false;
    for (bool ctrl:{true,false}) for (bool warm:{true,false}) {
        Preferences expected{ctrl,warm};
        if (!save(expected,root) || load(root)!=expected) return false;
    }
    if (startup(root)!=Startup::off || !initializeStartup(root) ||
        startup(root)!=Startup::on || !setStartup(true,root)) return false;
    wchar_t value[260]{};
    DWORD size=sizeof(value);
    if (RegGetValueW(root,run,entry,RRF_RT_REG_SZ,nullptr,value,&size)!=ERROR_SUCCESS ||
        command()!=value || value[0]!=L'"' || command().back()!=L'"') return false;
    if (!setStartup(false,root) || startup(root)!=Startup::off || !setStartup(false,root)) return false;
    if (!initializeStartup(root) || startup(root)!=Startup::off) return false;
    constexpr wchar_t foreign[]=L"\"C:\\another installation\\WindowsPreview.exe\"";
    if (RegSetKeyValueW(root,run,entry,REG_SZ,foreign,sizeof(foreign))!=ERROR_SUCCESS) return false;
    if (startup(root)!=Startup::unavailable || setStartup(false,root) || setStartup(true,root)) return false;
    size=sizeof(value);
    return RegGetValueW(root,run,entry,RRF_RT_REG_SZ,nullptr,value,&size)==ERROR_SUCCESS && !wcscmp(value,foreign);
}
int wmain() {
    // Volatile test root only. Never touch the real Windows Run key.
    auto path=L"Software\\WindowsPreviewTests-"+std::to_wstring(GetCurrentProcessId());
    HKEY scratch{};
    DWORD disposition{};
    if (RegCreateKeyExW(HKEY_CURRENT_USER,path.c_str(),0,nullptr,REG_OPTION_VOLATILE,
            KEY_ALL_ACCESS,nullptr,&scratch,&disposition)!=ERROR_SUCCESS ||
        disposition!=REG_CREATED_NEW_KEY) return 2;
    bool passed=check(scratch);
    RegCloseKey(scratch);
    if (RegDeleteTreeW(HKEY_CURRENT_USER,path.c_str())!=ERROR_SUCCESS) return 3;
    std::cout<<(passed?"Preferences passed":"Preferences failed")<<"\n";
    return passed?0:1;
}
