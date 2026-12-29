using System.Globalization;
using System.Runtime.InteropServices;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using TaskbarGroup.Settings;
using WinRT.Interop;

namespace TaskbarGroup.Manager;

internal sealed class ManagerWindow : Window
{
    private readonly SettingsStore store = SettingsStore.ForCurrentUser();
    private readonly StackPanel content = new() { Margin = new Thickness(24), Spacing = 14 };
    private readonly StackPanel editing = new() { Spacing = 14 };
    private readonly TextBlock status = new() { TextWrapping = TextWrapping.Wrap };
    private readonly ListView tree = new() { Height = 210, SelectionMode = ListViewSelectionMode.Single };
    private readonly ComboBox destination = new() { Header = "이동 대상", DisplayMemberPath = nameof(Destination.Name), MinWidth = 180 };
    private readonly TextBox newGroup = new() { Header = "새 그룹 이름", MinWidth = 200 };
    private readonly TextBox appName = new() { Header = "앱 표시 이름", MinWidth = 180 };
    private readonly TextBox appId = new() { Header = "AppUserModelID", MinWidth = 300 };
    private readonly TextBox groupName = new() { Header = "선택한 그룹 이름", IsEnabled = false, MinWidth = 240 };
    private readonly ComboBox iconMode = new() { Header = "아이콘 모드", ItemsSource = new[] { "composite", "emoji", "glyph", "image" }, MinWidth = 130 };
    private readonly TextBox iconValue = new() { Header = "이모지 / 아이콘 키 / 이미지 파일명", MinWidth = 220 };
    private readonly TextBox iconColor = new() { Header = "색상 (#RRGGBB)", MinWidth = 130 };
    private readonly CheckBox lockLaunch = new() { Content = "일괄 실행 잠금 (F03)" };
    private readonly CheckBox lockClose = new() { Content = "일괄 종료 잠금 (F03, 기본 켜짐)" };
    private readonly CheckBox hasOverride = new() { Content = "이 그룹에 별도 상호작용 타이밍 오버라이드 사용" };
    private readonly CheckBox enabled = new() { Content = "작업 표시줄 그룹 확장 활성화" };
    private readonly CheckBox nested = new() { Content = "실험실: 중첩 그룹 허용 (기본 꺼짐)" };
    private readonly CheckBox overrides = new() { Content = "실험실: 그룹별 상호작용 오버라이드 허용 (기본 꺼짐)" };
    private readonly InteractionFields globalInteraction = new();
    private readonly InteractionFields groupInteraction = new();
    private SettingsDocument? document;

    internal ManagerWindow()
    {
        Title = "Taskbar Group Extension 설정";
        Content = new ScrollViewer { Content = content };
        content.Children.Add(new TextBlock { Text = Title, FontSize = 24 });
        content.Children.Add(new TextBlock
        {
            Text = "설정은 %LOCALAPPDATA%\\TaskbarGroupExtension\\settings\\settings.json에 원자적으로 저장되어 실행 중인 작업 표시줄 확장에 즉시 반영됩니다. 이 창을 닫아도 확장은 독립 동작합니다.",
            TextWrapping = TextWrapping.Wrap,
        });
        content.Children.Add(Row(
            Button("새로고침", Load),
            Button("설정 내보내기...", ExportBackup),
            Button("설정 가져오기 (비활성)...", ImportBackup),
            Button("백업 복원 (비활성)", () => ConfirmRecoveryAsync(restore: true)),
            Button("초기화 (비활성)", () => ConfirmRecoveryAsync(restore: false))));
        content.Children.Add(status);
        content.Children.Add(editing);

        editing.Children.Add(new TextBlock { Text = "그룹 및 앱 구성", FontSize = 18 });
        editing.Children.Add(tree);
        editing.Children.Add(Row(newGroup, Button("그룹 추가", AddGroup)));
        editing.Children.Add(Row(appName, appId, Button("앱 등록", AddApp)));
        editing.Children.Add(Row(
            destination, Button("대상으로 이동", PlaceInDestination),
            Button("위로", () => Reorder(-1)), Button("아래로", () => Reorder(1))));
        editing.Children.Add(Row(Button("그룹 해제", Ungroup), Button("앱 제거", RemoveApp)));

        editing.Children.Add(new TextBlock { Text = "선택한 그룹 설정 (아이콘 · 일괄 잠금 · 오버라이드)", FontSize = 18 });
        editing.Children.Add(groupName);
        editing.Children.Add(Row(iconMode, iconValue, iconColor));
        editing.Children.Add(Row(lockLaunch, lockClose));
        editing.Children.Add(hasOverride);
        editing.Children.Add(groupInteraction.Panel);
        editing.Children.Add(Button("그룹 설정 저장", EditGroup));

        editing.Children.Add(new TextBlock { Text = "전역 설정 및 실험실 (F06 / F07)", FontSize = 18 });
        editing.Children.Add(enabled);
        editing.Children.Add(Row(nested, overrides));
        editing.Children.Add(globalInteraction.Panel);
        editing.Children.Add(Button("전역 설정 저장", SaveGlobals));

        tree.SelectionChanged += (_, _) => LoadGroupEditor();
        Load();
    }

