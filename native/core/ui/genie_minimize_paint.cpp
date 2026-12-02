// Genie's software fallback (no hardware host): the flights painted on GenieMinimize's own surface.
#include "ui/genie_minimize.h"

#include "log.h"
#include "ui/genie_minimize_helpers.h"

#include <algorithm>
#include <string>

namespace atrium {

using namespace genie_detail;

void GenieMinimize::Launch(Flight f)
{
    f.key = L"genie|" + std::to_wstring(++flightGen_);
    f.flightMs = flightMs_;
    f.dissolveMs = dissolveMs_;
    flights_.push_back(std::move(f));
    Arm(flights_.back().from);
    const RECT origin = surface_.Rect();
    const float s = surface_.Scale();
    const float maxW = float(origin.right - origin.left) / s, maxH = float(origin.bottom - origin.top) / s;
    D2D1_RECT_F area = D2D1::RectF(1e9f, 1e9f, -1e9f, -1e9f);
    for (const Flight& g : flights_)
        for (const RECT& r : {g.from, g.to})
            area = D2D1::RectF(std::min(area.left, float(r.left - origin.left) / s), std::min(area.top, float(r.top - origin.top) / s),
                               std::max(area.right, float(r.right - origin.left) / s), std::max(area.bottom, float(r.bottom - origin.top) / s));
    area =
        D2D1::RectF(std::clamp(area.left, 0.f, maxW), std::clamp(area.top, 0.f, maxH), std::clamp(area.right, 0.f, maxW), std::clamp(area.bottom, 0.f, maxH));
    if (area.right > area.left && area.bottom > area.top)
        surface_.SetRegion(area);
    else
        surface_.SetRegionNone();
    surface_.Invalidate();
}

// Out of the icon and landed: the window comes back under its picture, without an animation of its own.
void GenieMinimize::RunRestores()
{
    std::vector<std::function<void()>> due;
    for (Flight& f : flights_)
        if (f.restoreDue && f.restore) {
            std::function<void()> restore = std::exchange(f.restore, nullptr);
            if (f.window && IsWindow(f.window)) {
                if (!f.restoreTransitions) {
                    AcquireTransitions(f.window);
                    f.restoreTransitions = true;
                }
                due.push_back(std::move(restore));
            }
        }
    for (const auto& restore : due)
        restore();
}

void GenieMinimize::Paint(Canvas& c)
{
    for (auto it = flights_.begin(); it != flights_.end();) {
        if (PaintOne(c, *it)) {
            if (it->restoreTransitions) {
                it->restoreTransitions = false;
                ReleaseTransitions(it->window, !(skip_ && skip_(it->window)));
            }
            surface_.ForgetImage(it->key);
            it = flights_.erase(it);
        } else {
            ++it;
        }
    }
    if (!flights_.empty()) {
        c.Continue();
    } else {
        surface_.SetRegionNone();
        SetTimer(surface_.Hwnd(), kIdleTimer, kIdleMs, nullptr);
    }
}

bool GenieMinimize::PaintOne(Canvas& c, Flight& f)
{
    if (f.startMs <= 0) {
        f.startMs = c.now;
        Log(L"genie: %s, first frame %.0f ms after it began", f.restore ? L"restore" : L"minimize", c.now - eventMs_);
    }
    const double ms = c.now - f.startMs;
    const double flightMs = std::max(1.0, f.flightMs);
    const double dissolveMs = std::max(1.0, f.dissolveMs);
    const float t = float(std::clamp(ms / flightMs, 0.0, 1.0));
    if (!f.restore && !f.restoreDue) {
        PaintFlight(c, f, t, 1);
        return t >= 1;
    }
    if (t >= 1 && !f.restoreDue) {
        f.restoreDue = true;
        PostMessageW(surface_.Hwnd(), WM_GENIE_RESTORE, 0, 0);
    }
    const float fade = 1 - GenieSmoothStep(float(flightMs + kHoldMs), float(flightMs + kHoldMs + dissolveMs), float(ms));
    PaintFlight(c, f, 1 - t, fade);
    return ms >= flightMs + kHoldMs + dissolveMs && !f.restore;
}

void GenieMinimize::PaintFlight(Canvas& c, const Flight& f, float t, float alpha)
{
    PaintGenieSoftwareFlight(c, surface_.Rect(), f.key, *f.picture, f.from, f.to, t, alpha, kRows);
}

} // namespace atrium
