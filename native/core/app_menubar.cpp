// The menu bar (ui/menu_bar.h) wired to the host: Atrium opens the settings, and the entries open the
// same panels as the bar's, below it.
#include "app_runtime.h"

#include "app_launch.h"
#include "extras_host.h"
#include "localization.h"
#include "settings_server.h"
#include "shell/app_catalog.h"
#include "shell/ime_status.h"
#include "shell/shell_launch.h"
#include "shell/task_model.h"
#include "shell/tray_model.h"
#include "ui/calendar_panel.h"
#include "ui/control_center.h"
#include "ui/menu_bar.h"
#include "ui/notifications.h"
#include "ui/start_menu.h"
#include "ui/tray_panel.h"

#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>

#include <algorithm>
#include <optional>

namespace atrium {

namespace {

// A click on an entry while its panel is open closes it; the press that closed it must not open it again.
template<class Panel, class OpenFn> void Toggle(Panel& panel, OpenFn open)
{
    if (panel.Visible()) {
        panel.Close();
        return;
    }
    if (GetTickCount64() - panel.LastClosed() < 400)
        return;
    open();
    g_app.notes->PanelsChanged();
}

// What Stage Manager's list keeps for an app (stage_excluded.h): its program's file name, else its
// package's prefix (the AUMID's family, up to its '_'), else its AUMID.
std::wstring StageEntryFor(const CatalogApp& app)
{
    if (const std::wstring target = LowerAppKey(app.target); target.ends_with(L".exe"))
        return target.substr(target.find_last_of(L"\\/") + 1);
    std::wstring aumid = LowerAppKey(app.aumid);
    if (const size_t under = aumid.find(L'_'); under != std::wstring::npos && aumid.find(L'!') != std::wstring::npos)
        return aumid.substr(0, under + 1);
    return aumid;
}

// A kept app of the menu bar: to its windows as the bar's icon would (TaskModel's key for it), else started.
void OpenKeptApp(const PinnedApp& app)
{
    const std::wstring key = detail::ResolveTaskPin(app).key;
    for (const TaskItem& t : g_app.tasks->Snapshot())
        if (t.key == key && !t.windows.empty()) {
            g_app.tasks->Activate(key);
            return;
        }
    LaunchRequest req;
    if (!app.path.empty()) {
        req.target = app.path;
        req.parameters = app.args;
        req.kind = LowerAppKey(app.path).ends_with(L".lnk") ? LaunchTargetKind::Shortcut : LaunchTargetKind::Executable;
    } else {
        req.target = app.aumid;
        req.kind = LaunchTargetKind::AppUserModelId;
    }
    ShellLaunchAsync(std::move(req));
}

// A kept app as the tray knows its icons: its program, else its package's family (the AUMID's part before '!').
std::pair<std::wstring, std::wstring> KeptAppIdentity(const PinnedApp& app)
{
    std::wstring family = FoldCase(app.aumid.substr(0, app.aumid.find(L'!')));
    if (family.find(L'_') == std::wstring::npos)
        family.clear(); // not a package's
    return {FoldCase(detail::ResolveTaskPin(app).exe), std::move(family)};
}

// Its tray icon, as the tray would open it (TrayModel::OpenExisting): one waiting for attention first.
std::shared_ptr<const TrayIcon> KeptAppTrayIcon(const std::wstring& exe, const std::wstring& family)
{
    if (!g_app.tray || (exe.empty() && family.empty()))
        return nullptr;
    const std::vector<TrayIcon> icons = g_app.tray->Icons();
    const TrayIcon* chosen = nullptr;
    for (const TrayIcon& icon : icons) {
        const bool mine = (!exe.empty() && tray_detail::IconMatchesTrustedExe(icon, exe)) || (!family.empty() && icon.packageFamily == family);
        if (mine && (!chosen || (!chosen->flashing && icon.flashing)))
            chosen = &icon;
    }
    return chosen ? std::make_shared<const TrayIcon>(*chosen) : nullptr;
}

std::string Utf8(const std::wstring& w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(size_t(std::max(n, 0)), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

} // namespace

void PickAppsForSettings(uint64_t id, PickPurpose purpose)
{
    namespace json = winrt::Windows::Data::Json;
    const wchar_t* title = purpose == PickPurpose::Stage ? Tr(L"Choose apps Stage Manager leaves alone") : Tr(L"Choose apps for the menu bar");
    g_app.extras->PickApps(title, {}, [id](const std::optional<std::vector<CatalogApp>>& picked) {
        json::JsonObject r;
        r.SetNamedValue(L"op", json::JsonValue::CreateStringValue(picked ? L"ok" : L"cancelled"));
        json::JsonArray apps;
        for (const CatalogApp& app : picked.value_or(std::vector<CatalogApp>{})) {
            const PinnedApp pin = AppCatalog::PinFor(app);
            json::JsonObject a;
            a.SetNamedValue(L"name", json::JsonValue::CreateStringValue(pin.name));
            a.SetNamedValue(L"path", json::JsonValue::CreateStringValue(pin.path));
            a.SetNamedValue(L"args", json::JsonValue::CreateStringValue(pin.args));
            a.SetNamedValue(L"aumid", json::JsonValue::CreateStringValue(pin.aumid));
            a.SetNamedValue(L"exe", json::JsonValue::CreateStringValue(app.target));
            a.SetNamedValue(L"stageEntry", json::JsonValue::CreateStringValue(StageEntryFor(app)));
            apps.Append(a);
        }
        r.SetNamedValue(L"apps", apps);
        if (g_app.server)
            g_app.server->FinishPick(id, Utf8(std::wstring(r.Stringify())));
    });
}

void InitializeMenuBar(HINSTANCE instance)
{
    g_app.menuBar = std::make_unique<MenuBar>(instance);
    MenuBar& bar = *g_app.menuBar;
    auto control = [](ControlCenter::Panel panel) {
        return [panel](RECT anchor, RECT strip) { Toggle(*g_app.control, [&] { g_app.control->Open(anchor, strip, panel); }); };
    };
    bar.onControl = control(ControlCenter::Panel::All);
    bar.onWifi = control(ControlCenter::Panel::Wifi);
    bar.onBluetooth = control(ControlCenter::Panel::Bluetooth);
    bar.onClock = [](RECT anchor, RECT strip) { Toggle(*g_app.calendar, [&] { g_app.calendar->Open(anchor, strip); }); };
    bar.onSearch = [](RECT anchor, RECT strip) {
        if (g_app.start->Visible())
            g_app.start->Close(false);
        else if (GetTickCount64() - g_app.start->LastClosed() >= 400)
            g_app.start->Open(strip, anchor, GetForegroundWindow()), g_app.notes->PanelsChanged();
    };
    bar.onAtrium = [] { OpenSettings(); }; // as macOS's apple menu opens the system's settings
    bar.onApp = OpenKeptApp;
    bar.appIdentity = KeptAppIdentity;
    bar.trayIconFor = KeptAppTrayIcon;
    bar.trayAttention = [](const TrayIcon& icon) { return g_app.trayPanel && g_app.trayPanel->HasAttention(icon); };
    bar.onTrayClick = [](const TrayIcon& icon, RECT cell, bool right) {
        if (g_app.trayPanel)
            g_app.trayPanel->ActivateIcon(icon, cell, right);
    };
    bar.onSettings = [] { // Windows' Settings
        LaunchRequest req;
        req.target = L"ms-settings:";
        req.kind = LaunchTargetKind::Uri;
        ShellLaunchAsync(std::move(req));
    };
    bar.onFiles = [] { // File Explorer, a new window
        LaunchRequest req;
        req.target = L"explorer.exe";
        req.kind = LaunchTargetKind::Executable;
        ShellLaunchAsync(std::move(req));
    };
    bar.onIme = [] {
        if (g_app.imeWatcher)
            g_app.imeWatcher->Toggle();
    };
    bar.SetStatus(g_app.lastStatus);
}

} // namespace atrium
