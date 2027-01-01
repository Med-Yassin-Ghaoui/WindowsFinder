#include <iostream>
#include <functional>

// Exercise the same worker, window procedures, codecs and Direct2D target as Preview.
bool formatsCheck(Viewer& v) {
    auto root=v.path.parent_path();
    int failures=0;
    auto wait=[](auto predicate,int timeout=8000) {
        auto start=GetTickCount64();
        do {
            MSG msg{};
            for (int i=0;i<16 && PeekMessageW(&msg,nullptr,0,0,PM_REMOVE);++i) DispatchMessageW(&msg);
            if (predicate()) return true;
            Sleep(10);
        } while (GetTickCount64()-start<ULONGLONG(timeout));
        return false;
    };
    auto paint=[&] {
        auto dc=GetDC(v.window);
        v.paint(dc);
        ReleaseDC(v.window,dc);
        return bool(v.canvas);
    };
    auto key=[&](WPARAM k) { SendMessageW(v.window,WM_KEYDOWN,k,0); };
    auto test=[&](const wchar_t* name,auto expect) {
        auto path=root/name;
        if (!std::filesystem::exists(path)) {
            std::cout<<std::filesystem::path(name).string()<<" SKIPPED (no fixture)"<<std::endl;
            return;
        }
        v.current={{},path.native()};
        v.start();
        bool ok=wait([&]{return v.loaded;}) && paint() && expect();
        std::cout<<std::filesystem::path(name).string()<<(ok?" passed ":" FAILED ")<<v.result.error<<std::endl;
        if (!ok) ++failures;
    };
    if (!wait([&]{return v.loaded;})) return false;
    for (auto ext:{L"jpg",L"png",L"bmp",L"gif",L"tiff",L"webp"}) {
        test((std::wstring(L"01 landscape.")+ext).c_str(),[&] {
            return v.bitmap && v.view.image.w==800 && v.view.image.h==500 && v.details.kind==Kind::image;
        });
    }
    test(L"02 portrait.jpg",[&]{return v.bitmap && v.view.image.h==800 && v.view.image.w==500;});
    test(L"03 alpha.png",[&]{return v.bitmap && v.result.frame.pixels[3]==0;});
    test(L"04 pages.pdf",[&]{
        if (!v.bitmap || v.details.count!=2 || v.details.page) return false;
        auto first=v.result.frame.pixels;
        key(VK_NEXT);
        if (!wait([&]{return v.loaded;}) || !paint() || !v.bitmap || first==v.result.frame.pixels ||
            v.details.page!=1) return false;
        auto fit=v.view.scale;
        SendMessageW(v.window,WM_MOUSEWHEEL,MAKEWPARAM(MK_CONTROL,WHEEL_DELTA),0);
        if (v.view.scale<=fit) return false;
        SendMessageW(v.window,WM_MOUSEWHEEL,MAKEWPARAM(0,WHEEL_DELTA),0);
        return wait([&]{return v.loaded;}) && v.details.page==0 && v.result.frame.pixels==first;
    });
    test(L"05 hello.txt",[&]{
        key(VK_NEXT);
        return v.panels.layout && v.panels.scroll>0 && v.details.text.starts_with(L"Caf\u00e9");
    });
    test(L"06 source.html",[&]{return v.panels.layout && v.details.text.find(L"<script>")!=std::wstring::npos;});
    test(L"07 notes.md",[&]{return v.panels.layout && v.details.text.starts_with(L"\u00c9t\u00e9");});
    test(L"08 unknown.bin",[&]{return v.details.kind==Kind::details && !v.details.description.empty();});
    test(L"09 large.txt",[&]{return v.panels.layout && v.details.truncated && v.details.text.size()==262144;});
    for (auto file:{L"10 corrupt.pdf",L"11 corrupt.png",L"14 corrupt.mp4"})
        test(file,[&]{return wait([&]{return !v.result.error.empty();}) && !v.details.player;});
    test(L"13 folder",[&]{return v.details.kind==Kind::details;});
    for (auto file:{L"15 synthetic.mp4",L"16 synthetic.mov",L"12 silence.wav",L"17 silence.mp3"}) {
        test(file,[&]{
            auto& player=v.details.player;
            if (!wait([&]{return !player || player->duration()>0;}) || !player) return false;
            bool video=v.details.kind==Kind::video;
            if (video) {
                if (player->muted() || !wait([&]{return !player || v.result.frame.size.area();}) ||
                    !player || !paint() || !v.bitmap) return false;
                auto first=v.result.frame.pixels;
                if (!wait([&]{return v.result.frame.pixels!=first;}) || !player) return false;
                key('M');
                if (!player->muted()) return false;
                key('M');
                if (player->muted()) return false;
            } else {
                if (!wait([&]{return !player || !player->paused();}) || !player) return false;
            }
            if (!wait([&]{return !player || player->position()>.1;}) || !player) return false;
            key('K');
            if (!wait([&]{return !player || player->paused();}) || !player) return false;
            player->seek(.6);
            if (!wait([&]{return !player || player->position()>2;}) || !player) return false;
            key('K');
            v.clear();
            if (v.details.player) return false;
            HANDLE handle=CreateFileW((root/file).c_str(),GENERIC_READ,0,nullptr,OPEN_EXISTING,0,nullptr);
            if (handle==INVALID_HANDLE_VALUE) return false;
            CloseHandle(handle);
            return true;
        });
    }
    return failures==0;
}
