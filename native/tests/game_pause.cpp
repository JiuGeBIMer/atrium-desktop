#include "shell/game_pause.h"
#include "shell/games.h"

#include <gtest/gtest.h>

using namespace atrium;

namespace {

TEST(GamePauseTest, DisabledSettingResetsActivePause)
{
    GamePauseState s;
    const auto noop = StepGamePause(s, false, 4242, false);
    EXPECT_EQ(noop.action, GamePauseAction::None);
    EXPECT_FALSE(s.paused);
    EXPECT_FALSE(noop.watchProcess);

    const auto enter = StepGamePause(s, true, 4242, false);
    EXPECT_EQ(enter.action, GamePauseAction::EnterPause);
    EXPECT_TRUE(s.paused);
    EXPECT_EQ(s.gamePid, 4242u);

    const auto off = StepGamePause(s, false, 4242, true);
    EXPECT_EQ(off.action, GamePauseAction::ExitPause);
    EXPECT_FALSE(s.paused);
    EXPECT_FALSE(s.manualResumePending);
    EXPECT_EQ(s.gamePid, 0u);
    EXPECT_FALSE(off.watchProcess);
}

TEST(GamePauseTest, StaysPausedAcrossAltTabAndResumesWhenGameExits)
{
    GamePauseState s;
    const auto enter = StepGamePause(s, true, 1234, false);
    EXPECT_EQ(enter.action, GamePauseAction::EnterPause);
    EXPECT_TRUE(s.paused);
    EXPECT_EQ(s.gamePid, 1234u);
    EXPECT_TRUE(enter.watchProcess);
    EXPECT_EQ(enter.watchPid, 1234u);

    // Switching away via Win or Alt+Tab keeps the game alive while detectedGamePid drops to 0.
    const auto altTab = StepGamePause(s, true, 0, true);
    EXPECT_EQ(altTab.action, GamePauseAction::None);
    EXPECT_TRUE(s.paused);
    EXPECT_TRUE(altTab.watchProcess);
    EXPECT_EQ(altTab.watchPid, 1234u);

    // Once the watched game process exits, Atrium resumes automatically.
    const auto exit = StepGamePause(s, true, 0, false);
    EXPECT_EQ(exit.action, GamePauseAction::ExitPause);
    EXPECT_FALSE(s.paused);
    EXPECT_EQ(s.gamePid, 0u);
    EXPECT_FALSE(exit.watchProcess);
}

TEST(GamePauseTest, ManualResumeWaitsUntilGameExitsOrNewGameStarts)
{
    GamePauseState s;
    StepGamePause(s, true, 100, false);

    const auto manual = StepGamePause(s, true, 100, true, true);
    EXPECT_EQ(manual.action, GamePauseAction::ExitPause);
    EXPECT_FALSE(s.paused);
    EXPECT_TRUE(s.manualResumePending);
    EXPECT_TRUE(manual.watchProcess);
    EXPECT_EQ(manual.watchPid, 100u);

    // Focusing the same game again does not re-trigger pause after manual resume.
    const auto sameGame = StepGamePause(s, true, 100, true);
    EXPECT_EQ(sameGame.action, GamePauseAction::None);
    EXPECT_FALSE(s.paused);
    EXPECT_TRUE(s.manualResumePending);

    // Launching a different game overrides manualResumePending for the old game.
    const auto secondGame = StepGamePause(s, true, 200, true);
    EXPECT_EQ(secondGame.action, GamePauseAction::EnterPause);
    EXPECT_TRUE(s.paused);
    EXPECT_FALSE(s.manualResumePending);
    EXPECT_EQ(s.gamePid, 200u);

    // When a manually resumed game exits cleanly, future launches pause normally again.
    StepGamePause(s, true, 200, true, true);
    const auto exited = StepGamePause(s, true, 0, false);
    EXPECT_EQ(exited.action, GamePauseAction::None);
    EXPECT_FALSE(s.manualResumePending);
    EXPECT_EQ(s.gamePid, 0u);

    const auto relaunch = StepGamePause(s, true, 300, false);
    EXPECT_EQ(relaunch.action, GamePauseAction::EnterPause);
    EXPECT_TRUE(s.paused);
    EXPECT_EQ(s.gamePid, 300u);
}

TEST(GamePauseTest, HandsOffWatchToNextGameWithoutUnpausing)
{
    GamePauseState s;
    StepGamePause(s, true, 100, false);

    const auto handoff = StepGamePause(s, true, 200, false);
    EXPECT_EQ(handoff.action, GamePauseAction::None);
    EXPECT_TRUE(s.paused);
    EXPECT_EQ(s.gamePid, 200u);
    EXPECT_TRUE(handoff.watchProcess);
    EXPECT_EQ(handoff.watchPid, 200u);
}

TEST(GamePauseTest, EffectiveSettingsSuspendsOverlaysAndHooksWithoutMutatingUserSettings)
{
    Settings user;
    user.bar = true;
    user.menuBar = true;
    user.widgets = true;
    user.stageManager = true;
    user.hideTaskbar = true;
    user.hideBanners = true;
    user.winKeyStart = true;
    user.winNumbers = true;
    user.windowPeek = true;
    user.genieMinimize = true;
    user.imeStatus = true;
    user.imeBubble = true;
    user.trayHost = true;
    user.showNowPlaying = true;
    user.pauseDuringGames = true;

    GamePauseState s;
    const Settings active = EffectiveSettingsForRuntime(user, s);
    EXPECT_TRUE(active.bar);
    EXPECT_TRUE(active.hideTaskbar);
    EXPECT_TRUE(active.winKeyStart);
    EXPECT_TRUE(active.trayHost);
    EXPECT_TRUE(active.showNowPlaying);

    s.paused = true;
    const Settings paused = EffectiveSettingsForRuntime(user, s);
    EXPECT_FALSE(paused.bar);
    EXPECT_FALSE(paused.menuBar);
    EXPECT_FALSE(paused.widgets);
    EXPECT_FALSE(paused.stageManager);
    EXPECT_FALSE(paused.hideTaskbar);
    EXPECT_FALSE(paused.hideBanners);
    EXPECT_FALSE(paused.winKeyStart);
    EXPECT_FALSE(paused.winNumbers);
    EXPECT_FALSE(paused.windowPeek);
    EXPECT_FALSE(paused.genieMinimize);
    EXPECT_FALSE(paused.imeStatus);
    EXPECT_FALSE(paused.imeBubble);
    EXPECT_FALSE(paused.trayHost);
    EXPECT_FALSE(paused.showNowPlaying);
    EXPECT_TRUE(paused.pauseDuringGames);
    EXPECT_TRUE(user.bar);
    EXPECT_TRUE(user.trayHost);
    EXPECT_TRUE(user.showNowPlaying);
}

TEST(GamePauseTest, ShellTrayHostOrderStopsBeforeChromeAndStartsAfterChrome)
{
    const auto pauseOrder = PlanShellTrayHostOrder(false);
    EXPECT_TRUE(pauseOrder.stopBeforeChrome);
    EXPECT_FALSE(pauseOrder.startAfterChrome);

    const auto resumeOrder = PlanShellTrayHostOrder(true);
    EXPECT_FALSE(resumeOrder.stopBeforeChrome);
    EXPECT_TRUE(resumeOrder.startAfterChrome);
}

TEST(GamePauseTest, TryRegisterTrayIconFallsBackToModifyWhenAlreadyOwnedByExplorer)
{
    bool modified = false;
    bool modifyCalled = false;
    EXPECT_TRUE(TryRegisterTrayIcon([] { return true; },
                                    [&] {
                                        modifyCalled = true;
                                        return true;
                                    },
                                    &modified));
    EXPECT_FALSE(modifyCalled);
    EXPECT_FALSE(modified);

    modifyCalled = false;
    EXPECT_TRUE(TryRegisterTrayIcon([] { return false; },
                                    [&] {
                                        modifyCalled = true;
                                        return true;
                                    },
                                    &modified));
    EXPECT_TRUE(modifyCalled);
    EXPECT_TRUE(modified);

    EXPECT_FALSE(TryRegisterTrayIcon([] { return false; }, [] { return false; }, &modified));
    EXPECT_FALSE(modified);
}

TEST(GamePauseTest, ExcludesStoreLaunchersWhileRecognizingStoreGames)
{
    EXPECT_TRUE(IsExcludedStoreAppPath(LR"(C:\Program Files (x86)\Epic Games\Launcher\Portal\Binaries\Win64\EpicGamesLauncher.exe)"));
    EXPECT_TRUE(IsExcludedStoreAppPath(LR"(C:\Program Files (x86)\Epic Games\Epic Online Services\ManagedArtifacts\EOS.exe)"));
    EXPECT_TRUE(IsExcludedStoreAppPath(LR"(D:\Epic Games\DirectXRedist\DXSETUP.exe)"));
    EXPECT_TRUE(IsExcludedStoreAppPath(LR"(D:\Riot Games\Riot Client\RiotClientUx.exe)"));
    EXPECT_TRUE(IsExcludedStoreAppPath(LR"(D:\SteamLibrary\steamapps\common\wallpaper_engine\wallpaper64.exe)"));
    EXPECT_TRUE(IsExcludedStoreAppPath(LR"(D:\SteamLibrary\steamapps\common\Steamworks Shared\_CommonRedist\vcredist.exe)"));

    EXPECT_FALSE(IsStoreGamePath(LR"(C:\Program Files (x86)\Epic Games\Launcher\Portal\Binaries\Win64\EpicGamesLauncher.exe)"));
    EXPECT_FALSE(IsStoreGamePath(LR"(D:\Riot Games\Riot Client\RiotClientServices.exe)"));

    EXPECT_TRUE(IsStoreGamePath(LR"(D:\Games\Epic Games\Fortnite\FortniteGame\Binaries\Win64\FortniteClient-Win64-Shipping.exe)"));
    EXPECT_TRUE(IsStoreGamePath(LR"(D:\Riot Games\VALORANT\live\VALORANT.exe)"));
    EXPECT_TRUE(IsStoreGamePath(LR"(D:\Download App\Steam\steamapps\common\Muck\Muck.exe)"));
    EXPECT_TRUE(IsStoreGamePath(LR"(C:\XboxGames\Halo Infinite\Content\game.exe)"));
}

TEST(GamePauseTest, TrayStopHandoffWaitsBoundedlyAndRefreshesIconAfterStop)
{
    TrayStopHandoffState handoff;

    // Unconfirmed stop defers showing Explorer on attempts 1..2 and refreshes icon only once confirmed.
    const auto a1 = EvaluateTrayStopHandoff(handoff, false, false, false, true, 1000);
    EXPECT_FALSE(a1.allowShowTaskbar);
    EXPECT_TRUE(a1.retryStopLater);
    EXPECT_FALSE(a1.justTimedOut);
    EXPECT_FALSE(a1.refreshTrayIcon);
    EXPECT_TRUE(handoff.pending);
    EXPECT_TRUE(ShouldRetryTrayStopNow(handoff, 1100));

    const auto ok = EvaluateTrayStopHandoff(handoff, false, false, true, false, 4000);
    EXPECT_TRUE(ok.allowShowTaskbar);
    EXPECT_FALSE(ok.retryStopLater);
    EXPECT_FALSE(ok.justTimedOut);
    EXPECT_TRUE(ok.refreshTrayIcon);
    EXPECT_FALSE(handoff.pending);
    EXPECT_FALSE(ShouldRetryTrayStopNow(handoff, 4100));

    // Hung agent fails open on Explorer taskbar after deadline, keeps slow retry and owed icon refresh
    // until a later retry confirms the agent finally stopped hosting.
    EXPECT_FALSE(EvaluateTrayStopHandoff(handoff, false, false, false, true, 1000).allowShowTaskbar);
    EXPECT_FALSE(EvaluateTrayStopHandoff(handoff, false, false, false, false, 4000).allowShowTaskbar);
    const auto timedOut = EvaluateTrayStopHandoff(handoff, false, false, false, false, 7000);
    EXPECT_TRUE(timedOut.allowShowTaskbar);
    EXPECT_TRUE(timedOut.retryStopLater);
    EXPECT_TRUE(timedOut.justTimedOut);
    EXPECT_FALSE(timedOut.refreshTrayIcon);
    EXPECT_TRUE(handoff.pending);
    EXPECT_TRUE(handoff.timedOut);
    EXPECT_FALSE(ShouldRetryTrayStopNow(handoff, 10000));
    EXPECT_TRUE(ShouldRetryTrayStopNow(handoff, 7000 + kTrayStopRetryCooldownMs));

    const auto recovered = EvaluateTrayStopHandoff(handoff, false, false, true, false, 22000);
    EXPECT_TRUE(recovered.allowShowTaskbar);
    EXPECT_FALSE(recovered.retryStopLater);
    EXPECT_FALSE(recovered.justTimedOut);
    EXPECT_TRUE(recovered.refreshTrayIcon);
    EXPECT_FALSE(handoff.pending);

    // No prior active host means no icon refresh owed when stopping.
    const auto cleanStop = EvaluateTrayStopHandoff(handoff, false, false, true, false, 25000);
    EXPECT_TRUE(cleanStop.allowShowTaskbar);
    EXPECT_FALSE(cleanStop.refreshTrayIcon);

    // Even when wantHideTaskbar == true keeps the Explorer taskbar hidden, repeated stop failures still
    // transition into timedOut cooldown instead of hammering SendCommand on every status tick.
    EXPECT_FALSE(EvaluateTrayStopHandoff(handoff, false, true, false, false, 30000).justTimedOut);
    EXPECT_TRUE(ShouldRetryTrayStopNow(handoff, 30100));
    EXPECT_FALSE(EvaluateTrayStopHandoff(handoff, false, true, false, false, 33000).justTimedOut);
    const auto hiddenTimeout = EvaluateTrayStopHandoff(handoff, false, true, false, false, 36000);
    EXPECT_TRUE(hiddenTimeout.allowShowTaskbar);
    EXPECT_TRUE(hiddenTimeout.retryStopLater);
    EXPECT_TRUE(hiddenTimeout.justTimedOut);
    EXPECT_TRUE(handoff.timedOut);
    EXPECT_FALSE(ShouldRetryTrayStopNow(handoff, 39000));
    EXPECT_TRUE(ShouldRetryTrayStopNow(handoff, 36000 + kTrayStopRetryCooldownMs));
}

TEST(GamePauseTest, DeniedGamePidPollingThrottlesOutsideTimerTicks)
{
    GameWatchPollState poll{4242u, 10000, 0, 0};
    EXPECT_FALSE(ShouldAttemptGameProcessOpen(poll, 0, false, 4242u));
    EXPECT_TRUE(ShouldAttemptGameProcessOpen(poll, 0, false, 9999u));

    EXPECT_FALSE(ShouldPollGamePidLiveness(poll, 4242u, false, false, false, 10100));
    EXPECT_TRUE(ShouldPollGamePidLiveness(poll, 4242u, false, true, false, 10100));
    EXPECT_TRUE(ShouldPollGamePidLiveness(poll, 4242u, false, false, true, 10100));
    EXPECT_TRUE(ShouldPollGamePidLiveness(poll, 4242u, false, false, false, 10000 + kGameWatchDeniedPollMs));
    EXPECT_TRUE(ShouldPollGamePidLiveness(poll, 9999u, false, false, false, 10100));
    EXPECT_TRUE(ShouldPollGamePidLiveness(poll, 4242u, true, false, false, 10100));

    // When OpenProcess succeeded (hasProcessHandle) but RegisterWaitForSingleObject failed,
    // throttle wait re-registration without closing the handle.
    EXPECT_TRUE(ShouldAttemptGameWaitRegister(poll, 5555u, true, false, 5555u, 10000));
    poll.waitFailedPid = 5555u;
    poll.lastWaitRetryAt = 10000;
    EXPECT_FALSE(ShouldAttemptGameWaitRegister(poll, 5555u, true, false, 5555u, 12000));
    EXPECT_TRUE(ShouldAttemptGameWaitRegister(poll, 5555u, true, false, 5555u, 10000 + kGameWatchWaitRetryMs));
    EXPECT_FALSE(ShouldAttemptGameWaitRegister(poll, 5555u, true, true, 5555u, 30000));
    EXPECT_FALSE(ShouldAttemptGameWaitRegister(poll, 5555u, false, false, 5555u, 30000));
}

} // namespace
