#pragma once
#include <condition_variable>
#include <mutex>
#include <thread>
#include "content.h"
#include "explorer.h"

// One COM worker owns navigation and decoding. Only the UI thread can publish a frame.
class Loader {
public:
    struct Output {
        explorer::Selection item;
        camera::Result result;
        bool monitorUpdate{};
        size_t id{};
        preview::Details details;
    };
    static constexpr UINT ready=WM_APP+1;
    void open(HWND hwnd,explorer::Selection item,std::wstring profile);
    void step(int delta,std::wstring profile);
    void recolor(std::shared_ptr<camera::Source> source,std::wstring profile);
    void afterPaint();
    void turnPage(const preview::Details& pdf,unsigned page);
    bool take(size_t id,Output& out);
    ~Loader();
private:
    HWND window{};
    std::mutex lock;
    std::condition_variable changed;
    std::stop_source cancel;
    bool closing=false, warm=false,reset=false;
    explorer::Selection initial;
    preview::Details pagination;
    std::shared_ptr<camera::Source> retained;
    std::vector<int> steps;
    std::wstring display;
    size_t requested{},completed{};
    Output output;
    std::thread worker;
    void run();
    void request(std::wstring profile);
};
