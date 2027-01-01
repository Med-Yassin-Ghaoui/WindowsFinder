#include "loader.h"
#include "player.h"
#include <objbase.h>
#include <roapi.h>
#include <array>
#include <future>
#include <utility>

namespace {
// Explorer's Shell interfaces need an STA on this Windows build. The PDF
// renderer uses blocking WinRT operations that require the loader's MTA.
explorer::Selection adjacent(const explorer::Selection& item,int direction,std::stop_token stop) {
    if (stop.stop_requested()) return {};
    auto task=std::async(std::launch::async,[&] {
        explorer::Selection result;
        if (SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) {
            result=explorer::neighbor(item,direction,stop);
            CoUninitialize();
        }
        return result;
    });
    return task.get();
}
struct Identity {
    DWORD volume{},indexHigh{},indexLow{},sizeHigh{},sizeLow{},timeHigh{},timeLow{};
    bool operator==(const Identity&) const = default;
};
Identity identity(const std::wstring& path) {
    HANDLE h=CreateFileW(path.c_str(),FILE_READ_ATTRIBUTES,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                         nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if (h==INVALID_HANDLE_VALUE) return {};
    BY_HANDLE_FILE_INFORMATION i{};
    bool ok=GetFileInformationByHandle(h,&i);
    CloseHandle(h);
    if (!ok) return {};
    return {i.dwVolumeSerialNumber,i.nFileIndexHigh,i.nFileIndexLow,i.nFileSizeHigh,
            i.nFileSizeLow,i.ftLastWriteTime.dwHighDateTime,i.ftLastWriteTime.dwLowDateTime};
}
struct Entry {
    std::wstring path,profile;
    Identity stamp;
    camera::Result data;
    preview::Details details;
    bool matches(const std::wstring& name,const std::wstring& display) const {
        return path==name && profile==display && stamp!=Identity{} && stamp==identity(name);
    }
};
struct Cache {
    static constexpr size_t budget=64*1024*1024;
    std::array<Entry,2> slots;
    static size_t bytes(const camera::Result& result) {
        return result.frame.pixels.capacity()+(result.source?result.source->jpeg.capacity():0);
    }
    camera::Result get(const std::wstring& path,const std::wstring& profile,std::stop_token stop,preview::Details& info) {
        for (auto& slot:slots) if (slot.matches(path,profile)) {
            auto hit=std::exchange(slot,{});
            hit.data.log+="prefetched\n";
            info=std::move(hit.details);
            return std::move(hit.data);
        }
        return preview::read(path,profile,stop,info);
    }
    void prepare(const explorer::Selection& current,const std::wstring& profile,std::stop_token stop) {
        for (int i=0;i<2 && !stop.stop_requested();++i) {
            MEMORYSTATUSEX state{};
            state.dwLength=sizeof(state);
            if (!GlobalMemoryStatusEx(&state) || state.dwMemoryLoad>=90) { slots={}; return; }
            auto next=adjacent(current,i?1:-1,stop);
            auto& slot=slots[i];
            if (stop.stop_requested()) return;
            if (!next.target) { slot={}; continue; }
            auto kind=preview::classify(next.path);
            if (kind!=preview::Kind::raw && kind!=preview::Kind::image) { slot={}; continue; }
            if (slot.matches(next.path,profile)) continue;
            slot={};
            auto stamp=identity(next.path);
            if (stamp==Identity{}) continue;
            preview::Details info;
            const size_t available=budget-bytes(slots[1-i].data);
            auto data=preview::read(next.path,profile,stop,info,available);
            if (stop.stop_requested()) return;
            if (info.photo() && data.error.empty() && data.frame.size.area() &&
                bytes(data)<=available && stamp==identity(next.path))
                slot={std::move(next.path),profile,stamp,std::move(data),std::move(info)};
        }
    }
};
}

Loader::~Loader() {
    {
        std::lock_guard guard(lock);
        closing=true;
        cancel.request_stop();
        changed.notify_one();
    }
    if (worker.joinable()) worker.join();
}
void Loader::request(std::wstring profile) {
    cancel.request_stop();
    cancel=std::stop_source{};
    display=std::move(profile);
    ++requested;
    warm=false;
    changed.notify_one();
}
void Loader::open(HWND hwnd,explorer::Selection item,std::wstring profile) {
    std::lock_guard guard(lock);
    if (!worker.joinable()) {
        window=hwnd;
        worker=std::thread(&Loader::run,this);
    }
    reset=true;
    pagination={};
    retained.reset();
    initial=std::move(item);
    steps.clear();
    request(std::move(profile));
}
void Loader::step(int delta,std::wstring profile) {
    std::lock_guard guard(lock);
    retained.reset();
    pagination={};
    steps.push_back(delta);
    request(std::move(profile));
}
void Loader::turnPage(const preview::Details& pdf,unsigned page) {
    std::lock_guard guard(lock);
    pagination=pdf;
    pagination.page=page;
    request(display);
}
void Loader::recolor(std::shared_ptr<camera::Source> source,std::wstring profile) {
    std::lock_guard guard(lock);
    retained=std::move(source);
    request(std::move(profile));
}
void Loader::afterPaint() {
    std::lock_guard guard(lock);
    warm=true;
    changed.notify_one();
}
bool Loader::take(size_t id,Output& out) {
    std::lock_guard guard(lock);
    if (id!=requested || id!=output.id) return false;
    out=std::exchange(output,{});
    return true;
}
void Loader::run() {
    bool com=SUCCEEDED(RoInitialize(RO_INIT_MULTITHREADED));
    explorer::Selection current;
    Cache cache;
    std::unique_lock guard(lock);
    for (;;) {
        changed.wait(guard,[&]{return closing || warm || requested!=completed;});
        if (closing) break;
        auto id=requested;
        auto profile=display;
        auto stop=cancel.get_token();
        if (warm && completed==requested) {
            warm=false;
            guard.unlock();
            if (com && current.target) cache.prepare(current,profile,stop);
            guard.lock();
            continue;
        }
        if (reset) { current=std::move(initial); reset=false; cache.slots={}; }
        auto moves=std::exchange(steps,{});
        auto source=std::move(retained);
        auto pdf=std::exchange(pagination,{});
        guard.unlock();
        // Retain every arrow step, but skip obsolete image decodes. A step at an end stays put.
        size_t applied=0;
        for (int delta:moves) {
            if (!com || !current.target) break;
            auto next=adjacent(current,delta,stop);
            if (stop.stop_requested()) break;
            if (next.target) current=std::move(next);
            ++applied;
        }
        Output work{current,{},bool(source),id,{}};
        if (!stop.stop_requested()) {
            if (com && source) {
                try { work.result.frame=camera::decode(source->jpeg,source->flip,source->color,profile); }
                catch (const std::exception& e) { work.result.error=e.what(); }
            }
            else if (com && pdf.book) {
                work.details=std::move(pdf);
                work.result=preview::page(current.path,work.details,stop);
            }
            else if (com) work.result=cache.get(current.path,profile,stop,work.details);
            else work.result.error="Windows imaging unavailable";
        }
        guard.lock();
        if (closing) break;
        if (id!=requested) {
            if (!reset) steps.insert(steps.begin(),moves.begin()+applied,moves.end());
            continue;
        }
        completed=id;
        output=std::move(work);
        PostMessageW(window,ready,id,0);
    }
    output={};
    pagination={};
    guard.unlock();
    preview::Player::shutdownWorker();
    if (com) preview::releasePdfFactories();
    if (com) RoUninitialize();
}
