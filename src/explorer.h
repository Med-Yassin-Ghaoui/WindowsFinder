#pragma once
#include <windows.h>
#include <string>
#include <stop_token>

namespace explorer {
struct Target {
    HWND window{},view{},focus{};
    bool operator==(const Target&) const = default;
    explicit operator bool() const { return window!=nullptr; }
};
struct Selection {
    Target target;
    std::wstring path;
    int index=-1;
    bool selectedOnly=false;
};
// Only these cached, local HWND checks run on the input thread.
Target focusedList(bool allowListCapture=false);
bool stillVisible(Target target);
// Call from a COM apartment, never in an input callback.
Selection selected(Target target);
Selection neighbor(const Selection& from,int direction,std::stop_token stop);
}
