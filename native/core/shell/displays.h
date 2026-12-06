// Physical displays use device-interface IDs so a saved choice survives reconnection.
#pragma once

#include <windows.h>
#include "bar_edge.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace atrium {

struct TaskItem;

struct DisplayInfo {
    HMONITOR monitor;
    std::wstring id;
    RECT bounds, work;
    bool primary;
};

std::vector<DisplayInfo> ConnectedDisplays();
// Empty or disconnected ID temporarily uses the primary display; the saved ID is retained.
HMONITOR ResolveDisplay(const std::vector<DisplayInfo>& displays, const std::wstring& id);
// No decision for other screens or empty frames; the first app on this screen decides.
std::optional<bool> WindowCoverOnMonitor(HMONITOR windowMonitor, const RECT& frame, bool maximized, HMONITOR monitor, const RECT& bounds);
// Windows snapped side by side (halves, thirds, quarters) fill a screen together as one maximized
// window does. A tile lies in the work area and reaches at least two of its edges; tiles fill it
// when no point is left uncovered, seams of up to `slack` pixels allowed.
bool IsTile(const RECT& frame, const RECT& work, int slack);
bool TilesFill(const std::vector<RECT>& tiles, const RECT& work, int slack);
bool AtDisplayEdge(BarEdge edge, POINT pointer, const RECT& bounds); // 2 px strip on `edge`, strictly inside this display
bool AtDisplayEdge(BarEdge edge, POINT pointer, const RECT& bounds, LONG margin);
inline LONG FollowEdgeMargin(bool armed, bool remote = false, float scale = 1.f)
{
    const LONG base = armed ? 16 : 4;
    if (!remote)
        return base;
    const LONG scaled = armed ? LONG(std::lround(12.f * scale)) : std::max<LONG>(LONG(std::lround(6.f * scale)), 6);
    return std::max(base, scaled);
}
// Pure predicate: whether a window covers `monitorRect` as a fullscreen app rather than a normal captioned maximized window.
inline bool IsFullscreenWindowBounds(const RECT& windowRect, const RECT& extendedFrame, const RECT& monitorRect, const RECT& workRect, DWORD style, bool zoomed)
{
    auto covers = [&](const RECT& r) {
        return r.left <= monitorRect.left && r.top <= monitorRect.top && r.right >= monitorRect.right && r.bottom >= monitorRect.bottom;
    };
    if (!covers(windowRect))
        return false;
    const bool hasAppChrome = (style & WS_CAPTION) == WS_CAPTION || (style & (WS_THICKFRAME | WS_MAXIMIZEBOX)) == (WS_THICKFRAME | WS_MAXIMIZEBOX);
    if (!zoomed || !hasAppChrome)
        return true;
    return !EqualRect(&workRect, &monitorRect) && covers(extendedFrame);
}

// The app in front on `monitor` fills the whole screen (a game, a video, F11), not just its work
// area, or a game holds the screen exclusively: as with Windows' taskbar, the pointer at the
// screen's edges brings nothing up over it (a full-screen game losing the top drops to the desktop).
bool FullScreenInFront(HMONITOR monitor);
// True when an auto-hidden bar or menu bar must stay hidden at the monitor's edge (an exclusive
// or fullscreen game, or a topmost capture/screenshot overlay covering the monitor).
bool BlocksEdgeReveal(HMONITOR monitor);
// True when an extended window style marks a click-through layered overlay.
constexpr bool IsClickThroughLayered(LONG_PTR ex) { return (ex & WS_EX_TRANSPARENT) != 0 && (ex & WS_EX_LAYERED) != 0; }
// True when DWM reports the window as cloaked (e.g. on another virtual desktop).
bool IsCloakedWindow(HWND window);
// True when `r` covers the entire monitor containing `window`.
bool CoversMonitor(HWND window, const RECT& r);
// True when a foreign topmost window is a menu, tooltip, shell surface, or click-through overlay
// that Atrium's bars stay behind.
bool ShouldIgnoreTopmostOverlayWindow(std::wstring_view cls, LONG_PTR style, LONG_PTR exStyle, bool isForeground, bool ownerIsForeground,
                                      bool coversMonitor = false);
// This window fills its whole screen (a game, a video, F11; maximized fills only the work area).
bool FillsScreen(HWND window);
bool FilterTasksOnDisplay(const std::wstring& mode, bool primary);
std::vector<TaskItem> TaskItemsForDisplay(const std::vector<TaskItem>& items, const std::wstring& mode, bool primary, HMONITOR monitor, HWND foreground,
                                          const std::function<HMONITOR(HWND)>& monitorOf);

} // namespace atrium
