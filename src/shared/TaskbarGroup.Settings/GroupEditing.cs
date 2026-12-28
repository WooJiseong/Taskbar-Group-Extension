using System.Collections.Immutable;

namespace TaskbarGroup.Settings;

public static class GroupEditing
{
    public static SettingsDocument AddApp(SettingsDocument document, string name, string appUserModelId)
    {
        var app = new AppSettings(NewId(), name.Trim(), appUserModelId.Trim());
        return Validated(document with { Apps = document.Apps.Add(app), RootOrder = document.RootOrder.Add(app.Id) });
    }

    public static SettingsDocument AddGroup(SettingsDocument document, string name)
    {
        var group = new GroupSettings(NewId(), name.Trim(), [], false, true, null);
        return Validated(document with { Groups = document.Groups.Add(group), RootOrder = document.RootOrder.Add(group.Id) });
    }

    public static SettingsDocument EditGroup(
        SettingsDocument document, string id, string name, bool launchLocked, bool closeLocked,
        InteractionSettings? interactionOverride)
    {
        var group = document.Groups.Single(group => group.Id == id);
        var updated = group with
        {
            Name = name.Trim(),
            BulkLaunchLocked = launchLocked,
            BulkCloseLocked = closeLocked,
            InteractionOverride = interactionOverride,
        };
        return Validated(document with { Groups = document.Groups.Replace(group, updated) });
    }

    public static SettingsDocument SetGroupIcon(SettingsDocument document, string id, GroupIconSettings? icon)
    {
        var group = document.Groups.Single(group => group.Id == id);
        var normalized = icon is { Mode: "composite" } ? null : icon;
        var updated = group with { Icon = normalized };
        return Validated(document with { Groups = document.Groups.Replace(group, updated) });
    }

    // Index is relative to the destination after removing the source item.
    public static SettingsDocument Move(SettingsDocument document, string id, string? parentId, int index)
    {
        string? previousParent = GetParent(document, id);
        var source = GetChildren(document, previousParent).Remove(id);
        var detached = SetChildren(document, previousParent, source);
        var destination = GetChildren(detached, parentId);
        if (index < 0 || index > destination.Length)
            throw new InvalidDataException("The destination index is invalid.");
        return Validated(SetChildren(detached, parentId, destination.Insert(index, id)));
    }

    public static SettingsDocument Ungroup(SettingsDocument document, string id)
    {
        string? parentId = GetParent(document, id);
        var siblings = GetChildren(document, parentId);
        var group = document.Groups.Single(group => group.Id == id);
        var restored = siblings.Remove(id).InsertRange(siblings.IndexOf(id), group.Children);
        return Validated(SetChildren(document, parentId, restored) with { Groups = document.Groups.Remove(group) });
    }

    public static SettingsDocument RemoveApp(SettingsDocument document, string id)
    {
        string? parentId = GetParent(document, id);
        var app = document.Apps.Single(app => app.Id == id);
        var updated = SetChildren(document, parentId, GetChildren(document, parentId).Remove(id));
        return Validated(updated with { Apps = updated.Apps.Remove(app) });
    }

    public static string? GetParent(SettingsDocument document, string id)
    {
        if (document.RootOrder.Contains(id))
            return null;
        return document.Groups.FirstOrDefault(group => group.Children.Contains(id))?.Id
            ?? throw new InvalidDataException("The selected item no longer exists.");
    }

    public static ImmutableArray<string> GetChildren(SettingsDocument document, string? parentId) =>
        parentId is null
            ? document.RootOrder
            : document.Groups.FirstOrDefault(group => group.Id == parentId)?.Children
                ?? throw new InvalidDataException("The destination group no longer exists.");

    private static SettingsDocument SetChildren(SettingsDocument document, string? parentId, ImmutableArray<string> children)
    {
        if (parentId is null)
            return document with { RootOrder = children };
        var group = document.Groups.Single(group => group.Id == parentId);
        return document with { Groups = document.Groups.Replace(group, group with { Children = children }) };
    }

    private static string NewId() => Guid.NewGuid().ToString("N");

    private static SettingsDocument Validated(SettingsDocument document)
    {
        SettingsFormat.Validate(document);
        return document;
    }
}
