using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using TaskbarGroup.Settings;

namespace TaskbarGroup.Manager;

internal sealed class ManagerWindow : Window
{
    private readonly SettingsStore store = SettingsStore.ForCurrentUser();
    private readonly StackPanel content = new() { Margin = new Thickness(20), Spacing = 12 };
    private readonly StackPanel editing = new() { Spacing = 12 };
    private readonly TextBlock status = new() { TextWrapping = TextWrapping.Wrap };
    private readonly ListView tree = new() { Height = 220, SelectionMode = ListViewSelectionMode.Single };
    private readonly ComboBox destination = new() { Header = "Destination", DisplayMemberPath = nameof(Destination.Name), MinWidth = 180 };
    private readonly TextBox newGroup = new() { Header = "New group name", MinWidth = 200 };
    private readonly TextBox appName = new() { Header = "App name", MinWidth = 200 };
    private readonly TextBox appId = new() { Header = "AppUserModelID", MinWidth = 320 };
    private readonly TextBox groupName = new() { Header = "Selected group name", IsEnabled = false, MinWidth = 240 };
    private readonly CheckBox lockLaunch = new() { Content = "Lock bulk launch" };
    private readonly CheckBox lockClose = new() { Content = "Lock bulk close" };
    private readonly CheckBox hasOverride = new() { Content = "Use custom interaction settings for this group" };
    private readonly CheckBox enabled = new() { Content = "Request native extension activation" };
    private readonly CheckBox nested = new() { Content = "Labs: Nested groups" };
    private readonly CheckBox overrides = new() { Content = "Labs: Group interaction overrides" };
    private readonly InteractionFields globalInteraction = new();
    private readonly InteractionFields groupInteraction = new();
    private SettingsDocument? document;

    internal ManagerWindow()
    {
        Title = "Taskbar Group Extension";
        Content = new ScrollViewer { Content = content };
        content.Children.Add(new TextBlock { Text = Title, FontSize = 24 });
        content.Children.Add(new TextBlock
        {
            Text = "Settings are saved locally. Integration with the Windows taskbar is not connected in this build.",
            TextWrapping = TextWrapping.Wrap,
        });
        content.Children.Add(Row(
            Button("Reload", Load),
            Button("Restore backup (disabled)", () => ConfirmRecoveryAsync(restore: true)),
            Button("Reset settings (disabled)", () => ConfirmRecoveryAsync(restore: false))));
        content.Children.Add(status);
        content.Children.Add(editing);
        editing.Children.Add(new TextBlock { Text = "Groups and apps", FontSize = 20 });
        editing.Children.Add(tree);
        editing.Children.Add(Row(newGroup, Button("Create group", AddGroup)));
        editing.Children.Add(Row(appName, appId, Button("Register app", AddApp)));
        editing.Children.Add(Row(
            destination, Button("Move to destination", PlaceInDestination),
            Button("Move up", () => Reorder(-1)), Button("Move down", () => Reorder(1))));
        editing.Children.Add(Row(Button("Ungroup", Ungroup), Button("Remove app", RemoveApp)));
        editing.Children.Add(new TextBlock { Text = "Selected group settings", FontSize = 20 });
        editing.Children.Add(groupName);
        editing.Children.Add(Row(lockLaunch, lockClose));
        editing.Children.Add(hasOverride);
        editing.Children.Add(groupInteraction.Panel);
        editing.Children.Add(Button("Save group settings", EditGroup));
        editing.Children.Add(new TextBlock { Text = "Global settings", FontSize = 20 });
        editing.Children.Add(enabled);
        editing.Children.Add(Row(nested, overrides));
        editing.Children.Add(globalInteraction.Panel);
        editing.Children.Add(Button("Save global settings", SaveGlobals));
        tree.SelectionChanged += (_, _) => LoadGroupEditor();
        Load();
    }

    private void Load()
    {
        try
        {
            Refresh(store.Load(), (tree.SelectedItem as TreeItem)?.Id);
            status.Text = "Settings loaded.";
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            document = null;
            editing.Visibility = Visibility.Collapsed;
            status.Text = "Settings could not be loaded. Reload or use a disabled recovery option.";
        }
    }

