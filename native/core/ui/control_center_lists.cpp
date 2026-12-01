// The control centre's lists (networks, devices, outputs, apps, displays): at most kListRows rows show,
// more scroll within the list's room (list_scroll.h), as macOS's lists do on Liquid Glass: an end with
// more past it fades out under the edge, and a thin scroller without a track shows only while the
// list moves (or as a page opens with more than it shows), then fades.
#include "ui/control_center.h"

#include "clock.h"
#include "ui/control_layout.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace atrium {

namespace {

using control::kRowH;
using control::kW;

constexpr float kScrollerW = 3.5f, kScrollerInset = 4, kScrollerMinH = 22;

} // namespace

ControlCenter::Page ControlCenter::PageOf(List list)
{
    return list == List::Wifi ? Page::Wifi : list == List::Bluetooth ? Page::Bluetooth : list == List::Displays ? Page::Cast : Page::Sound;
}

float ControlCenter::PaintList(Canvas& c, const Theme& t, List list, float y, int n, float rowH, int visible, int active,
                               const std::function<void(int, float)>& row)
{
    ListScroll& s = lists_[size_t(list)];
    const float viewH = float(std::clamp(n, 0, visible)) * rowH, bottom = y + viewH;
    s.Fit(float(std::max(n, 0)) * rowH, viewH);
    listRooms_[size_t(list)] = D2D1::RectF(0, y, kW, bottom);
    if (n <= 0)
        return y;
    if (std::exchange(listReveal_[size_t(list)], false)) {
        if (active >= 0)
            s.Reveal(float(active) * rowH, float(active + 1) * rowH);
        s.Flash(c.now); // more than it shows: say so as the page opens
    }
    if (s.Step(c.now))
        c.Continue(), listMoved_ = true;

    const size_t firstHit = hits_.size();
    const bool scrolls = s.Scrolls();
    if (scrolls) {
        // Clipped to the room; an end fades as far as there is more past it.
        const float top = s.TopFade() / viewH, end = s.BottomFade() / viewH;
        const std::array<D2D1_GRADIENT_STOP, 4> stops = {{{0, D2D1::ColorF(0, 0, 0, top > 0 ? 0.f : 1.f)},
                                                          {top, D2D1::ColorF(0, 0, 0, 1)},
                                                          {1 - end, D2D1::ColorF(0, 0, 0, 1)},
                                                          {1, D2D1::ColorF(0, 0, 0, end > 0 ? 0.f : 1.f)}}};
        c.BeginFade(D2D1::Point2F(0, y), D2D1::Point2F(0, bottom), stops, D2D1::RectF(0, y, kW, bottom));
    }
    for (int i = 0; i < n; ++i)
        if (const float ry = y + float(i) * rowH - s.Offset(); ry + rowH > y && ry < bottom)
            row(i, ry);
    if (scrolls)
        c.EndFade();
    // A row scrolled half out is clickable only where it shows.
    for (size_t i = firstHit; i < hits_.size(); ++i) {
        D2D1_RECT_F& r = hits_[i].rect;
        r.top = std::max(r.top, y), r.bottom = std::min(r.bottom, bottom);
    }
    hits_.erase(std::remove_if(hits_.begin() + std::ptrdiff_t(firstHit), hits_.end(), [](const Hit& h) { return h.rect.bottom <= h.rect.top; }), hits_.end());

    if (const float a = s.ScrollerAlpha(c.now); a > 0.001f) {
        c.Continue(); // until it has faded
        const float track = viewH - 2 * kScrollerInset, th = std::max(kScrollerMinH, track * viewH / (float(n) * rowH));
        const float ty = y + kScrollerInset + (track - th) * (s.Max() > 0 ? s.Offset() / s.Max() : 0);
        const bool halo = c.halo;
        c.halo = false;
        c.Fill(D2D1::RectF(kW - kScrollerInset - kScrollerW, ty, kW - kScrollerInset, ty + th), kScrollerW / 2,
               D2D1::ColorF(t.text.r, t.text.g, t.text.b, t.text.a * 0.34f * a));
        c.halo = halo;
    }
    return bottom;
}

// The wheel over a list of the page showing scrolls it (only that one, as on macOS).
bool ControlCenter::ScrollListAt(POINT screen, int delta)
{
    if (page_ == Page::Main || !dragging_.empty())
        return false;
    const POINT p = surface_.ScreenToContent(screen);
    const float s = surface_.Scale(), x = float(p.x) / s, y = float(p.y) / s - cardTop_;
    for (size_t i = 0; i < size_t(List::Count); ++i) {
        const List list = List(i);
        const D2D1_RECT_F& r = listRooms_[i];
        if (PageOf(list) == page_ && x >= r.left && x < r.right && y >= r.top && y < r.bottom)
            return lists_[i].Wheel(delta, list == List::Apps ? kAppRowH : kRowH, ClockMs()) && (surface_.Invalidate(), true);
    }
    return false;
}

// A page's lists back at their top (Page::Main: every page's, as the centre opens).
void ControlCenter::ResetLists(Page page)
{
    for (size_t i = 0; i < size_t(List::Count); ++i)
        if (page == Page::Main || PageOf(List(i)) == page) {
            lists_[i].Reset();
            listRooms_[i] = {};
            listReveal_[i] = true;
        }
}

// Rows glide under a still pointer: what it is over changes without a mouse move.
void ControlCenter::RehoverAfterScroll()
{
    POINT p;
    if (!std::exchange(listMoved_, false) || !tracking_ || !dragging_.empty() || !GetCursorPos(&p))
        return;
    if (std::wstring h = HitAt(surface_.ScreenToContent(p)); h != hover_)
        hover_ = std::move(h), surface_.Invalidate();
}

} // namespace atrium
