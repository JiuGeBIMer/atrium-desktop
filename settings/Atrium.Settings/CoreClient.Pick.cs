using System.Text.Json.Nodes;

namespace Atrium.Settings;

// pick-apps: Launchpad chooses apps for the settings' lists (docs/SETTINGS-PROTOCOL.md).
internal sealed partial class CoreClient
{
    // Launchpad chooses apps for one of the settings' lists (pick-apps: "menubar" or "stage"); the choice
    // takes the user's time, so it is asked for until there is one. Null: cancelled, or the core is gone.
    internal async Task<List<PickedApp>?> PickAppsAsync(string purpose)
    {
        var start = await RequestAsync(new JsonObject { ["op"] = "pick-apps", ["for"] = purpose });
        if (start?["op"]?.GetValue<string>() != "ok" || start["id"] is not JsonValue idValue) return null;
        double id = idValue.GetValue<double>();
        while (true)
        {
            await Task.Delay(300);
            var r = await RequestAsync(new JsonObject { ["op"] = "pick-result", ["id"] = id });
            string? op = r?["op"]?.GetValue<string>();
            if (op == "pending") continue;
            if (op != "ok" || r!["apps"] is not JsonArray apps) return null;
            var picked = new List<PickedApp>();
            foreach (var node in apps)
            {
                if (node is not JsonObject a) continue;
                string Str(string k) => a[k] is JsonValue v && v.TryGetValue(out string? x) && x != null ? x : "";
                picked.Add(new PickedApp(Str("name"), Str("path"), Str("args"), Str("aumid"), Str("exe"), Str("stageEntry")));
            }
            return picked;
        }
    }
}

// An app Launchpad chose (CoreClient.PickAppsAsync): as a pin, its program, and what Stage Manager's list keeps for it.
internal sealed record PickedApp(string Name, string Path, string Args, string Aumid, string Exe, string StageEntry)
{
    public PinnedApp Pin => new(Name, Path, Args, Aumid);
}
