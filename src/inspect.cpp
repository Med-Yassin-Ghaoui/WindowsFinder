#include "camera.h"
#include <windows.h>
#include <objbase.h>
#include <iostream>

int wmain(int argc,wchar_t** argv) {
    if (argc<2) { std::cerr<<"Usage: Inspect.exe shot.ARW shot.CR3 shot.NEF [...]\n"; return 2; }
    if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return 2;
    int status=0;
    for (int i=1;i<argc;++i) {
        auto result=camera::load(argv[i]);
        std::cout<<"input="<<i<<"\n"<<result.log;
        if (!result.error.empty()) status=1;
    }
    CoUninitialize();
    return status;
}