    private void Refresh(SettingsDocument settings, string? selectedId)
    {
        document = settings;
        var apps = settings.Apps.ToDictionary(app => app.Id);
        var groups = settings.Groups.ToDictionary(group => group.Id);
        var items = new List<TreeItem>();
        var destinations = new List<Destination> { new(null, "Taskbar root") };
        void Append(IEnumerable<string> ids, string indent)
        {
            foreach (var id in ids)
            {
                if (groups.TryGetValue(id, out var group))
                {
                    items.Add(new TreeItem(id, $"{indent}Group: {group.Name}", true));
                    destinations.Add(new Destination(id, $"{indent}{group.Name}"));
                    Append(group.Children, indent + "    ");
                }
                else
                {
                    items.Add(new TreeItem(id, $"{indent}App: {apps[id].Name}", false));
                }
            }
        }
        Append(settings.RootOrder, "");
        tree.DisplayMemberPath = nameof(TreeItem.Name);
        tree.ItemsSource = items;
        tree.SelectedItem = items.Find(item => item.Id == selectedId);
        destination.ItemsSource = destinations;
        destination.SelectedIndex = 0;
        enabled.IsChecked = settings.Enabled;
        nested.IsChecked = settings.Labs.NestedGroups;
        overrides.IsChecked = settings.Labs.GroupOverrides;
        globalInteraction.Load(settings.Interaction);
        LoadGroupEditor();
        editing.Visibility = Visibility.Visible;
    }

    private void LoadGroupEditor()
    {
        var selected = tree.SelectedItem as TreeItem;
        var group = document?.Groups.FirstOrDefault(group => group.Id == selected?.Id);
        groupName.IsEnabled = group is not null;
        groupName.Text = group?.Name ?? "";
        lockLaunch.IsChecked = group?.BulkLaunchLocked ?? false;
        lockClose.IsChecked = group?.BulkCloseLocked ?? true;
        hasOverride.IsChecked = group?.InteractionOverride is not null;
        groupInteraction.Load(group?.InteractionOverride ?? document?.Interaction ?? InteractionSettings.CandidateDefaults);
    }

    private void Apply(Func<SettingsDocument, SettingsDocument> edit, string? selectedId = null)
    {
        if (document is null)
            return;
        try
        {
            var updated = store.Save(edit(document));
            Refresh(updated, selectedId);
            status.Text = "Settings saved.";
        }
        catch (InvalidDataException error)
        {
            status.Text = error.Message;
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            status.Text = "Settings could not be saved. Reload the current settings and try again.";
        }
    }

    private void AddGroup() => Apply(settings => GroupEditing.AddGroup(settings, newGroup.Text));
    private void AddApp() => Apply(settings => GroupEditing.AddApp(settings, appName.Text, appId.Text));

    private void PlaceInDestination()
    {
        if (tree.SelectedItem is not TreeItem selection || destination.SelectedItem is not Destination target)
        {
            status.Text = "Select an item and its destination.";
            return;
        }
        Apply(settings =>
        {
            var siblings = GroupEditing.GetChildren(settings, target.Id);
            int index = siblings.Length - (siblings.Contains(selection.Id) ? 1 : 0);
            return GroupEditing.Move(settings, selection.Id, target.Id, index);
        }, selection.Id);
    }

    private void Reorder(int offset)
    {
        if (tree.SelectedItem is not TreeItem selection || document is null)
            return;
        string? parent = GroupEditing.GetParent(document, selection.Id);
        var siblings = GroupEditing.GetChildren(document, parent);
        int index = siblings.IndexOf(selection.Id) + offset;
        if (index >= 0 && index < siblings.Length)
            Apply(settings => GroupEditing.Move(settings, selection.Id, parent, index), selection.Id);
    }

    private void Ungroup()
    {
        if (tree.SelectedItem is TreeItem { IsGroup: true } selection)
            Apply(settings => GroupEditing.Ungroup(settings, selection.Id));
    }