    private void Load()
    {
        try
        {
            Refresh(store.Load(), (tree.SelectedItem as TreeItem)?.Id);
            status.Text = "설정을 불러왔습니다.";
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            document = null;
            editing.Visibility = Visibility.Collapsed;
            status.Text = "설정을 불러오지 못했습니다. 새로고침하거나 백업 복원/초기화를 사용해 주세요.";
        }
    }

    private void Refresh(SettingsDocument settings, string? selectedId)
    {
        document = settings;
        var apps = settings.Apps.ToDictionary(app => app.Id);
        var groups = settings.Groups.ToDictionary(group => group.Id);
        var items = new List<TreeItem>();
        var destinations = new List<Destination> { new(null, "작업 표시줄 루트") };
        void Append(IEnumerable<string> ids, string indent)
        {
            foreach (var id in ids)
            {
                if (groups.TryGetValue(id, out var group))
                {
                    items.Add(new TreeItem(id, $"{indent}[그룹] {group.Name} ({group.Children.Length})", true));
                    destinations.Add(new Destination(id, $"{indent}{group.Name}"));
                    Append(group.Children, indent + "    ");
                }
                else
                {
                    items.Add(new TreeItem(id, $"{indent}[앱] {apps[id].Name}", false));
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
        bool hasGroup = group is not null;
        groupName.IsEnabled = hasGroup;
        iconMode.IsEnabled = hasGroup;
        iconValue.IsEnabled = hasGroup;
        iconColor.IsEnabled = hasGroup;
        groupName.Text = group?.Name ?? "";
        var icon = group?.Icon;
        string mode = icon?.Mode ?? "composite";
        iconMode.SelectedItem = mode is "emoji" or "glyph" or "image" ? mode : "composite";
        iconValue.Text = mode switch
        {
            "emoji" => icon?.Emoji ?? "",
            "glyph" => icon?.Glyph ?? "folder",
            "image" => icon?.ImageFile ?? "",
            _ => "",
        };
        iconColor.Text = icon?.Color ?? "#0078D4";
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
            status.Text = "설정을 저장했습니다. 작업 표시줄 확장에 즉시 반영됩니다.";
        }
        catch (InvalidDataException error)
        {
            status.Text = error.Message;
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            status.Text = "설정을 저장하지 못했습니다. 새로고침 후 다시 시도해 주세요.";
        }
    }

    private void AddGroup() => Apply(settings => GroupEditing.AddGroup(settings, newGroup.Text));
    private void AddApp() => Apply(settings => GroupEditing.AddApp(settings, appName.Text, appId.Text));

    private void PlaceInDestination()
    {
        if (tree.SelectedItem is not TreeItem selection || destination.SelectedItem is not Destination target)
        {
            status.Text = "이동할 항목과 대상을 선택해 주세요.";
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
        string mode = iconMode.SelectedItem as string ?? "composite";
        GroupIconSettings? icon = mode switch
        {
            "emoji" => new GroupIconSettings("emoji", null, null, null, iconValue.Text.Trim()),
            "glyph" => new GroupIconSettings("glyph", iconColor.Text.Trim(), null, iconValue.Text.Trim(), null),
            "image" => new GroupIconSettings("image", null, iconValue.Text.Trim(), null, null),
            _ => null,
        };
        Apply(settings =>
        {
            var edited = GroupEditing.EditGroup(
                settings, selection.Id, groupName.Text,
                lockLaunch.IsChecked == true, lockClose.IsChecked == true,
                hasOverride.IsChecked == true ? groupInteraction.Read() : null);
            return GroupEditing.SetGroupIcon(edited, selection.Id, icon);
        }, selection.Id);
    }

    private void SaveGlobals() => Apply(settings => settings with
    {
        Enabled = enabled.IsChecked == true,
        Labs = new LabSettings(nested.IsChecked == true, overrides.IsChecked == true),
        Interaction = globalInteraction.Read(),
    }, (tree.SelectedItem as TreeItem)?.Id);

    private void ExportBackup()
    {
        var path = PickJsonFile(save: true, "taskbar-groups-backup.json");
        if (string.IsNullOrEmpty(path))
            return;
        try
        {
            store.ExportToPath(path);
            status.Text = "설정을 지정한 로컬 경로로 내보냈습니다.";
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            status.Text = $"내보내기에 실패했습니다: {error.Message}";
        }
    }

    private void ImportBackup()
    {
        var path = PickJsonFile(save: false, "");
        if (string.IsNullOrEmpty(path))
            return;
        try
        {
            Refresh(store.ImportDisabledFromPath(path), null);
            status.Text = "검증된 설정을 비활성 상태로 가져왔습니다. 확인 후 활성화를 켜 주세요.";
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            status.Text = $"가져오기에 실패했습니다: {error.Message}";
        }
    }

    private string? PickJsonFile(bool save, string defaultFileName)
    {
        var buffer = new char[1024];
        defaultFileName.CopyTo(0, buffer, 0, Math.Min(defaultFileName.Length, buffer.Length - 1));
        var ofn = new OpenFileName
        {
            lStructSize = Marshal.SizeOf<OpenFileName>(),
            hwndOwner = WindowNative.GetWindowHandle(this),
            lpstrFilter = "JSON Files (*.json)\0*.json\0All Files (*.*)\0*.*\0\0",
            lpstrFile = new string(buffer),
            nMaxFile = buffer.Length,
            lpstrDefExt = "json",
            Flags = save ? 0x00000802u : 0x00001800u,
        };
        bool ok = save ? GetSaveFileName(ref ofn) : GetOpenFileName(ref ofn);
        if (!ok || string.IsNullOrWhiteSpace(ofn.lpstrFile))
            return null;
        return ofn.lpstrFile.TrimEnd('\0');
    }

    private async Task ConfirmRecoveryAsync(bool restore)
    {
        var confirmation = new ContentDialog
        {
            XamlRoot = content.XamlRoot,
            Title = restore ? "이전 백업 설정을 복원할까요?" : "현재 설정을 초기화할까요?",
            Content = "현재 구성을 교체하며 안전을 위해 확장은 비활성 상태로 전환됩니다.",
            PrimaryButtonText = restore ? "복원" : "초기화",
            CloseButtonText = "취소",
            DefaultButton = ContentDialogButton.Close,
        };
        if (await confirmation.ShowAsync() != ContentDialogResult.Primary)
            return;
        try
        {
            Refresh(restore ? store.RecoverDisabled() : store.ResetDisabled(), null);
            status.Text = "복구가 완료되었습니다. 안전을 위해 확장은 비활성 상태입니다.";
        }
        catch (Exception error) when (IsSettingsError(error))
        {
            status.Text = "복구에 실패했습니다. 백업 파일이 없거나 유효하지 않습니다.";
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

    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct OpenFileName
    {
        public int lStructSize;
        public IntPtr hwndOwner;
        public IntPtr hInstance;
        public string lpstrFilter;
        public string? lpstrCustomFilter;
        public int nMaxCustFilter;
        public int nFilterIndex;
        public string lpstrFile;
        public int nMaxFile;
        public string? lpstrFileTitle;
        public int nMaxFileTitle;
        public string? lpstrInitialDir;
        public string? lpstrTitle;
        public uint Flags;
        public short nFileOffset;
        public short nFileExtension;
        public string lpstrDefExt;
        public IntPtr lCustData;
        public IntPtr lpfnHook;
        public string? lpTemplateName;
        public IntPtr pvReserved;
        public int dwReserved;
        public uint FlagsEx;
    }

    [DllImport("comdlg32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool GetOpenFileName(ref OpenFileName ofn);

    [DllImport("comdlg32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool GetSaveFileName(ref OpenFileName ofn);

    public sealed record TreeItem(string Id, string Name, bool IsGroup);
    public sealed record Destination(string? Id, string Name);

    private sealed class InteractionFields
    {
        private readonly ComboBox click = new() { Header = "클릭 모드", ItemsSource = new[] { "timed", "toggle" } };
        private readonly TextBox open = new() { Header = "호버 열림 (ms)" };
        private readonly TextBox close = new() { Header = "호버 닫힘 (ms)" };
        private readonly TextBox timed = new() { Header = "시간 잠금 (ms)" };
        private readonly TextBox animation = new() { Header = "애니메이션 (ms)" };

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
                ? value : throw new InvalidDataException("상호작용 시간은 0 이상의 정수(ms)로 입력해 주세요.");
    }
}
