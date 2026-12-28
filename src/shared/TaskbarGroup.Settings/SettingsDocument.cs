using System.Collections.Immutable;
using System.Text;
using System.Text.Json;
using System.Text.Json.Serialization;

namespace TaskbarGroup.Settings;

public sealed record InteractionSettings(string ClickMode, int HoverOpenMs, int HoverCloseMs, int TimedLockMs, int AnimationMs)
{
    public static InteractionSettings CandidateDefaults { get; } = new("timed", 200, 350, 5000, 150);
}

public sealed record LabSettings(bool NestedGroups, bool GroupOverrides);
public sealed record AppSettings(string Id, string Name, string AppUserModelId);
public sealed record GroupIconSettings(
    string Mode,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Color = null,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? ImageFile = null,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Glyph = null,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] string? Emoji = null);
public sealed record GroupSettings(
    string Id, string Name, ImmutableArray<string> Children,
    bool BulkLaunchLocked, bool BulkCloseLocked, InteractionSettings? InteractionOverride,
    [property: JsonIgnore(Condition = JsonIgnoreCondition.WhenWritingNull)] GroupIconSettings? Icon = null);

public sealed record SettingsDocument(
    int SchemaVersion, string Revision, bool Enabled,
    InteractionSettings Interaction, LabSettings Labs,
    ImmutableArray<AppSettings> Apps, ImmutableArray<GroupSettings> Groups,
    ImmutableArray<string> RootOrder)
{
    public static SettingsDocument Empty { get; } = new(
        1, new string('0', 32), false, InteractionSettings.CandidateDefaults, new(false, false), [], [], []);
}

public static class SettingsFormat
{
    internal const int MaxBytes = 256 * 1024;
    private const int MaxItems = 256;
    private const int MaxDepth = 32;

    private static readonly UTF8Encoding Utf8 = new(false, true);
    private static readonly JsonSerializerOptions JsonOptions = new()
    {
        PropertyNamingPolicy = JsonNamingPolicy.CamelCase,
        UnmappedMemberHandling = JsonUnmappedMemberHandling.Disallow,
        AllowDuplicateProperties = false,
        RespectNullableAnnotations = true,
        RespectRequiredConstructorParameters = true,
        MaxDepth = 12,
        WriteIndented = true,
    };

    public static SettingsDocument Parse(ReadOnlySpan<byte> bytes)
    {
        Require(bytes.Length <= MaxBytes, "The settings file is too large.");
        try
        {
            var document = JsonSerializer.Deserialize<SettingsDocument>(bytes, JsonOptions)
                ?? throw new InvalidDataException("The settings document is empty.");
            Validate(document);
            return document;
        }
        catch (JsonException error)
        {
            throw new InvalidDataException("The settings file is not valid version 1 JSON.", error);
        }
    }

    public static byte[] Write(SettingsDocument document)
    {
        Validate(document);
        byte[] bytes = JsonSerializer.SerializeToUtf8Bytes(document, JsonOptions);
        Require(bytes.Length <= MaxBytes, "The settings file is too large.");
        return bytes;
    }

    public static void Validate(SettingsDocument document)
    {
        Require(document.SchemaVersion == 1, "The settings version is unsupported.");
        Require(IsId(document.Revision), "The revision is invalid.");
        ValidateInteraction(document.Interaction);
        Require(document.Labs is not null, "Lab settings are missing.");
        Require(!document.Apps.IsDefault && !document.Groups.IsDefault && !document.RootOrder.IsDefault,
            "An item collection is missing.");
        Require(document.Apps.Length <= MaxItems && document.Groups.Length <= MaxItems &&
            document.Apps.Length + document.Groups.Length <= MaxItems, "Too many items.");

        var allIds = new HashSet<string>(StringComparer.Ordinal);
        var identities = new HashSet<string>(StringComparer.Ordinal);
        var groups = new Dictionary<string, GroupSettings>(StringComparer.Ordinal);
        var labs = document.Labs!;
        foreach (var app in document.Apps)
        {
            if (app is null || !IsId(app.Id) || !allIds.Add(app.Id))
                throw new InvalidDataException("An app ID is invalid or duplicated.");
            Require(IsName(app.Name), "An app name is invalid.");
            Require(app.AppUserModelId is { Length: > 0 and <= 128 } && app.AppUserModelId.All(c => c is >= '!' and <= '~'),
                "The AppUserModelID must be 1–128 printable ASCII characters without spaces.");
            Require(identities.Add(app.AppUserModelId), "An app identity is duplicated.");
        }
        foreach (var group in document.Groups)
        {
            if (group is null || !IsId(group.Id) || !allIds.Add(group.Id))
                throw new InvalidDataException("A group ID is invalid or duplicated.");
            Require(IsName(group.Name), "A group name is invalid.");
            Require(!group.Children.IsDefault, "A group child list is missing.");
            if (group.InteractionOverride is not null)
                ValidateInteraction(group.InteractionOverride);
            if (group.Icon is not null)
                ValidateGroupIcon(group.Icon);
            groups.Add(group.Id, group);
        }

        var placed = new HashSet<string>(StringComparer.Ordinal);
        void CheckPlacement(ImmutableArray<string> ids, int depth)
        {
            Require(ids.Length <= allIds.Count && depth <= MaxDepth, "The item tree exceeds the supported size.");
            foreach (var id in ids)
            {
                Require(id is not null && allIds.Contains(id) && placed.Add(id), "An item reference is unknown, duplicated, or cyclic.");
                if (!groups.TryGetValue(id!, out var group))
                    continue;
                Require(depth == 0 || labs.NestedGroups, "Nested groups require the lab option.");
                if (group.Children.Length > 0)
                    CheckPlacement(group.Children, depth + 1);
            }
        }
        CheckPlacement(document.RootOrder, 0);
        Require(placed.Count == allIds.Count, "An item is unreachable or contains a cycle.");
    }

