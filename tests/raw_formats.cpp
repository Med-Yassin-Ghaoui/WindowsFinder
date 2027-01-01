#include "content.h"
#include "raw_formats.h"
#include <windows.h>
#include <objbase.h>
#include <iostream>
#include <set>

#define CHECK(e) do { if (!(e)) { std::cerr << #e << " failed at " << __LINE__ << '\n'; return 1; } } while (false)

int wmain(int argc,wchar_t** argv) {
    using preview::Kind;
    std::set<std::wstring> unique;
    const auto patterns=camera::rawPatterns()+L";";
    for (auto ext:camera::rawExtensions) {
        CHECK(unique.insert(ext).second);
        CHECK(patterns.find(std::wstring(L"*")+ext+L";")!=std::wstring::npos);
        CHECK(preview::classify(std::wstring(L"photos/001")+ext)==Kind::raw);
    }
    for (auto file:{L"shot.ARW", L"shot.Cr2", L"shot.CR3", L"shot.NEF", L"shot.NrW",
                    L"shot.DNG", L"shot.RAF", L"shot.ORF", L"shot.RW2", L"shot.PEF",
                    L"shot.3FR", L"shot.IIQ", L"shot.SRW", L"shot.SR2", L"shot.RWL"})
        CHECK(preview::classify(file)==Kind::raw);
    for (auto file:{L"shot", L"shot.cr", L"shot.NEF.exe", L"shot.cr2.lnk", L"shot.DNG.bak"})
        CHECK(preview::classify(file)==Kind::details);
    CHECK(preview::classify(L"shot.NEF.JPG")==Kind::image);
    CHECK(preview::classify(L"shot.RAW.txt")==Kind::text);
    CHECK(preview::classify(L"shot.tif")==Kind::image);
    CHECK(preview::classify(L"shot.mov")==Kind::video);
    std::cout<<unique.size()<<" RAW extensions matched in dispatch and picker\n";

    // Optional real camera inputs exercise the production route, not just Inspect.
    CHECK(SUCCEEDED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)));
    for (int i=1;i<argc;++i) {
        const std::filesystem::path path=argv[i];
        preview::Details info;
        auto skipped=preview::read(path,L"",{},info,1);
        CHECK(!skipped.source && skipped.frame.pixels.empty() && skipped.error.empty());
        CHECK(skipped.log.find("prefetch skipped")!=std::string::npos);
        auto result=preview::read(path,L"",{},info);
        CHECK(info.kind==Kind::raw && info.photo() && !info.media());
        if (!result.error.empty()) std::cerr<<result.log;
        CHECK(result.error.empty() && result.source);
        CHECK(camera::header(result.source->jpeg).area()==result.frame.size.area());
        CHECK(result.frame.pixels.size()==4*result.frame.size.area());
        std::cout<<i<<" "<<path.extension().string()<<" "<<result.frame.size.w<<"x"<<result.frame.size.h<<"\n";
    }
    CoUninitialize();
    return 0;
}
