using System.Text;
using TaskbarGroup.Settings;

var fixture = File.ReadAllBytes(Path.Combine(AppContext.BaseDirectory, "groups.synthetic.json"));
var baseline = SettingsFormat.Parse(fixture);
var firstGroup = baseline.Groups[0];
var secondGroup = baseline.Groups[1];
var (appA, appB) = (baseline.Apps[0], baseline.Apps[1]);
Check(!firstGroup.BulkLaunchLocked && firstGroup.BulkCloseLocked, "bulk lock defaults");
Check(SettingsFormat.Write(SettingsFormat.Parse(SettingsFormat.Write(baseline)))
    .SequenceEqual(SettingsFormat.Write(baseline)), "fixture round-trip");

var moved = GroupEditing.Move(baseline, appB.Id, secondGroup.Id, 0);
Check(moved.Groups[0].Children.SequenceEqual([appA.Id]) &&
    moved.Groups[1].Children.SequenceEqual([appB.Id]), "move between groups");
var ungrouped = GroupEditing.Ungroup(moved, secondGroup.Id);
Check(ungrouped.RootOrder.SequenceEqual([firstGroup.Id, appB.Id]), "ungroup preserves child position");
var withEmoji = GroupEditing.SetGroupIcon(baseline, firstGroup.Id, new GroupIconSettings("emoji", null, null, null, "🚀"));
var withGlyph = GroupEditing.SetGroupIcon(withEmoji, secondGroup.Id, new GroupIconSettings("glyph", "#0078D4", null, "code", null));
var iconRoundTrip = SettingsFormat.Parse(SettingsFormat.Write(withGlyph));
Check(iconRoundTrip.Groups[0].Icon == new GroupIconSettings("emoji", null, null, null, "🚀") &&
    iconRoundTrip.Groups[1].Icon == new GroupIconSettings("glyph", "#0078D4", null, "code", null), "group emoji+glyph round-trip");
Reject(() => GroupEditing.SetGroupIcon(baseline, firstGroup.Id, new GroupIconSettings("emoji", null, null, null, "   ")), "blank emoji");
Reject(() => GroupEditing.SetGroupIcon(baseline, firstGroup.Id, new GroupIconSettings("glyph", "#0078D4", null, "BAD!")), "invalid glyph key");
Reject(() => GroupEditing.SetGroupIcon(baseline, firstGroup.Id, new GroupIconSettings("solid", "#ZZZZZZ", null)), "invalid hex color");
Reject(() => GroupEditing.SetGroupIcon(baseline, firstGroup.Id, new GroupIconSettings("image", null, "../evil.png")), "path traversal image");
var nested = GroupEditing.Move(baseline with { Labs = new(true, false) }, secondGroup.Id, firstGroup.Id, 2);
Reject(() => GroupEditing.Move(nested, firstGroup.Id, secondGroup.Id, 0), "nested cycle");
Reject(() => SettingsFormat.Validate(nested with { Labs = new(false, false) }), "disable labs without dropping nested data");
Reject(() => GroupEditing.AddApp(baseline, "Duplicate", appA.AppUserModelId), "duplicate app identity");
var text = Encoding.UTF8.GetString(fixture);
Reject(() => SettingsFormat.Parse(Encoding.UTF8.GetBytes(text.Replace("\"schemaVersion\": 1", "\"schemaVersion\": 2"))),
    "unknown schema");
Reject(() => SettingsFormat.Parse(Encoding.UTF8.GetBytes(text.Replace("\"enabled\":", "\"enabled\": false, \"enabled\":"))),
    "duplicate JSON property");
Reject(() => SettingsFormat.Parse(Encoding.UTF8.GetBytes(text + "\0")), "trailing NUL");

var temporary = Directory.CreateTempSubdirectory("tgx-managed-test-");
try
{
    var store = new SettingsStore(temporary.FullName);
    Check(!store.Load().Enabled, "missing settings start disabled");
    var saved = store.Save(baseline with { Revision = store.Load().Revision });
    var next = store.Save(GroupEditing.AddGroup(saved, "Additional synthetic group"));
    Check(next.Revision != saved.Revision && store.Load().Groups.Length == 3, "atomic replacement");
    Reject(() => store.Save(saved), "stale revision rejected");
    File.WriteAllText(Path.Combine(temporary.FullName, "settings", "settings.json"), "{");
    Reject(() => store.Load(), "corruption fails without automatically loading backup");
    var recovered = store.RecoverDisabled();
    Check(!recovered.Enabled && recovered.Groups.Length == 2 && recovered.Revision != saved.Revision,
        "validated backup recovery installs disabled snapshot");
    var exportPath = Path.Combine(temporary.FullName, "export-synthetic.json");
    store.ExportToPath(exportPath);
    Check(store.ResetDisabled().Groups.IsEmpty, "reset removes configured groups");
    var imported = store.ImportDisabledFromPath(exportPath);
    Check(!imported.Enabled && imported.Groups.Length == 2,
        "export/import round-trip installs validated disabled snapshot");
    var corruptExport = Path.Combine(temporary.FullName, "corrupt-export.json");
    File.WriteAllText(corruptExport, "{\"schemaVersion\": 999}");
    Reject(() => store.ImportDisabledFromPath(corruptExport), "corrupt import rejected");
}
finally
{
    temporary.Delete(recursive: true);
}

Console.WriteLine("Managed settings, editing, revisions, and recovery checks passed.");

static void Check(bool success, string description)
{
    if (!success)
        throw new InvalidOperationException(description);
}

static void Reject(Action action, string description)
{
    try
    {
        action();
    }
    catch (InvalidDataException)
    {
        return;
    }
    throw new InvalidOperationException($"Unexpectedly accepted: {description}");
}
