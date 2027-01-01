#pragma once
#include "explorer.h"

// Private, unnamed objects inherited only by the viewer. The tray sends tab
// identity, never a command or a path. The viewer resolves the selection anew.
namespace session {
constexpr UINT changed=WM_APP+6, follow=WM_APP+8;
constexpr DWORD keepAliveMs=15000;
enum Phase : LONG { opening, showing, closing, ready, exiting };
struct Channel {
    HWND resident;
    explorer::Target origin;
    volatile LONG phase;
    volatile LONG stop;
    Phase state() { return Phase(InterlockedCompareExchange(&phase,0,0)); }
    void publish(Phase next) {
        InterlockedExchange(&phase,next);
        PostMessageW(resident,changed,GetCurrentProcessId(),0);
    }
};
}
