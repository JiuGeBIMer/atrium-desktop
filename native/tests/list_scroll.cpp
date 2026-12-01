#include "ui/list_scroll.h"

#include <iostream>

using namespace atrium;

namespace {
bool g_failed = false;

void Require(bool condition, const char* message)
{
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        g_failed = true;
    }
}

// Glides to the target as frames go by.
void Settle(ListScroll& s, double& now)
{
    for (int i = 0; i < 200 && s.Step(now); ++i)
        now += 16;
}

} // namespace

int main()
{
    double now = 1000;
    ListScroll s;
    s.Fit(4 * 44, 4 * 44);
    Require(!s.Scrolls() && !s.Wheel(-120, 44, now), "a list that fits does not scroll");
    Require(s.TopFade() == 0 && s.BottomFade() == 0 && s.ScrollerAlpha(now) == 0, "a list that fits has no fade and no scroller");
    s.Flash(now);
    Require(s.ScrollerAlpha(now) == 0, "a list that fits does not flash a scroller");

    s.Fit(7 * 44, 4 * 44);
    Require(s.Scrolls() && s.Max() == 3 * 44, "more rows than room scroll by the difference");
    Require(s.TopFade() == 0 && s.BottomFade() == ListScroll::kFade, "at the top only the bottom fades");
    Require(s.Wheel(-120, 44, now), "the wheel down scrolls");
    Settle(s, now);
    Require(s.Offset() == 44, "one notch is one row");
    Require(s.TopFade() == ListScroll::kFade && s.BottomFade() == ListScroll::kFade, "in the middle both ends fade");
    Require(s.ScrollerAlpha(now) == 1, "the scroller is up right after a move");
    Require(s.ScrollerAlpha(now + ListScroll::kShownMs + ListScroll::kOutMs + 1) == 0, "the scroller fades after");

    s.Wheel(-120 * 10, 44, now);
    Settle(s, now);
    Require(s.Offset() == s.Max() && s.BottomFade() == 0 && s.TopFade() == ListScroll::kFade, "at the bottom only the top fades");
    s.Wheel(-30, 44, now); // a touchpad's small step past the end
    Settle(s, now);
    Require(s.Offset() == s.Max(), "the end holds");
    s.Wheel(30, 44, now);
    Settle(s, now);
    Require(s.Offset() > s.Max() - 12 && s.Offset() < s.Max(), "a touchpad's small step moves a little at once");

    s.Reset();
    s.Fit(7 * 44, 4 * 44);
    s.Reveal(5 * 44, 6 * 44);
    Require(s.Offset() == 2 * 44, "the current row comes into view at the bottom");
    s.Reveal(0, 44);
    Require(s.Offset() == 0, "a row above comes into view at the top");

    s.Fit(3 * 44, 4 * 44);
    Require(s.Offset() == 0 && !s.Scrolls(), "rows going away bring the list back in range");
    return g_failed ? 1 : 0;
}