    private static void ValidateGroupIcon(GroupIconSettings icon)
    {
        switch (icon.Mode)
        {
            case "composite":
                Require(icon.Color is null && icon.ImageFile is null && icon.Glyph is null && icon.Emoji is null,
                    "Composite icon cannot set color, glyph, emoji, or imageFile.");
                break;
            case "solid":
                Require(icon.ImageFile is null && icon.Glyph is null && icon.Emoji is null && IsHexColor(icon.Color),
                    "Solid badge icon requires a #RRGGBB color.");
                break;
            case "glyph":
                Require(icon.ImageFile is null && icon.Emoji is null && IsHexColor(icon.Color) && IsSafeGlyphKey(icon.Glyph),
                    "Glyph icon requires a preset glyph key and #RRGGBB color.");
                break;
            case "emoji":
                Require(icon.Color is null && icon.Glyph is null && icon.ImageFile is null && IsSafeEmoji(icon.Emoji),
                    "Emoji icon requires a non-empty emoji string up to 32 UTF-8 bytes.");
                break;
            case "image":
                Require(icon.Color is null && icon.Glyph is null && icon.Emoji is null && IsSafeImageBasename(icon.ImageFile),
                    "Custom image icon requires a safe basename.");
                break;
            default:
                throw new InvalidDataException("The group icon mode is unsupported.");
        }
    }

    private static bool IsSafeEmoji(string? emoji)
    {
        if (emoji is null || !emoji.Any(c => c > ' ') || emoji.Any(c => c < ' ' || c == '\u007F'))
            return false;
        try
        {
            int bytes = Utf8.GetByteCount(emoji);
            return bytes is > 0 and <= 32;
        }
        catch (EncoderFallbackException)
        {
            return false;
        }
    }

    private static bool IsSafeGlyphKey(string? key) =>
        key is { Length: > 0 and <= 24 } &&
        key.All(c => c is (>= '0' and <= '9') or (>= 'a' and <= 'z') or '_' or '-');

    private static bool IsHexColor(string? color) =>
        color is { Length: 7 } && color[0] == '#' &&
        color[1..].All(c => c is (>= '0' and <= '9') or (>= 'a' and <= 'f') or (>= 'A' and <= 'F'));

    private static bool IsSafeImageBasename(string? name) =>
        name is { Length: > 0 and <= 64 } &&
        !name.Contains("..", StringComparison.Ordinal) &&
        name[0] != '.' &&
        name.All(c => c is (>= '0' and <= '9') or (>= 'a' and <= 'z') or (>= 'A' and <= 'Z') or '.' or '_' or '-');

    private static void ValidateInteraction(InteractionSettings? interaction)
    {
        Require(interaction is { ClickMode: "timed" or "toggle", HoverOpenMs: >= 0 and <= 5000,
            HoverCloseMs: >= 0 and <= 5000, TimedLockMs: >= 0 and <= 60000, AnimationMs: >= 0 and <= 2000 },
            "The interaction settings are out of range.");
    }

    private static bool IsId(string? id) =>
        id is { Length: 32 } && id.All(c => c is >= '0' and <= '9' or >= 'a' and <= 'f');

    private static bool IsName(string? name)
    {
        if (name is null || !name.Any(c => c > ' ') || name.Any(c => c < ' ' || c == '\u007F'))
            return false;
        try
        {
            return Utf8.GetByteCount(name) <= 128;
        }
        catch (EncoderFallbackException)
        {
            return false;
        }
    }

    private static void Require(bool condition, string message)
    {
        if (!condition)
            throw new InvalidDataException(message);
    }
}