    private void RemoveApp()
    {
        if (tree.SelectedItem is TreeItem { IsGroup: false } selection)
            Apply(settings => GroupEditing.RemoveApp(settings, selection.Id));
    }

    private void EditGroup()
    {
        if (tree.SelectedItem is not TreeItem { IsGroup: true } selection)
            return;
        Apply(settings => GroupEditing.EditGroup(
            settings, selection.Id, groupName.Text,
            lockLaunch.IsChecked == true, lockClose.IsChecked == true,
            hasOverride.IsChecked == true ? groupInteraction.Read() : null), selection.Id);
    }

    private void SaveGlobals() => Apply(settings => settings with
    {
        Enabled = enabled.IsChecked == true,
        Labs = new LabSettings(nested.IsChecked == true, overrides.IsChecked == true),
        Interaction = globalInteraction.Read(),
    }, (tree.SelectedItem as TreeItem)?.Id);

    private async Task ConfirmRecoveryAsync(bool restore)
    {
        var confirmation = new ContentDialog
        {
            XamlRoot = content.XamlRoot,
            Title = restore ? "Restore previous settings?" : "Reset current settings?",
            Content = "This replaces the current configuration and leaves the extension disabled.",
            PrimaryButtonText = restore ? "Restore" : "Reset",
            CloseButtonText = "Cancel",
            DefaultButton = ContentDialogButton.Close,
        };
        if (await confirmation.ShowAsync() != ContentDialogResult.Primary)
            return;
        try
        {
            Refresh(restore ? store.RecoverDisabled() : store.ResetDisabled(), null);
            status.Text = "Settings recovered. Activation is off.";
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            status.Text = "Recovery failed. The backup may be missing or invalid.";
        }
    }

    private static bool IsSettingsError(Exception error) =>
        error is IOException or UnauthorizedAccessException or InvalidDataException;

    private static StackPanel Row(params UIElement[] elements)
    {
        var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
        foreach (var element in elements)
            row.Children.Add(element);
        return row;
    }

    private static Button Button(string label, Action action)
    {
        var button = new Button { Content = label, VerticalAlignment = VerticalAlignment.Bottom };
        button.Click += (_, _) => action();
        return button;
    }

    private static Button Button(string label, Func<Task> action)
    {
        var button = new Button { Content = label, VerticalAlignment = VerticalAlignment.Bottom };
        button.Click += async (_, _) =>
        {
            button.IsEnabled = false;
            try { await action(); }
            finally { button.IsEnabled = true; }
        };
        return button;
    }

    public sealed record TreeItem(string Id, string Name, bool IsGroup);
    public sealed record Destination(string? Id, string Name);

    private sealed class InteractionFields
    {
        private readonly ComboBox click = new() { Header = "Click mode", ItemsSource = new[] { "timed", "toggle" } };
        private readonly TextBox open = new() { Header = "Hover open (ms)" };
        private readonly TextBox close = new() { Header = "Hover close (ms)" };
        private readonly TextBox timed = new() { Header = "Timed lock (ms)" };
        private readonly TextBox animation = new() { Header = "Animation (ms)" };

        internal InteractionFields() => Panel = Row(click, open, close, timed, animation);

        internal StackPanel Panel { get; }

        internal void Load(InteractionSettings settings)
        {
            click.SelectedItem = settings.ClickMode;
            open.Text = settings.HoverOpenMs.ToString(CultureInfo.InvariantCulture);
            close.Text = settings.HoverCloseMs.ToString(CultureInfo.InvariantCulture);
            timed.Text = settings.TimedLockMs.ToString(CultureInfo.InvariantCulture);
            animation.Text = settings.AnimationMs.ToString(CultureInfo.InvariantCulture);
        }

        internal InteractionSettings Read() => new(
            click.SelectedItem as string ?? "timed", ReadMilliseconds(open), ReadMilliseconds(close),
            ReadMilliseconds(timed), ReadMilliseconds(animation));

        private static int ReadMilliseconds(TextBox box) =>
            int.TryParse(box.Text, NumberStyles.None, CultureInfo.InvariantCulture, out int value)
                ? value : throw new InvalidDataException("Enter interaction times as whole milliseconds.");
    }
}
