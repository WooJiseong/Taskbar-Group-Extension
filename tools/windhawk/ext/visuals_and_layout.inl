// Taskbar button visuals/styling, inline layout planning, overlay positioning, and state sync.
// Included inside taskbar-group-extension.wh.cpp anonymous namespace.

struct FluentGlyphPreset {
    const char* key;
    PCWSTR glyph;
    PCWSTR tooltip;
};

constexpr FluentGlyphPreset kFluentGlyphPresets[] = {
    {"folder",    L"\uE8B7", L"\ud3f4\ub354"},
    {"work",      L"\uE821", L"\uc5c5\ubb34"},
    {"code",      L"\uE943", L"\uac1c\ubc1c"},
    {"terminal",  L"\uE756", L"\ud130\ubbf8\ub110"},
    {"web",       L"\uE774", L"\uc6f9"},
    {"chat",      L"\uE8BD", L"\uc18c\ud1b5"},
    {"docs",      L"\uE8A5", L"\ubb38\uc11c"},
    {"media",     L"\uE768", L"\ubbf8\ub514\uc5b4"},
    {"music",     L"\uE8D6", L"\uc74c\uc545"},
    {"game",      L"\uE7FC", L"\uac8c\uc784"},
    {"star",      L"\uE734", L"\uc990\uaca8\ucc3e\uae30"},
    {"tools",     L"\uE90F", L"\ub3c4\uad6c"},
    {"home",      L"\uE80F", L"\ud648"},
    {"heart",     L"\uEB51", L"\uc88b\uc544\uc694"},
    {"cloud",     L"\uE753", L"\ud074\ub77c\uc6b0\ub4dc"},
    {"camera",    L"\uE722", L"\uce74\uba54\ub77c"},
    {"shop",      L"\uE7BF", L"\uc1fc\ud551"},
    {"calendar",  L"\uE787", L"\uc77c\uc815"},
    {"mail",      L"\uE715", L"\uba54\uc77c"},
    {"lock",      L"\uE72E", L"\ubcf4\uc548"},
    {"bolt",      L"\uE945", L"\ube60\ub978 \uc2e4\ud589"},
    {"pin",       L"\uE718", L"\uace0\uc815"},
    {"book",      L"\uE82D", L"\ud559\uc2b5"},
    {"headphone", L"\uE7F6", L"\uc624\ub514\uc624"},
};

struct EmojiPreset {
    const char* id;
    const char* utf8;
    PCWSTR wide;
};

constexpr EmojiPreset kEmojiPresets[] = {
    {"folder",  "\xF0\x9F\x93\x81", L"\U0001F4C1"},
    {"work",    "\xF0\x9F\x92\xBC", L"\U0001F4BC"},
    {"laptop",  "\xF0\x9F\x92\xBB", L"\U0001F4BB"},
    {"globe",   "\xF0\x9F\x8C\x90", L"\U0001F310"},
    {"chat",    "\xF0\x9F\x92\xAC", L"\U0001F4AC"},
    {"memo",    "\xF0\x9F\x93\x9D", L"\U0001F4DD"},
    {"music",   "\xF0\x9F\x8E\xB5", L"\U0001F3B5"},
    {"game",    "\xF0\x9F\x8E\xAE", L"\U0001F3AE"},
    {"star",    "\xE2\xAD\x90",     L"\u2B50"},
    {"fire",    "\xF0\x9F\x94\xA5", L"\U0001F525"},
    {"rocket",  "\xF0\x9F\x9A\x80", L"\U0001F680"},
    {"pin",     "\xF0\x9F\x93\x8C", L"\U0001F4CC"},
    {"palette", "\xF0\x9F\x8E\xA8", L"\U0001F3A8"},
    {"gear",    "\xE2\x9A\x99\xEF\xB8\x8F", L"\u2699\uFE0F"},
    {"books",   "\xF0\x9F\x93\x9A", L"\U0001F4DA"},
    {"camera",  "\xF0\x9F\x93\xB7", L"\U0001F4F7"},
    {"cart",    "\xF0\x9F\x9B\x92", L"\U0001F6D2"},
    {"heart",   "\xE2\x9D\xA4\xEF\xB8\x8F", L"\u2764\uFE0F"},
    {"brain",   "\xF0\x9F\xA7\xA0", L"\U0001F9E0"},
    {"movie",   "\xF0\x9F\x8E\xAC", L"\U0001F3AC"},
    {"audio",   "\xF0\x9F\x8E\xA7", L"\U0001F3A7"},
    {"bolt",    "\xE2\x9A\xA1",     L"\u26A1"},
    {"home",    "\xF0\x9F\x8F\xA0", L"\U0001F3E0"},
    {"tag",     "\xF0\x9F\x94\x96", L"\U0001F516"},
};

struct FluentColorSwatch {
    const char* name;
    PCWSTR tooltip;
    const char* hex;
};

constexpr FluentColorSwatch kFluentColorSwatches[] = {
    {"blue",   L"\ube14\ub8e8",     "#0078D4"},
    {"teal",   L"\ud2f8",           "#0099BC"},
    {"green",  L"\uadf8\ub9b0",     "#107C10"},
    {"amber",  L"\uc570\ubc84",     "#CA8A04"},
    {"orange", L"\uc624\ub80c\uc9c0","#CA5010"},
    {"red",    L"\ub808\ub4dc",     "#D13438"},
    {"purple", L"\ud37c\ud50c",     "#8764B8"},
    {"slate",  L"\uc2ac\ub808\uc774\ud2b8", "#5C5C5C"},
};

PCWSTR ResolveFluentGlyphChar(std::string_view key) {
    for (const auto& preset : kFluentGlyphPresets) {
        if (key == preset.key) {
            return preset.glyph;
        }
    }
    return L"\uE8B7";  // Folder fallback
}

void TriggerWindowsEmojiPanel() {
    INPUT inputs[4]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_LWIN;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = VK_OEM_PERIOD;
    inputs[2].type = INPUT_KEYBOARD;
    inputs[2].ki.wVk = VK_OEM_PERIOD;
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].type = INPUT_KEYBOARD;
    inputs[3].ki.wVk = VK_LWIN;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, inputs, sizeof(INPUT));
}

void Presentation::ClearVisuals() {
    if (!frame) {
        group_visuals.clear();
        dormant_visuals.clear();
        return;
    }
    auto children = frame.Children();
    for (auto& [id, gv] : group_visuals) {
        if (gv.button) {
            if (gv.enter_registered) {
                gv.button.RemoveHandler(UIElement::PointerEnteredEvent(), gv.enter_handler);
                gv.enter_registered = false;
            }
            if (gv.click_token) {
                gv.button.Click(gv.click_token);
                gv.click_token = {};
            }
            if (gv.context_token) {
                gv.button.ContextRequested(gv.context_token);
                gv.context_token = {};
            }
            std::uint32_t index{};
            if (children.IndexOf(gv.button, index)) {
                children.RemoveAt(index);
            }
        }
        if (gv.tray) {
            std::uint32_t index{};
            if (children.IndexOf(gv.tray, index)) {
                children.RemoveAt(index);
            }
        }
        if (gv.tray_divider) {
            std::uint32_t index{};
            if (children.IndexOf(gv.tray_divider, index)) {
                children.RemoveAt(index);
            }
        }
        if (gv.scroll_left_btn) {
            if (gv.scroll_left_token) { gv.scroll_left_btn.Click(gv.scroll_left_token); }
            std::uint32_t index{};
            if (children.IndexOf(gv.scroll_left_btn, index)) { children.RemoveAt(index); }
        }
        if (gv.scroll_right_btn) {
            if (gv.scroll_right_token) { gv.scroll_right_btn.Click(gv.scroll_right_token); }
            std::uint32_t index{};
            if (children.IndexOf(gv.scroll_right_btn, index)) { children.RemoveAt(index); }
        }
    }
    group_visuals.clear();

    for (auto& [id, dv] : dormant_visuals) {
        if (dv.button) {
            if (dv.click_token) {
                dv.button.Click(dv.click_token);
                dv.click_token = {};
            }
            std::uint32_t index{};
            if (children.IndexOf(dv.button, index)) {
                children.RemoveAt(index);
            }
        }
    }
    dormant_visuals.clear();
}

bool Presentation::IsDarkTaskbar() const {
    try {
        return frame && frame.ActualTheme() == ElementTheme::Dark;
    } catch (...) {
        return false;
    }
}

void Presentation::StyleTaskbarButton(const Button& btn, bool active_tint) const {
    const bool dark = IsDarkTaskbar();
    btn.MinWidth(0);
    btn.MinHeight(0);
    btn.Padding({0, 0, 0, 0});
    btn.BorderThickness({0, 0, 0, 0});
    btn.BorderBrush(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0x00, 0x00, 0x00)));
    btn.CornerRadius({4, 4, 4, 4});
    btn.HorizontalContentAlignment(HorizontalAlignment::Stretch);
    btn.VerticalContentAlignment(VerticalAlignment::Stretch);
    btn.Foreground(SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0xE4, 0x00, 0x00, 0x00)));
    if (active_tint) {
        btn.Background(SolidColorBrush(dark
            ? winrt::Windows::UI::ColorHelper::FromArgb(0x16, 0xFF, 0xFF, 0xFF)
            : winrt::Windows::UI::ColorHelper::FromArgb(0x12, 0x00, 0x00, 0x00)));
    } else {
        btn.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0x00, 0x00, 0x00)));
    }
}

void Presentation::SyncGroupVisuals() {
    // Diff-based visual sync: reuse existing Group/Dormant Button instances in place
    // so live reorders never destroy buttons, lose TranslateTransforms, or flicker
    // hidden member icons for a frame!
    auto children = frame ? frame.Children() : UIElementCollection{nullptr};

    std::set<std::string_view> valid_group_ids;
    for (const auto& group : settings.groups) {
        valid_group_ids.insert(group.id);
    }
    for (auto it = group_visuals.begin(); it != group_visuals.end(); ) {
        if (valid_group_ids.contains(it->first)) {
            ++it;
            continue;
        }
        auto& gv = it->second;
        if (gv.button) {
            if (gv.enter_registered) {
                gv.button.RemoveHandler(UIElement::PointerEnteredEvent(), gv.enter_handler);
            }
            if (gv.click_token) {
                gv.button.Click(gv.click_token);
            }
            if (gv.context_token) {
                gv.button.ContextRequested(gv.context_token);
            }
            if (children) {
                std::uint32_t idx{};
                if (children.IndexOf(gv.button, idx)) {
                    children.RemoveAt(idx);
                }
            }
        }
        if (children && gv.tray) {
            std::uint32_t idx{};
            if (children.IndexOf(gv.tray, idx)) {
                children.RemoveAt(idx);
            }
        }
        if (children && gv.tray_divider) {
            std::uint32_t idx{};
            if (children.IndexOf(gv.tray_divider, idx)) {
                children.RemoveAt(idx);
            }
        }
        if (gv.scroll_left_btn) {
            if (gv.scroll_left_token) { gv.scroll_left_btn.Click(gv.scroll_left_token); }
            std::uint32_t idx{};
            if (children && children.IndexOf(gv.scroll_left_btn, idx)) { children.RemoveAt(idx); }
        }
        if (gv.scroll_right_btn) {
            if (gv.scroll_right_token) { gv.scroll_right_btn.Click(gv.scroll_right_token); }
            std::uint32_t idx{};
            if (children && children.IndexOf(gv.scroll_right_btn, idx)) { children.RemoveAt(idx); }
        }
        it = group_visuals.erase(it);
    }

    for (const auto& group : settings.groups) {
        if (const auto existing = group_visuals.find(group.id); existing != group_visuals.end()) {
            auto& gv = existing->second;
            AutomationProperties::SetName(gv.button, Utf8ToWide(group.name));
            ToolTipService::SetToolTip(gv.button, box_value(Utf8ToWide(group.name)));
            continue;
        }

        GroupVisual gv;
        gv.group_id = group.id;

        // Unified Fluent capsule tray & 1px vertical separator behind expanded [group + members].
        gv.tray = Border();
        gv.tray.CornerRadius({7, 7, 7, 7});
        gv.tray.BorderThickness({1, 1, 1, 1});
        gv.tray.IsHitTestVisible(false);
        gv.tray.HorizontalAlignment(HorizontalAlignment::Left);
        gv.tray.VerticalAlignment(VerticalAlignment::Top);
        gv.tray.Visibility(Visibility::Collapsed);
        Canvas::SetZIndex(gv.tray, 0);

        gv.tray_divider = Border();
        gv.tray_divider.Width(1);
        gv.tray_divider.Height(18);
        gv.tray_divider.CornerRadius({0.5, 0.5, 0.5, 0.5});
        gv.tray_divider.IsHitTestVisible(false);
        gv.tray_divider.HorizontalAlignment(HorizontalAlignment::Left);
        gv.tray_divider.VerticalAlignment(VerticalAlignment::Top);
        gv.tray_divider.Visibility(Visibility::Collapsed);
        Canvas::SetZIndex(gv.tray_divider, 0);

        gv.button = Button();
        AutomationProperties::SetAutomationId(gv.button, L"TaskbarGroupButton:" + Utf8ToWide(group.id));
        AutomationProperties::SetName(gv.button, Utf8ToWide(group.name));
        AutomationProperties::SetItemStatus(gv.button, L"Idle");
        ToolTipService::SetToolTip(gv.button, box_value(Utf8ToWide(group.name)));
        Grid content_grid;
        content_grid.HorizontalAlignment(HorizontalAlignment::Stretch);
        content_grid.VerticalAlignment(VerticalAlignment::Stretch);

        gv.icon_image = Image();
        gv.icon_image.Width(32);
        gv.icon_image.Height(32);
        gv.icon_image.Stretch(Stretch::Uniform);
        gv.icon_image.HorizontalAlignment(HorizontalAlignment::Center);
        gv.icon_image.VerticalAlignment(VerticalAlignment::Center);
        content_grid.Children().Append(gv.icon_image);

        gv.glyph_icon = FontIcon();
        gv.glyph_icon.FontFamily(FontFamily(L"Segoe Fluent Icons"));
        gv.glyph_icon.FontSize(21.0);
        gv.glyph_icon.HorizontalAlignment(HorizontalAlignment::Center);
        gv.glyph_icon.VerticalAlignment(VerticalAlignment::Center);
        gv.glyph_icon.Visibility(Visibility::Collapsed);
        content_grid.Children().Append(gv.glyph_icon);

        gv.emoji_text = TextBlock();
        AutomationProperties::SetAutomationId(gv.emoji_text, L"TaskbarGroupEmojiText:" + Utf8ToWide(group.id));
        gv.emoji_text.FontFamily(FontFamily(L"Segoe UI Emoji"));
        gv.emoji_text.FontSize(22.0);
        gv.emoji_text.IsColorFontEnabled(true);
        gv.emoji_text.HorizontalAlignment(HorizontalAlignment::Center);
        gv.emoji_text.VerticalAlignment(VerticalAlignment::Center);
        gv.emoji_text.Visibility(Visibility::Collapsed);
        content_grid.Children().Append(gv.emoji_text);

        gv.indicator = Border();
        gv.indicator.Height(3);
        gv.indicator.Width(6);
        gv.indicator.CornerRadius({1.5, 1.5, 1.5, 1.5});
        gv.indicator.HorizontalAlignment(HorizontalAlignment::Center);
        gv.indicator.VerticalAlignment(VerticalAlignment::Bottom);
        gv.indicator.Margin({0, 0, 0, 2});
        gv.indicator.Visibility(Visibility::Collapsed);
        content_grid.Children().Append(gv.indicator);

        // F02: Small top-right notification/attention dot (NO summed count on group icon).
        gv.badge_dot = Border();
        AutomationProperties::SetAutomationId(gv.badge_dot, L"TaskbarGroupBadgeDot:" + Utf8ToWide(group.id));
        gv.badge_dot.Width(8);
        gv.badge_dot.Height(8);
        gv.badge_dot.CornerRadius({4, 4, 4, 4});
        gv.badge_dot.BorderThickness({1, 1, 1, 1});
        gv.badge_dot.HorizontalAlignment(HorizontalAlignment::Right);
        gv.badge_dot.VerticalAlignment(VerticalAlignment::Top);
        gv.badge_dot.Margin({0, 5, 5, 0});
        gv.badge_dot.IsHitTestVisible(false);
        gv.badge_dot.Visibility(Visibility::Collapsed);
        content_grid.Children().Append(gv.badge_dot);

        // F05: Compact left/right group-internal scroll buttons (shown only on taskbar width overflow).
        const auto make_scroll_btn = [&](PCWSTR auto_id, PCWSTR glyph, int delta) {
            Button sb;
            AutomationProperties::SetAutomationId(sb, auto_id);
            sb.Width(kExpandedScrollButtonWidth);
            sb.Height(28);
            sb.MinWidth(0);
            sb.MinHeight(0);
            sb.Padding({0, 0, 0, 0});
            sb.CornerRadius({4, 4, 4, 4});
            sb.BorderThickness({0, 0, 0, 0});
            sb.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0)));
            sb.HorizontalAlignment(HorizontalAlignment::Left);
            sb.VerticalAlignment(VerticalAlignment::Top);
            sb.Visibility(Visibility::Collapsed);
            Canvas::SetZIndex(sb, 2);
            FontIcon fi;
            fi.FontFamily(FontFamily(L"Segoe Fluent Icons"));
            fi.Glyph(glyph);
            fi.FontSize(10.0);
            sb.Content(fi);
            return sb;
        };
        const std::string gid_scroll = group.id;
        gv.scroll_left_btn = make_scroll_btn(
            (L"TaskbarGroupScrollLeft:" + Utf8ToWide(group.id)).c_str(), L"\uE76B", -1);
        gv.scroll_left_token = gv.scroll_left_btn.Click([this, gid_scroll](const auto&, const auto&) {
            ScrollExpandedGroup(gid_scroll, -1);
        });
        gv.scroll_right_btn = make_scroll_btn(
            (L"TaskbarGroupScrollRight:" + Utf8ToWide(group.id)).c_str(), L"\uE76C", +1);
        gv.scroll_right_token = gv.scroll_right_btn.Click([this, gid_scroll](const auto&, const auto&) {
            ScrollExpandedGroup(gid_scroll, +1);
        });

        StyleTaskbarButton(gv.button, false);
        gv.button.Content(content_grid);
        gv.button.HorizontalAlignment(HorizontalAlignment::Left);
        gv.button.VerticalAlignment(VerticalAlignment::Top);
        gv.button.Visibility(Visibility::Collapsed);
        Canvas::SetZIndex(gv.button, 1);

        // Unified Fluent Flyout context menu (C01/C04/F01): opens cleanly above the
        // taskbar button and swaps in-place to Rename / Notion 2-Tab Icon Picker with zero
        // MenuFlyout XAML-Island click-swallowing or popup close/reopen race!
        const std::string gid = group.id;
        gv.context_token = gv.button.ContextRequested([this, gid](const UIElement&, const ContextRequestedEventArgs& args) {
            args.Handled(true);
            if (!running || restoring || pending_restore) {
                return;
            }
            ShowGroupMenuFlyout(gid);
        });

        gv.click_token = gv.button.Click([this, gid](const auto&, const auto&) {
            try {
                if (running && !restoring && !pending_restore && interaction &&
                    !drag_controller.Active() &&
                    (last_drag_end == Clock::time_point{} ||
                     Clock::now() - last_drag_end >= Milliseconds{220})) {
                    // Normal click (pointer never moved past drag threshold): clear pre-drag tracking cleanly.
                    drag_tracking = false;
                    drag_press_slot.reset();
                    drag_base_slots.clear();
                    UpdateRenderingLoop();
                    interaction->Click(gid, Clock::now());
                    Update();
                }
            } catch (...) {
                QueueRestore(*this);
            }
        });
        gv.enter_handler = box_value(PointerEventHandler([this, gid](const auto&, const PointerRoutedEventArgs& args) {
            try {
                HandlePointer(args, gid);
            } catch (...) {
                QueueRestore(*this);
            }
        }));
        gv.button.AddHandler(UIElement::PointerEnteredEvent(), gv.enter_handler, true);
        gv.enter_registered = true;

        // Insert tray & divider immediately BEFORE repeater at ZIndex=0 so they render
        // ON TOP of TaskbarFrame's background yet BEHIND native TaskListButtons and Group buttons!
        std::uint32_t repeater_idx{};
        if (children && repeater && children.IndexOf(repeater, repeater_idx)) {
            children.InsertAt(repeater_idx, gv.tray);
            children.InsertAt(repeater_idx + 1, gv.tray_divider);
        } else {
            frame.Children().Append(gv.tray);
            frame.Children().Append(gv.tray_divider);
        }
        frame.Children().Append(gv.button);
        frame.Children().Append(gv.scroll_left_btn);
        frame.Children().Append(gv.scroll_right_btn);
        group_visuals.emplace(group.id, std::move(gv));
    }

    std::set<std::string_view> valid_app_ids;
    for (const auto& app : settings.apps) {
        valid_app_ids.insert(app.id);
    }
    for (auto it = dormant_visuals.begin(); it != dormant_visuals.end(); ) {
        if (valid_app_ids.contains(it->first)) {
            ++it;
            continue;
        }
        auto& dv = it->second;
        if (dv.button) {
            if (dv.click_token) {
                dv.button.Click(dv.click_token);
            }
            if (children) {
                std::uint32_t idx{};
                if (children.IndexOf(dv.button, idx)) {
                    children.RemoveAt(idx);
                }
            }
        }
        it = dormant_visuals.erase(it);
    }

    for (const auto& app : settings.apps) {
        if (const auto existing = dormant_visuals.find(app.id); existing != dormant_visuals.end()) {
            auto& dv = existing->second;
            dv.app_key = app.app_user_model_id;
            AutomationProperties::SetName(dv.button, L"Open " + Utf8ToWide(app.name));
            if (dv.label) {
                dv.label.Text(CompactLabel(app.name, L"App"));
            }
            continue;
        }
        DormantVisual dv;
        dv.app_id = app.id;
        dv.app_key = app.app_user_model_id;
        dv.button = Button();
        AutomationProperties::SetAutomationId(dv.button, L"TaskbarGroupDormant:" + Utf8ToWide(app.id));
        AutomationProperties::SetName(dv.button, L"Open " + Utf8ToWide(app.name));
        StyleTaskbarButton(dv.button, false);
        Grid dgrid;
        dgrid.HorizontalAlignment(HorizontalAlignment::Stretch);
        dgrid.VerticalAlignment(VerticalAlignment::Stretch);
        dv.icon_image = Image();
        dv.icon_image.Width(21);
        dv.icon_image.Height(21);
        dv.icon_image.Stretch(Stretch::Uniform);
        dv.icon_image.Opacity(0.88);
        dv.icon_image.HorizontalAlignment(HorizontalAlignment::Center);
        dv.icon_image.VerticalAlignment(VerticalAlignment::Center);
        dv.icon_image.Visibility(Visibility::Collapsed);
        dgrid.Children().Append(dv.icon_image);
        dv.label = TextBlock();
        dv.label.Text(CompactLabel(app.name, L"App"));
        dv.label.FontSize(11.0);
        dv.label.HorizontalAlignment(HorizontalAlignment::Center);
        dv.label.VerticalAlignment(VerticalAlignment::Center);
        dgrid.Children().Append(dv.label);
        dv.button.Content(dgrid);
        dv.button.HorizontalAlignment(HorizontalAlignment::Left);
        dv.button.VerticalAlignment(VerticalAlignment::Top);
        dv.button.Visibility(Visibility::Collapsed);
        Canvas::SetZIndex(dv.button, 1);

        const std::string aid = app.id;
        const std::string aumid = app.app_user_model_id;
        dv.click_token = dv.button.Click([this, aid, aumid](const auto&, const auto&) {
            try {
                const auto it = dormant_visuals.find(aid);
                if (!running || restoring || pending_restore || it == dormant_visuals.end()) {
                    return;
                }
                const auto now = Clock::now();
                if (now - it->second.last_launch >= Milliseconds{1000}) {
                    it->second.last_launch = now;
                    LaunchAppByAumid(aumid);
                }
            } catch (...) {
                OutputDebugStringA("TGExt: dormant button click failed");
            }
        });

        frame.Children().Append(dv.button);
        dormant_visuals.emplace(app.id, std::move(dv));
    }

    RefreshVisualIcons();
}

UIElement Presentation::BuildRenamePanel(const std::string& group_id, const Flyout& flyout, TextBox& out_box) {
    const auto g_it = std::ranges::find(settings.groups, group_id, &ConfiguredGroup::id);
    const std::string current_name = g_it != settings.groups.end() ? g_it->name : std::string{};

    StackPanel panel;
    panel.Spacing(8);
    panel.MinWidth(230);

    TextBlock title;
    title.Text(L"\uadf8\ub8f9 \uc774\ub984 \ubcc0\uacbd");
    title.FontSize(13.0);
    title.FontWeight(winrt::Windows::UI::Text::FontWeights::SemiBold());
    panel.Children().Append(title);

    StackPanel row;
    row.Orientation(Orientation::Horizontal);
    row.Spacing(6);

    TextBox box;
    AutomationProperties::SetAutomationId(box, L"TaskbarGroupRenameBox");
    box.Text(Utf8ToWide(current_name));
    box.PlaceholderText(L"\uadf8\ub8f9 \uc774\ub984");
    box.MaxLength(64);
    box.Width(172);
    row.Children().Append(box);

    Button save_btn;
    AutomationProperties::SetAutomationId(save_btn, L"TaskbarGroupRenameSave");
    save_btn.Content(box_value(L"\uc800\uc7a5"));
    row.Children().Append(save_btn);
    panel.Children().Append(row);

    const auto commit = [gid = group_id, box, flyout]() {
        const std::string trimmed = WideToUtf8(box.Text());
        if (!trimmed.empty()) {
            SubmitGroupRenameMutation(gid, trimmed);
        }
        try { flyout.Hide(); } catch (...) {}
    };

    save_btn.Click([commit](const auto&, const auto&) { commit(); });
    box.KeyDown([commit, flyout](const auto&, const KeyRoutedEventArgs& args) {
        if (args.Key() == winrt::Windows::System::VirtualKey::Enter) {
            args.Handled(true);
            commit();
        } else if (args.Key() == winrt::Windows::System::VirtualKey::Escape) {
            args.Handled(true);
            try { flyout.Hide(); } catch (...) {}
        }
    });

    out_box = box;
    return panel;
}

UIElement Presentation::BuildIconPickerPanel(const std::string& group_id, const Flyout& flyout) {
    const auto g_it = std::ranges::find(settings.groups, group_id, &ConfiguredGroup::id);
    const GroupIcon current_icon = g_it != settings.groups.end() ? g_it->icon : GroupIcon{};
    const bool dark = IsDarkTaskbar();

    auto chosen_glyph = std::make_shared<std::string>(
        current_icon.mode == GroupIconMode::glyph && !current_icon.glyph.empty()
            ? current_icon.glyph
            : std::string("folder"));
    auto chosen_color = std::make_shared<std::string>(
        (current_icon.mode == GroupIconMode::glyph || current_icon.mode == GroupIconMode::solid) &&
        !current_icon.color.empty()
            ? current_icon.color
            : std::string("#0078D4"));

    StackPanel root;
    root.Spacing(10);
    root.Width(272);

    // Notion-style top tab header: [ 이모지 ] [ 아이콘 ]  ...  [ 초기화 ]
    Grid header;
    ColumnDefinition col_tabs;
    col_tabs.Width(GridLengthHelper::FromValueAndType(1.0, GridUnitType::Star));
    ColumnDefinition col_reset;
    col_reset.Width(GridLengthHelper::Auto());
    header.ColumnDefinitions().Append(col_tabs);
    header.ColumnDefinitions().Append(col_reset);

    StackPanel tabs;
    tabs.Orientation(Orientation::Horizontal);
    tabs.Spacing(4);

    Button emoji_tab_btn;
    AutomationProperties::SetAutomationId(emoji_tab_btn, L"TaskbarGroupTabEmoji");
    emoji_tab_btn.Content(box_value(L"\uc774\ubaa8\uc9c0"));
    emoji_tab_btn.Padding({10, 4, 10, 6});
    emoji_tab_btn.FontSize(13.0);
    emoji_tab_btn.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0)));
    emoji_tab_btn.CornerRadius({0, 0, 0, 0});

    Button icons_tab_btn;
    AutomationProperties::SetAutomationId(icons_tab_btn, L"TaskbarGroupTabIcons");
    icons_tab_btn.Content(box_value(L"\uc544\uc774\ucf58"));
    icons_tab_btn.Padding({10, 4, 10, 6});
    icons_tab_btn.FontSize(13.0);
    icons_tab_btn.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0)));
    icons_tab_btn.CornerRadius({0, 0, 0, 0});

    tabs.Children().Append(emoji_tab_btn);
    tabs.Children().Append(icons_tab_btn);
    Grid::SetColumn(tabs, 0);
    header.Children().Append(tabs);

    Button reset_btn;
    AutomationProperties::SetAutomationId(reset_btn, L"TaskbarGroupPickerResetComposite");
    reset_btn.Content(box_value(L"\uae30\ubcf8 2\u00d72"));
    reset_btn.FontSize(11.5);
    reset_btn.Padding({8, 4, 8, 4});
    reset_btn.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0)));
    reset_btn.BorderThickness({0, 0, 0, 0});
    reset_btn.Click([gid = group_id, flyout](const auto&, const auto&) {
        SubmitGroupIconMutation(gid, GroupIcon{GroupIconMode::composite, "", "", "", ""});
        try { flyout.Hide(); } catch (...) {}
    });
    Grid::SetColumn(reset_btn, 1);
    header.Children().Append(reset_btn);
    root.Children().Append(header);

    // --- TAB 1: Windows Native Emoji Panel (Win+. input + 6x4 curated color emojis) ---
    StackPanel emoji_panel;
    emoji_panel.Spacing(8);

    StackPanel emoji_input_row;
    emoji_input_row.Orientation(Orientation::Horizontal);
    emoji_input_row.Spacing(6);

    TextBox emoji_box;
    AutomationProperties::SetAutomationId(emoji_box, L"TaskbarGroupEmojiBox");
    emoji_box.PlaceholderText(L"Win + . \uc73c\ub85c \uc774\ubaa8\uc9c0 \uc785\ub825");
    emoji_box.Width(174);
    emoji_box.FontFamily(FontFamily(L"Segoe UI Emoji"));
    emoji_box.FontSize(14.0);
    emoji_box.MaxLength(12);
    if (current_icon.mode == GroupIconMode::emoji) {
        emoji_box.Text(Utf8ToWide(current_icon.emoji));
    }
    emoji_input_row.Children().Append(emoji_box);

    Button win_dot_btn;
    AutomationProperties::SetAutomationId(win_dot_btn, L"TaskbarGroupWinEmojiBtn");
    win_dot_btn.Content(box_value(L"Win+."));
    ToolTipService::SetToolTip(win_dot_btn, box_value(L"Windows \uc774\ubaa8\uc9c0 \ud328\ub110 \uc5f4\uae30"));
    win_dot_btn.FontSize(11.5);
    win_dot_btn.Padding({8, 5, 8, 5});
    win_dot_btn.Click([emoji_box](const auto&, const auto&) {
        try {
            emoji_box.Text(L"");
            emoji_box.Focus(FocusState::Programmatic);
            TriggerWindowsEmojiPanel();
        } catch (...) {}
    });
    emoji_input_row.Children().Append(win_dot_btn);
    emoji_panel.Children().Append(emoji_input_row);

    const auto commit_emoji_text = [gid = group_id, emoji_box]() {
        std::string utf8 = WideToUtf8(emoji_box.Text());
        while (!utf8.empty() && (utf8.front() == ' ' || utf8.front() == '\t')) utf8.erase(utf8.begin());
        while (!utf8.empty() && (utf8.back() == ' ' || utf8.back() == '\t')) utf8.pop_back();
        if (!utf8.empty() && utf8.size() <= 32) {
            SubmitGroupIconMutation(gid, GroupIcon{GroupIconMode::emoji, "", "", "", utf8});
        }
    };
    emoji_box.TextChanged([commit_emoji_text](const auto&, const auto&) { commit_emoji_text(); });
    emoji_box.KeyDown([commit_emoji_text, flyout](const auto&, const KeyRoutedEventArgs& args) {
        if (args.Key() == winrt::Windows::System::VirtualKey::Enter) {
            args.Handled(true);
            commit_emoji_text();
            try { flyout.Hide(); } catch (...) {}
        }
    });

    StackPanel emoji_grid;
    emoji_grid.Spacing(4);
    for (int r = 0; r < 4; ++r) {
        StackPanel row;
        row.Orientation(Orientation::Horizontal);
        row.Spacing(4);
        for (int c = 0; c < 6; ++c) {
            const auto& ep = kEmojiPresets[r * 6 + c];
            Button eb;
            AutomationProperties::SetAutomationId(eb, L"TaskbarGroupEmojiBtn:" + Utf8ToWide(ep.id));
            eb.Width(42);
            eb.Height(36);
            eb.Padding({0, 0, 0, 0});
            eb.CornerRadius({6, 6, 6, 6});
            eb.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0)));
            eb.BorderThickness({0, 0, 0, 0});
            TextBlock et;
            et.Text(ep.wide);
            et.FontFamily(FontFamily(L"Segoe UI Emoji"));
            et.FontSize(20.0);
            et.IsColorFontEnabled(true);
            et.HorizontalAlignment(HorizontalAlignment::Center);
            et.VerticalAlignment(VerticalAlignment::Center);
            eb.Content(et);
            const std::string emoji_utf8(ep.utf8);
            eb.Click([gid = group_id, emoji_utf8, flyout](const auto&, const auto&) {
                SubmitGroupIconMutation(gid, GroupIcon{GroupIconMode::emoji, "", "", "", emoji_utf8});
                try { flyout.Hide(); } catch (...) {}
            });
            row.Children().Append(eb);
        }
        emoji_grid.Children().Append(row);
    }
    emoji_panel.Children().Append(emoji_grid);
    root.Children().Append(emoji_panel);

    // --- TAB 2: Pure Colored Windows 11 Segoe Fluent Icons (Notion Icons tab style, NO heavy box!) ---
    StackPanel icons_panel;
    icons_panel.Spacing(10);

    auto make_color_brush = [](std::string_view hex) {
        std::uint8_t cr = 0x00, cg = 0x78, cb = 0xD4;
        ParseHexRgb(hex, cr, cg, cb);
        return SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0xFF, cr, cg, cb));
    };
    auto icon_glyph_controls = std::make_shared<std::vector<FontIcon>>();
    const auto initial_brush = make_color_brush(*chosen_color);

    StackPanel glyph_grid;
    glyph_grid.Spacing(4);
    for (int r = 0; r < 4; ++r) {
        StackPanel row;
        row.Orientation(Orientation::Horizontal);
        row.Spacing(4);
        for (int c = 0; c < 6; ++c) {
            const auto& preset = kFluentGlyphPresets[r * 6 + c];
            Button tile_btn;
            AutomationProperties::SetAutomationId(tile_btn, L"TaskbarGroupGlyphBtn:" + Utf8ToWide(preset.key));
            ToolTipService::SetToolTip(tile_btn, box_value(preset.tooltip));
            tile_btn.Width(42);
            tile_btn.Height(36);
            tile_btn.Padding({0, 0, 0, 0});
            tile_btn.CornerRadius({6, 6, 6, 6});
            tile_btn.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0)));
            tile_btn.BorderThickness({0, 0, 0, 0});

            FontIcon fi;
            fi.FontFamily(FontFamily(L"Segoe Fluent Icons"));
            fi.Glyph(preset.glyph);
            fi.FontSize(19.0);
            fi.Foreground(initial_brush);
            tile_btn.Content(fi);
            icon_glyph_controls->push_back(fi);

            const std::string key(preset.key);
            tile_btn.Click([gid = group_id, key, chosen_glyph, chosen_color](const auto&, const auto&) {
                *chosen_glyph = key;
                SubmitGroupIconMutation(gid, GroupIcon{GroupIconMode::glyph, *chosen_color, "", key, ""});
            });
            row.Children().Append(tile_btn);
        }
        glyph_grid.Children().Append(row);
    }
    icons_panel.Children().Append(glyph_grid);

    StackPanel swatch_row;
    swatch_row.Orientation(Orientation::Horizontal);
    swatch_row.Spacing(8);
    swatch_row.HorizontalAlignment(HorizontalAlignment::Center);
    for (const auto& sw : kFluentColorSwatches) {
        Button sw_btn;
        AutomationProperties::SetAutomationId(sw_btn, L"TaskbarGroupColorBtn:" + Utf8ToWide(sw.name));
        ToolTipService::SetToolTip(sw_btn, box_value(sw.tooltip));
        sw_btn.Width(22);
        sw_btn.Height(22);
        sw_btn.MinWidth(0);
        sw_btn.MinHeight(0);
        sw_btn.Padding({0, 0, 0, 0});
        sw_btn.CornerRadius({11, 11, 11, 11});
        sw_btn.Background(make_color_brush(sw.hex));
        sw_btn.BorderThickness({1, 1, 1, 1});
        sw_btn.BorderBrush(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x40, 0xFF, 0xFF, 0xFF)));
        const std::string hex(sw.hex);
        sw_btn.Click([gid = group_id, hex, chosen_glyph, chosen_color, icon_glyph_controls, make_color_brush](
            const auto&, const auto&) {
            *chosen_color = hex;
            const auto b = make_color_brush(hex);
            for (const auto& fi : *icon_glyph_controls) {
                fi.Foreground(b);
            }
            SubmitGroupIconMutation(gid, GroupIcon{GroupIconMode::glyph, hex, "", *chosen_glyph, ""});
        });
        swatch_row.Children().Append(sw_btn);
    }
    icons_panel.Children().Append(swatch_row);
    root.Children().Append(icons_panel);

    // Tab switching helper
    const auto active_underline = SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0x00, 0x78, 0xD4));
    const auto inactive_underline = SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0));
    const auto active_fg = SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0x11, 0x11, 0x11));
    const auto inactive_fg = SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x99, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x88, 0x00, 0x00, 0x00));

    const auto select_tab = [=](bool show_emoji) {
        emoji_panel.Visibility(show_emoji ? Visibility::Visible : Visibility::Collapsed);
        icons_panel.Visibility(show_emoji ? Visibility::Collapsed : Visibility::Visible);
        emoji_tab_btn.BorderThickness({0, 0, 0, show_emoji ? 2.0 : 0.0});
        emoji_tab_btn.BorderBrush(show_emoji ? active_underline : inactive_underline);
        emoji_tab_btn.Foreground(show_emoji ? active_fg : inactive_fg);
        emoji_tab_btn.FontWeight(show_emoji
            ? winrt::Windows::UI::Text::FontWeights::SemiBold()
            : winrt::Windows::UI::Text::FontWeights::Normal());
        icons_tab_btn.BorderThickness({0, 0, 0, show_emoji ? 0.0 : 2.0});
        icons_tab_btn.BorderBrush(show_emoji ? inactive_underline : active_underline);
        icons_tab_btn.Foreground(show_emoji ? inactive_fg : active_fg);
        icons_tab_btn.FontWeight(show_emoji
            ? winrt::Windows::UI::Text::FontWeights::Normal()
            : winrt::Windows::UI::Text::FontWeights::SemiBold());
    };
    emoji_tab_btn.Click([select_tab](const auto&, const auto&) { select_tab(true); });
    icons_tab_btn.Click([select_tab](const auto&, const auto&) { select_tab(false); });
    select_tab(current_icon.mode != GroupIconMode::glyph && current_icon.mode != GroupIconMode::solid);

    // Subtle footer for custom image file import
    Button custom_btn;
    custom_btn.Content(box_value(L"\ucee4\uc2a4\ud140 \uc774\ubbf8\uc9c0 \ud30c\uc77c \uc120\ud0dd..."));
    custom_btn.FontSize(11.5);
    custom_btn.HorizontalAlignment(HorizontalAlignment::Stretch);
    custom_btn.Click([gid = group_id, flyout](const auto&, const auto&) {
        try { flyout.Hide(); } catch (...) {}
        LaunchCustomIconPicker(gid);
    });
    root.Children().Append(custom_btn);
    return root;
}

void Presentation::ShowGroupMenuFlyout(const std::string& group_id) {
    const auto gv_it = group_visuals.find(group_id);
    const auto g_it = std::ranges::find(settings.groups, group_id, &ConfiguredGroup::id);
    if (gv_it == group_visuals.end() || !gv_it->second.button || g_it == settings.groups.end()) {
        return;
    }
    if (active_editor_flyout) {
        try { active_editor_flyout.Hide(); } catch (...) {}
        active_editor_flyout = nullptr;
        editor_flyout_open = false;
    }

    const bool dark = IsDarkTaskbar();
    Flyout flyout;
    flyout.Placement(FlyoutPlacementMode::Top);
    try { flyout.ShouldConstrainToRootBounds(false); } catch (...) {}

    const auto fg_brush = SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0xE4, 0x00, 0x00, 0x00));
    const auto transparent = SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0, 0, 0));

    auto make_row = [&](PCWSTR auto_id, PCWSTR glyph, const std::wstring& text, bool bold, PCWSTR tooltip) {
        Button btn;
        AutomationProperties::SetAutomationId(btn, auto_id);
        AutomationProperties::SetName(btn, text);
        if (tooltip && *tooltip) {
            ToolTipService::SetToolTip(btn, box_value(tooltip));
        }
        btn.HorizontalAlignment(HorizontalAlignment::Stretch);
        btn.HorizontalContentAlignment(HorizontalAlignment::Left);
        btn.MinWidth(164);
        btn.MinHeight(32);
        btn.Padding({10, 6, 12, 6});
        btn.CornerRadius({4, 4, 4, 4});
        btn.Background(transparent);
        btn.BorderThickness({0, 0, 0, 0});
        btn.Foreground(fg_brush);

        StackPanel row;
        row.Orientation(Orientation::Horizontal);
        row.Spacing(10);
        row.VerticalAlignment(VerticalAlignment::Center);

        FontIcon fi;
        fi.FontFamily(FontFamily(L"Segoe Fluent Icons"));
        fi.Glyph(glyph);
        fi.FontSize(14.0);
        fi.Foreground(fg_brush);
        fi.VerticalAlignment(VerticalAlignment::Center);
        row.Children().Append(fi);

        TextBlock tb;
        tb.Text(text);
        tb.FontSize(13.5);
        if (bold) {
            tb.FontWeight(winrt::Windows::UI::Text::FontWeights::SemiBold());
        }
        tb.Foreground(fg_brush);
        tb.VerticalAlignment(VerticalAlignment::Center);
        row.Children().Append(tb);

        btn.Content(row);
        return btn;
    };

    StackPanel menu;
    menu.Spacing(2);
    menu.Margin({-8, -4, -8, -4});

    const std::wstring header_text = Utf8ToWide(g_it->name) + L" (" +
        std::to_wstring(g_it->children.size()) + L")";
    Button rename_btn = make_row(
        L"TaskbarGroupMenuRename",
        L"\uE70F",
        header_text,
        true,
        L"\ud074\ub9ad\ud558\uc5ec \uadf8\ub8f9 \uc774\ub984 \ubcc0\uacbd");
    rename_btn.Click([this, gid = group_id, flyout](const auto&, const auto&) {
        if (!running || restoring || pending_restore) return;
        TextBox box{nullptr};
        flyout.Content(BuildRenamePanel(gid, flyout, box));
        if (box) {
            try {
                box.Focus(FocusState::Programmatic);
                box.SelectAll();
            } catch (...) {}
        }
    });
    menu.Children().Append(rename_btn);

    Button icon_btn = make_row(
        L"TaskbarGroupMenuIconGlyphPicker",
        L"\uE790",
        L"\uc544\uc774\ucf58 \uc124\uc815",
        false,
        nullptr);
    icon_btn.Click([this, gid = group_id, flyout](const auto&, const auto&) {
        if (!running || restoring || pending_restore) return;
        flyout.Content(BuildIconPickerPanel(gid, flyout));
    });
    menu.Children().Append(icon_btn);

    Border sep_bulk;
    sep_bulk.Height(1);
    sep_bulk.Margin({6, 3, 6, 3});
    sep_bulk.Background(SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x22, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x1E, 0x00, 0x00, 0x00)));
    menu.Children().Append(sep_bulk);

    // F03/F04: Bulk Launch (default unlocked) & Bulk Close (default locked) with separated lock toggle buttons!
    auto make_bulk_row = [&](PCWSTR action_id, PCWSTR lock_id, PCWSTR action_glyph, const std::wstring& label,
                             bool initial_locked, BulkAction action_kind) {
        Grid row_grid;
        ColumnDefinition c_act;
        c_act.Width(GridLengthHelper::FromValueAndType(1.0, GridUnitType::Star));
        ColumnDefinition c_lock;
        c_lock.Width(GridLengthHelper::Auto());
        row_grid.ColumnDefinitions().Append(c_act);
        row_grid.ColumnDefinitions().Append(c_lock);

        auto locked_state = std::make_shared<bool>(initial_locked);

        Button act_btn = make_row(action_id, action_glyph, label, false, nullptr);
        act_btn.MinWidth(132);
        Button lock_btn;
        AutomationProperties::SetAutomationId(lock_btn, lock_id);
        lock_btn.Width(32);
        lock_btn.Height(32);
        lock_btn.MinWidth(0);
        lock_btn.MinHeight(0);
        lock_btn.Padding({0, 0, 0, 0});
        lock_btn.CornerRadius({4, 4, 4, 4});
        lock_btn.Background(transparent);
        lock_btn.BorderThickness({0, 0, 0, 0});

        FontIcon lock_icon;
        lock_icon.FontFamily(FontFamily(L"Segoe Fluent Icons"));
        lock_icon.FontSize(13.0);
        lock_btn.Content(lock_icon);

        const auto refresh_lock_ui = [=]() {
            const bool is_locked = *locked_state;
            lock_icon.Glyph(is_locked ? L"\uE72E" : L"\uE785");  // Lock / Unlock
            lock_icon.Foreground(SolidColorBrush(is_locked
                ? (dark ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0xB9, 0x00)
                        : winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xB3, 0x62, 0x00))
                : (dark ? winrt::Windows::UI::ColorHelper::FromArgb(0xAA, 0xFF, 0xFF, 0xFF)
                        : winrt::Windows::UI::ColorHelper::FromArgb(0x99, 0x00, 0x00, 0x00))));
            act_btn.Opacity(is_locked ? 0.48 : 1.0);
            AutomationProperties::SetItemStatus(lock_btn, is_locked ? L"Locked" : L"Unlocked");
            ToolTipService::SetToolTip(lock_btn, box_value(is_locked
                ? L"\uc7a0\uae08 \ud574\uc81c (\ub3d9\uc791 \uc2e4\ud589 \uc548 \ud568)"
                : L"\uc7a0\uadf8\uae30 (\ub3d9\uc791 \uc2e4\ud589 \uc548 \ud568)"));
        };
        refresh_lock_ui();

        act_btn.Click([this, gid = group_id, flyout, locked_state, action_kind](const auto&, const auto&) {
            if (*locked_state || !running || restoring || pending_restore) {
                return;  // Locked: strictly no-op (F03)
            }
            try { flyout.Hide(); } catch (...) {}
            ExecuteGroupBulkAction(gid, action_kind);
        });
        lock_btn.Click([gid = group_id, locked_state, action_kind, refresh_lock_ui](const auto&, const auto&) {
            *locked_state = !(*locked_state);
            refresh_lock_ui();
            // Strictly toggle & persist lock without executing launch/close (F03).
            if (action_kind == BulkAction::launch) {
                SubmitGroupBulkLockMutation(gid, *locked_state, std::nullopt);
            } else {
                SubmitGroupBulkLockMutation(gid, std::nullopt, *locked_state);
            }
        });

        Grid::SetColumn(act_btn, 0);
        Grid::SetColumn(lock_btn, 1);
        row_grid.Children().Append(act_btn);
        row_grid.Children().Append(lock_btn);
        return row_grid;
    };

    menu.Children().Append(make_bulk_row(
        L"TaskbarGroupMenuBulkLaunch",
        L"TaskbarGroupMenuBulkLaunchLock",
        L"\uE768",  // Play
        L"\ubaa8\ub450 \uc2e4\ud589",
        g_it->bulk_launch_locked,
        BulkAction::launch));

    menu.Children().Append(make_bulk_row(
        L"TaskbarGroupMenuBulkClose",
        L"TaskbarGroupMenuBulkCloseLock",
        L"\uE711",  // Cancel/Close
        L"\ubaa8\ub450 \uc885\ub8cc",
        g_it->bulk_close_locked,
        BulkAction::close));

    Border sep;
    sep.Height(1);
    sep.Margin({6, 3, 6, 3});
    sep.Background(SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x22, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x1E, 0x00, 0x00, 0x00)));
    menu.Children().Append(sep);

    Button new_btn = make_row(
        L"TaskbarGroupMenuNewEmpty",
        L"\uE710",
        L"\uc0c8 \ube48 \uadf8\ub8f9",
        false,
        nullptr);
    new_btn.Click([flyout](const auto&, const auto&) {
        try { flyout.Hide(); } catch (...) {}
        SubmitSettingsMutation(PendingMutation::Kind::add_empty_group);
    });
    menu.Children().Append(new_btn);

    Button ungroup_btn = make_row(
        L"TaskbarGroupMenuUngroup",
        L"\uE8A7",
        L"\uadf8\ub8f9 \ud574\uc81c",
        false,
        nullptr);
    ungroup_btn.Click([gid = group_id, flyout](const auto&, const auto&) {
        try { flyout.Hide(); } catch (...) {}
        SubmitSettingsMutation(PendingMutation::Kind::ungroup, gid);
    });
    menu.Children().Append(ungroup_btn);

    Border sep_settings;
    sep_settings.Height(1);
    sep_settings.Margin({6, 3, 6, 3});
    sep_settings.Background(SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x22, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x1E, 0x00, 0x00, 0x00)));
    menu.Children().Append(sep_settings);

    Button settings_btn = make_row(
        L"TaskbarGroupMenuSettings",
        L"\uE713",  // Settings gear
        L"\uc124\uc815",
        false,
        nullptr);
    settings_btn.Click([flyout](const auto&, const auto&) {
        try { flyout.Hide(); } catch (...) {}
        LaunchManagerApp();
    });
    menu.Children().Append(settings_btn);

    flyout.Opened([this, gid = group_id](const auto&, const auto&) {
        if (!running || restoring || pending_restore || !interaction) return;
        OutputDebugStringA("TGExt: group context menu opened");
        editor_flyout_open = true;
        menu_open_group = gid;
        interaction->SetProtected(gid, true, Clock::now());
        Update();
    });
    flyout.Closed([this, gid = group_id, flyout](const auto&, const auto&) {
        if (active_editor_flyout == flyout) {
            active_editor_flyout = nullptr;
            editor_flyout_open = false;
        }
        if (!running || restoring || pending_restore || !interaction) return;
        if (editor_flyout_open) return;
        if (menu_open_group == gid) {
            menu_open_group.reset();
        }
        if (!jump_list_group || *jump_list_group != gid) {
            interaction->SetProtected(gid, false, Clock::now());
        }
        ChangePointer(PointerGroupUnderCursor());
        Update();
    });

    flyout.Content(menu);
    active_editor_flyout = flyout;
    if (const HWND tray = FindWindowW(L"Shell_TrayWnd", nullptr)) {
        SetForegroundWindow(tray);
    }
    try {
        flyout.ShowAt(gv_it->second.button);
    } catch (...) {}
}

void Presentation::RefreshVisualIcons() {
    if (!running || restoring || pending_restore) {
        return;
    }
    const bool dark = IsDarkTaskbar();
    std::map<std::string_view, std::string_view> app_key_by_id;
    for (const auto& app : settings.apps) {
        app_key_by_id.emplace(app.id, app.app_user_model_id);
    }

    for (const auto& group : settings.groups) {
        const auto it = group_visuals.find(group.id);
        if (it == group_visuals.end() || !it->second.icon_image) {
            continue;
        }
        auto& gv = it->second;

        // Collect up to 4 member app keys (flattened for nested groups if enabled).
        std::vector<std::string_view> member_keys;
        auto collect_members = [&](auto&& self, const ConfiguredGroup& g) -> void {
            for (const auto& cid : g.children) {
                if (member_keys.size() >= 4) return;
                if (const auto ait = app_key_by_id.find(cid); ait != app_key_by_id.end()) {
                    member_keys.push_back(ait->second);
                } else {
                    const auto nested = std::ranges::find(settings.groups, cid, &ConfiguredGroup::id);
                    if (nested != settings.groups.end()) {
                        self(self, *nested);
                    }
                }
            }
        };
        collect_members(collect_members, group);

        std::string sig = dark ? "D|" : "L|";
        if (group.icon.mode == GroupIconMode::emoji) {
            sig += "emoji|" + group.icon.emoji;
            gv.icon_image.Visibility(Visibility::Collapsed);
            if (gv.glyph_icon) {
                gv.glyph_icon.Visibility(Visibility::Collapsed);
            }
            if (gv.emoji_text) {
                const std::wstring desired = Utf8ToWide(group.icon.emoji);
                if (gv.rendered_icon_sig != sig || gv.emoji_text.Text() != desired) {
                    gv.emoji_text.Text(desired);
                    gv.rendered_icon_sig = sig;
                }
                gv.emoji_text.Visibility(Visibility::Visible);
            }
            continue;
        }

        if (group.icon.mode == GroupIconMode::glyph || group.icon.mode == GroupIconMode::solid) {
            const std::string glyph_key = group.icon.mode == GroupIconMode::glyph && !group.icon.glyph.empty()
                ? group.icon.glyph
                : std::string("folder");
            sig += "glyph|" + glyph_key + "|" + group.icon.color;
            gv.icon_image.Visibility(Visibility::Collapsed);
            if (gv.emoji_text) {
                gv.emoji_text.Visibility(Visibility::Collapsed);
            }
            if (gv.glyph_icon) {
                if (gv.rendered_icon_sig != sig) {
                    std::uint8_t cr = 0x00, cg = 0x78, cb = 0xD4;
                    ParseHexRgb(group.icon.color, cr, cg, cb);
                    gv.glyph_icon.Glyph(ResolveFluentGlyphChar(glyph_key));
                    gv.glyph_icon.Foreground(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0xFF, cr, cg, cb)));
                    gv.rendered_icon_sig = sig;
                }
                gv.glyph_icon.Visibility(Visibility::Visible);
            }
            continue;
        }

        if (group.icon.mode == GroupIconMode::image) {
            const auto custom_img = RequestCustomIcon(group.icon.image_file);
            if (custom_img && custom_img->Valid()) {
                sig += "image|" + group.icon.image_file;
                gv.icon_image.Visibility(Visibility::Visible);
                if (gv.rendered_icon_sig != sig) {
                    gv.icon_image.Source(ToWriteableBitmap(RenderCustomImageTile(*custom_img, dark)));
                    gv.rendered_icon_sig = sig;
                }
                if (gv.glyph_icon) {
                    gv.glyph_icon.Visibility(Visibility::Collapsed);
                }
                if (gv.emoji_text) {
                    gv.emoji_text.Visibility(Visibility::Collapsed);
                }
                continue;
            }
            // Missing/corrupt custom image falls back cleanly to 2x2 composite (F01).
        }

        sig += "comp|";
        gv.icon_image.Visibility(Visibility::Visible);
        std::vector<std::optional<RgbaImage>> member_icons;
        member_icons.reserve(member_keys.size());
        for (const auto key : member_keys) {
            auto img = RequestAppIcon(key);
            sig += std::string(key);
            sig += (img && img->Valid()) ? ":1;" : ":0;";
            member_icons.push_back(std::move(img));
        }
        if (gv.rendered_icon_sig != sig) {
            gv.icon_image.Source(ToWriteableBitmap(RenderCompositeGroupTile(member_icons, dark)));
            gv.rendered_icon_sig = sig;
        }
        if (gv.glyph_icon) {
            gv.glyph_icon.Visibility(Visibility::Collapsed);
        }
        if (gv.emoji_text) {
            gv.emoji_text.Visibility(Visibility::Collapsed);
        }
    }

    for (auto& [aid, dv] : dormant_visuals) {
        if (!dv.icon_image) continue;
        const auto img = RequestAppIcon(dv.app_key);
        const std::string sig = dv.app_key + ((img && img->Valid()) ? ":1" : ":0");
        if (dv.rendered_icon_sig == sig) continue;
        dv.rendered_icon_sig = sig;
        if (img && img->Valid()) {
            dv.icon_image.Source(ToWriteableBitmap(*img));
            dv.icon_image.Visibility(Visibility::Visible);
            if (dv.label) dv.label.Visibility(Visibility::Collapsed);
        } else {
            dv.icon_image.Visibility(Visibility::Collapsed);
            if (dv.label) dv.label.Visibility(Visibility::Visible);
        }
    }
}

std::vector<StripNativeItem> Presentation::BuildPlannerInput() const {
    std::vector<StripNativeItem> items;
    items.reserve(stock_entries.size() + settings.apps.size());
    std::set<std::string_view> live_keys;
    for (const auto& entry : stock_entries) {
        items.push_back(entry.item);
        if (!entry.item.app_key.empty()) {
            live_keys.insert(entry.item.app_key);
        }
    }
    for (const auto& app : settings.apps) {
        if (!live_keys.contains(app.app_user_model_id)) {
            StripRect bounds{};
            if (const auto cached = cached_app_bounds.find(app.app_user_model_id);
                cached != cached_app_bounds.end()) {
                bounds = cached->second;
            }
            items.push_back({app.app_user_model_id, bounds, false, false});
        }
    }
    return items;
}

std::vector<std::string_view> Presentation::CurrentExpandedViews() const {
    std::vector<std::string_view> views;
    views.reserve(expanded_set.size());
    for (const auto& id : expanded_set) {
        views.emplace_back(id);
    }
    return views;
}

std::string NativeItemSlideKey(const IInspectable& model, std::string_view app_key) {
    if (!app_key.empty()) {
        return "A:" + std::string(app_key);
    }
    if (model) {
        char buf[32]{};
        std::snprintf(buf, sizeof(buf), "M:%llx",
            static_cast<unsigned long long>(reinterpret_cast<std::uintptr_t>(get_abi(model))));
        return std::string(buf);
    }
    return {};
}

bool Presentation::ReplanAndApply(bool allow_fallback_restore, bool animate) {
    const auto input = BuildPlannerInput();
    auto build_scroll_views = [&]() {
        std::map<std::string_view, std::size_t> views;
        for (const auto& [k, v] : group_scroll_offsets) {
            views.emplace(k, v);
        }
        return views;
    };
    auto plan = PlanMultiGroupStrip(
        settings, input, CurrentExpandedViews(), stock_size.Width, stock_size.Height, build_scroll_views());
    // F05: If multiple groups are expanded and exceed strip width, auto-collapse older/other
    // expanded groups first (preferring hover groups before locked groups) to free space!
    while (!plan && expanded_set.size() > 1) {
        std::string victim;
        for (const auto& gid : expand_order) {
            if (expanded_set.contains(gid) && interaction && interaction->State(gid) == ExpansionState::hover) {
                victim = gid;
                break;
            }
        }
        if (victim.empty()) {
            for (const auto& gid : expand_order) {
                if (expanded_set.contains(gid)) {
                    victim = gid;
                    break;
                }
            }
        }
        if (victim.empty()) {
            victim = *expanded_set.begin();
        }
        if (interaction) {
            interaction->Collapse(victim);
        }
        expanded_set.erase(victim);
        std::erase(expand_order, victim);
        plan = PlanMultiGroupStrip(
            settings, input, CurrentExpandedViews(), stock_size.Width, stock_size.Height, build_scroll_views());
    }
    if (!plan) {
        if (allow_fallback_restore) {
            OutputDebugStringA("TGExt: strip layout plan unavailable; restoring native taskbar");
            QueueRestore(*this);
        }
        return false;
    }
    for (const auto& g : plan->groups) {
        if (g.overflowed) {
            group_scroll_offsets[g.group_id] = g.scroll_offset;
        } else {
            group_scroll_offsets.erase(g.group_id);
        }
    }

    // Capture true current visual X (resting X + any active slide/drag TranslateTransform)
    // so drops settle smoothly without flash-back and rapid toggles never snap.
    std::map<std::string, float> prev_visual_x = last_rendered_x;
    const auto read_tx = [](const UIElement& el) -> float {
        if (!el) {
            return 0.0f;
        }
        if (const auto tr = el.RenderTransform().try_as<CompositeTransform>()) {
            return static_cast<float>(tr.TranslateX());
        }
        return 0.0f;
    };
    for (const auto& [gid, gv] : group_visuals) {
        const std::string key = "G:" + gid;
        if (const auto it = prev_visual_x.find(key); it != prev_visual_x.end()) {
            it->second += read_tx(gv.button);
        }
    }
    for (const auto& [aid, dv] : dormant_visuals) {
        const std::string key = "D:" + aid;
        if (const auto it = prev_visual_x.find(key); it != prev_visual_x.end()) {
            it->second += read_tx(dv.button);
        }
    }
    if (const auto view = repeater.ItemsSourceView()) {
        for (int idx = 0; idx < view.Count(); ++idx) {
            const auto el = repeater.TryGetElement(idx);
            const auto model = view.GetAt(idx);
            const auto aumid = ExtractAppId(el);
            const std::string key = NativeItemSlideKey(model, aumid);
            if (key.empty()) {
                continue;
            }
            if (const auto it = prev_visual_x.find(key); it != prev_visual_x.end()) {
                it->second += read_tx(el);
            }
        }
    }

    current_layout = std::move(*plan);

    // Map each app_key belonging to an expanded group to its group's resting X
    // so newly revealed member icons fan out smoothly from behind their group icon.
    std::map<std::string_view, float> expanded_group_x_by_id;
    std::map<std::string_view, float> expanded_group_x_by_app_key;
    for (const auto& g : current_layout.groups) {
        if (g.member_bounds.empty()) {
            continue;
        }
        expanded_group_x_by_id.emplace(g.group_id, g.bounds.x);
        const auto cfg = std::ranges::find(settings.groups, g.group_id, &ConfiguredGroup::id);
        if (cfg == settings.groups.end()) {
            continue;
        }
        for (const auto& cid : cfg->children) {
            const auto app = std::ranges::find(settings.apps, cid, &ConfiguredApp::id);
            if (app != settings.apps.end()) {
                expanded_group_x_by_app_key.emplace(app->app_user_model_id, g.bounds.x);
            }
        }
    }

    // Record new resting X positions and compute Fluent slide deltas, member fan-out,
    // and tray scale-in without mutating visual transforms before ArrangeInline commits.
    std::map<std::string, float> next_x;
    std::map<std::string, float> start_dx_map;
    std::set<std::string> fade_in_keys;
    std::map<std::string, float> tray_from_scale;
    const bool will_animate = applied && animate && !drag_controller.Active() &&
        settings.interaction.animation.count() > 0;

    for (const auto& g : current_layout.groups) {
        const std::string key = "G:" + g.group_id;
        next_x[key] = g.bounds.x;
        if (will_animate) {
            if (const auto it = prev_visual_x.find(key); it != prev_visual_x.end() &&
                std::abs(it->second - g.bounds.x) >= 1.0f) {
                start_dx_map[key] = it->second - g.bounds.x;
            }
            if (!g.member_bounds.empty() && !last_committed_expanded_groups.contains(g.group_id)) {
                float right_edge = g.bounds.x + g.bounds.width;
                for (const auto& mb : g.member_bounds) {
                    right_edge = std::max(right_edge, mb.x + mb.width);
                }
                if (g.overflowed && g.scroll_right_bounds.width > 0) {
                    right_edge = std::max(right_edge, g.scroll_right_bounds.x + g.scroll_right_bounds.width);
                }
                const float tray_w = (right_edge - g.bounds.x) + 4.0f;
                const float ratio = std::clamp((g.bounds.width + 2.0f) / std::max(1.0f, tray_w), 0.12f, 1.0f);
                if (ratio < 0.98f) {
                    tray_from_scale[g.group_id] = ratio;
                }
            }
        }
    }
    for (const auto& d : current_layout.dormant_buttons) {
        const std::string key = "D:" + d.app_id;
        next_x[key] = d.bounds.x;
        if (will_animate) {
            if (const auto it = prev_visual_x.find(key); it != prev_visual_x.end()) {
                if (std::abs(it->second - d.bounds.x) >= 1.0f) {
                    start_dx_map[key] = it->second - d.bounds.x;
                }
            } else if (const auto git = expanded_group_x_by_id.find(d.group_id);
                       git != expanded_group_x_by_id.end()) {
                start_dx_map[key] = git->second - d.bounds.x;
                fade_in_keys.insert(key);
            }
        }
    }
    for (std::size_t i = 0; i < stock_entries.size() && i < current_layout.native_slots.size(); ++i) {
        const auto& slot = current_layout.native_slots[i];
        const auto& key_raw = stock_entries[i].item.app_key;
        if (slot.hide || slot.bounds.width <= 0) {
            continue;
        }
        const std::string key = NativeItemSlideKey(stock_entries[i].model, key_raw);
        if (key.empty()) {
            continue;
        }
        next_x[key] = slot.bounds.x;
        if (will_animate) {
            if (const auto it = prev_visual_x.find(key); it != prev_visual_x.end()) {
                if (std::abs(it->second - slot.bounds.x) >= 1.0f) {
                    start_dx_map[key] = it->second - slot.bounds.x;
                }
            } else if (slot.in_expanded_group && !key_raw.empty()) {
                if (const auto git = expanded_group_x_by_app_key.find(key_raw);
                    git != expanded_group_x_by_app_key.end()) {
                    start_dx_map[key] = git->second - slot.bounds.x;
                    fade_in_keys.insert(key);
                }
            }
        }
    }

    if (!applied) {
        last_rendered_x = std::move(next_x);
        last_committed_expanded_groups.clear();
        for (const auto& g : current_layout.groups) {
            if (!g.member_bounds.empty()) {
                last_committed_expanded_groups.insert(g.group_id);
            }
        }
        return true;
    }

    pending_next_x = std::move(next_x);
    pending_start_dx = std::move(start_dx_map);
    pending_fade_in_keys = std::move(fade_in_keys);
    pending_tray_from_scale = std::move(tray_from_scale);
    pending_transition_animate = will_animate;
    pending_native_commit = true;
    pending_overlay_commit = true;
    bounds_sync_needed = true;
    if (!arranging_inline) {
        repeater.InvalidateArrange();
    }
    return true;
}

void Presentation::ApplyNewSettings(SettingsSnapshot next_settings) {
    if (!running || restoring || pending_restore) {
        return;
    }
    if (next_settings.revision == settings.revision) {
        return;
    }
    StopJumpListWatch();
    settings = std::move(next_settings);
    BuildInteractionController();
    SyncGroupVisuals();
    if (ReplanAndApply(true)) {
        UpdateGroupIndicators();
        OutputDebugStringA("TGExt: applied updated settings live");
    }
}

void Presentation::SyncNativeGeometryDuringArrange(Size final_size) {
    const auto view = repeater.ItemsSourceView();
    if (repeater.ItemsSource() != native_source || !view || view.Count() > 64) {
        return;
    }
    const Size effective = (final_size.Width > 0.5f && final_size.Height > 0.5f)
        ? final_size
        : repeater.RenderSize();
    if (effective.Width <= 0.5f || effective.Height <= 0.5f) {
        return;
    }
    const double cur_scale = repeater.XamlRoot()
        ? repeater.XamlRoot().RasterizationScale()
        : last_rasterization_scale;
    const bool size_changed_now =
        std::abs(effective.Width - stock_size.Width) > 0.5f ||
        std::abs(effective.Height - stock_size.Height) > 0.5f;
    const bool scale_changed_now = std::abs(cur_scale - last_rasterization_scale) > 0.01;

    // Detect if apps opened, closed, or reordered in ItemsSourceView synchronously inside
    // OnArrange so closing apps never leave a ghost slot waiting for refresh_timer.
    bool collection_changed = (static_cast<std::size_t>(view.Count()) != stock_entries.size());
    if (!collection_changed) {
        for (int index = 0; index < view.Count(); ++index) {
            if (view.GetAt(index) != stock_entries[static_cast<std::size_t>(index)].model) {
                collection_changed = true;
                break;
            }
        }
    }

    if (drag_controller.Active() && !size_changed_now && !scale_changed_now && !collection_changed) {
        return;
    }

    // original_arrange just arranged every native element to its exact stock slot for the
    // current resolution, DPI scale, taskbar alignment, and strip width. Capture any change
    // synchronously via LayoutInformation::GetLayoutSlot before applying our inline layout.
    const bool force_capture = size_changed_now || scale_changed_now || stock_resync_needed || collection_changed;
    bool slot_geometry_changed = false;

    if (collection_changed) {
        std::vector<LiveStockEntry> next_entries;
        next_entries.reserve(static_cast<std::size_t>(view.Count()));
        for (int index = 0; index < view.Count(); ++index) {
            const auto model = view.GetAt(index);
            const auto element = repeater.TryGetElement(index);
            const auto fe = element.try_as<FrameworkElement>();
            const auto prev = model
                ? std::ranges::find(stock_entries, model, &LiveStockEntry::model)
                : stock_entries.end();
            StripRect fresh{};
            if (fe) {
                const Rect slot = LayoutInformation::GetLayoutSlot(fe);
                if (slot.Width > 0.5f && slot.Height > 0.5f && slot.X >= -1.0f && slot.Y >= -1.0f) {
                    fresh = {slot.X, slot.Y, slot.Width, slot.Height};
                }
            }
            if (prev != stock_entries.end()) {
                auto entry = *prev;
                if (fresh.width > 0.5f && fresh.height > 0.5f) {
                    entry.item.bounds = fresh;
                    if (!entry.item.app_key.empty()) {
                        cached_app_bounds[entry.item.app_key] = fresh;
                    }
                }
                next_entries.push_back(std::move(entry));
            } else {
                const auto app_key = ExtractAppId(element);
                if (fresh.width <= 0.5f || fresh.height <= 0.5f) {
                    fresh = StockBounds(repeater, fe);
                }
                if (!app_key.empty()) {
                    if (fresh.width > 0.5f && fresh.height > 0.5f) {
                        cached_app_bounds[app_key] = fresh;
                    } else if (const auto cached = cached_app_bounds.find(app_key); cached != cached_app_bounds.end()) {
                        fresh = cached->second;
                    }
                }
                next_entries.push_back({model, StripNativeItem{app_key, fresh, FixedNativeSlot(element), true}});
            }
        }
        stock_entries = std::move(next_entries);
        slot_geometry_changed = true;
    } else {
        for (int index = 0; index < view.Count(); ++index) {
            const auto element = repeater.TryGetElement(index);
            const auto fe = element.try_as<FrameworkElement>();
            if (!fe) {
                continue;
            }
            const auto model = view.GetAt(index);
            const auto entry_it = std::ranges::find(stock_entries, model, &LiveStockEntry::model);
            if (entry_it == stock_entries.end()) {
                continue;
            }
            const Rect slot = LayoutInformation::GetLayoutSlot(fe);
            if (slot.Width <= 0.5f || slot.Height <= 0.5f || slot.X < -1.0f || slot.Y < -1.0f) {
                continue;
            }
            const StripRect fresh{slot.X, slot.Y, slot.Width, slot.Height};
            const auto slot_index = static_cast<std::size_t>(entry_it - stock_entries.begin());
            const auto matches_inline_slot = [&](const std::vector<PlannedNativeSlot>& slots) {
                if (slot_index >= slots.size()) {
                    return false;
                }
                const auto& s = slots[slot_index];
                if (s.hide) {
                    return false;
                }
                float expected_x = s.bounds.x;
                if (s.in_expanded_group && entry_it->item.bounds.width > 0) {
                    expected_x = s.bounds.x - (entry_it->item.bounds.width - s.bounds.width) * 0.5f;
                }
                return std::abs(expected_x - fresh.x) <= 0.5f &&
                    std::abs(s.bounds.y - fresh.y) <= 0.5f;
            };
            if (!force_capture &&
                (matches_inline_slot(current_layout.native_slots) || matches_inline_slot(last_arranged_slots))) {
                // Element still holds our own previous or current inline arrange slot (original_arrange skipped it).
                continue;
            }
            const auto& prev = entry_it->item.bounds;
            if (std::abs(prev.x - fresh.x) > 0.5f ||
                std::abs(prev.y - fresh.y) > 0.5f ||
                std::abs(prev.width - fresh.width) > 0.5f ||
                std::abs(prev.height - fresh.height) > 0.5f) {
                entry_it->item.bounds = fresh;
                if (!entry_it->item.app_key.empty()) {
                    cached_app_bounds[entry_it->item.app_key] = fresh;
                }
                slot_geometry_changed = true;
            }
        }
    }

    if (!size_changed_now && !scale_changed_now && !stock_resync_needed && !slot_geometry_changed) {
        return;
    }

    if (drag_controller.Active() && (size_changed_now || scale_changed_now || collection_changed)) {
        EndDrag(false);
    }

    stock_size = effective;
    last_rasterization_scale = cur_scale;
    stock_resync_needed = false;
    screen_origin.reset();

    if (applied) {
        const bool smooth = !size_changed_now && !scale_changed_now;
        ReplanAndApply(true, smooth);
        if (collection_changed) {
            for (const auto& entry : stock_entries) {
                if (!entry.item.app_key.empty()) {
                    (void)RequestAppIcon(entry.item.app_key);
                }
            }
            ScheduleStateSync();
        }
    }
}

void Presentation::ArrangeInline() {
    const auto view = repeater.ItemsSourceView();
    if (repeater.ItemsSource() != native_source || !view || view.Count() > 64) {
        QueueRestore(*this);
        return;
    }
    for (int index = 0; index < view.Count(); ++index) {
        const auto element = repeater.TryGetElement(index);
        if (!element) {
            continue;
        }
        const auto model = view.GetAt(index);
        const auto entry_it = std::ranges::find(stock_entries, model, &LiveStockEntry::model);
        if (entry_it == stock_entries.end()) {
            continue;
        }
        const auto slot_index = static_cast<std::size_t>(entry_it - stock_entries.begin());
        if (slot_index >= current_layout.native_slots.size()) {
            continue;
        }
        const auto& slot = current_layout.native_slots[slot_index];
        // Suppress conflicting native layout animations on ALL repeater children (including Start,
        // Search, TaskView, and TaskListButton) so centered taskbar re-centering moves every icon
        // in lockstep, and reset residual Translation before re-arranging.
        SuppressNativeLayoutAnimations(element);
        const auto force_arrange = [&](const Rect& target) {
            const auto fe = element.try_as<FrameworkElement>();
            if (fe) {
                const Rect cur = LayoutInformation::GetLayoutSlot(fe);
                if (std::abs(cur.X - target.X) <= 0.01f && std::abs(cur.Y - target.Y) <= 0.01f &&
                    std::abs(cur.Width - target.Width) <= 0.01f && std::abs(cur.Height - target.Height) <= 0.01f) {
                    // Nudge slot by 0.01 DIP so XAML marks Visual.Offset dirty and commits
                    // the exact final offset after StopAnimation(L"Offset").
                    element.Arrange({target.X + 0.01f, target.Y, target.Width, target.Height});
                }
            }
            element.Arrange(target);
            try {
                if (const auto vis = winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(element)) {
                    const auto off = vis.Offset();
                    const float margin_left = fe ? static_cast<float>(fe.Margin().Left) : 0.0f;
                    const float expected_x = target.X + margin_left;
                    // Only correct horizontal offset if frozen far from target; preserve off.y
                    // so vertically centered elements (Search pill, Start, etc.) stay aligned.
                    if (std::abs(off.x - expected_x) > 8.0f) {
                        vis.Offset({expected_x, off.y, off.z});
                    }
                }
            } catch (...) {}
        };
        if (slot.hide) {
            const auto size = element.RenderSize();
            element.Opacity(0.0);
            element.IsHitTestVisible(false);
            if (const auto tr = element.RenderTransform().try_as<CompositeTransform>()) {
                tr.TranslateX(0.0);
            }
            force_arrange({-stock_size.Width, -stock_size.Height, size.Width, size.Height});
        } else if (slot.bounds.width > 0 && slot.bounds.height > 0) {
            if (element != dragged_element && element.Opacity() < 0.99) {
                element.Opacity(1.0);
            }
            if (!element.IsHitTestVisible()) {
                element.IsHitTestVisible(true);
            }
            if (slot.in_expanded_group) {
                // Keep Windows TaskListButton's natural arrange width so internal icon/indicator
                // padding never clips, then scale uniformly (0.86x) centered inside the compact slot!
                const float native_w = entry_it->item.bounds.width > 0
                    ? entry_it->item.bounds.width
                    : slot.bounds.width;
                const float arrange_x = slot.bounds.x - (native_w - slot.bounds.width) * 0.5f;
                force_arrange({arrange_x, slot.bounds.y, native_w, slot.bounds.height});
                auto tr = EnsureSlideTransform(element, true);
                tr.ScaleX(kExpandedMemberWidthScale);
                tr.ScaleY(kExpandedMemberWidthScale);
            } else {
                force_arrange(ToWinrtRect(slot.bounds));
                if (const auto tr = element.RenderTransform().try_as<CompositeTransform>()) {
                    tr.ScaleX(1.0);
                    tr.ScaleY(1.0);
                }
            }
        }
    }
    last_arranged_slots = current_layout.native_slots;
    inline_arranged = true;
    if (pending_native_commit) {
        CommitPendingNativeSlides();
    }
}

void Presentation::PositionOverlays() {
    const auto transform = repeater.TransformToVisual(frame);
    const bool dark = IsDarkTaskbar();
    const auto tray_bg = SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x24, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x22, 0x10, 0x1E, 0x36));
    const auto tray_border = SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x38, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x36, 0x10, 0x1E, 0x36));
    const auto divider_bg = SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x44, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x42, 0x10, 0x1E, 0x36));

    const auto place = [&transform](const FrameworkElement& element, const StripRect& slot) {
        const auto origin = transform.TransformPoint({slot.x, slot.y});
        const auto margin = element.Margin();
        if (std::abs(margin.Left - origin.X) > 0.1 || std::abs(margin.Top - origin.Y) > 0.1) {
            element.Margin({origin.X, origin.Y, 0, 0});
            return true;
        }
        return false;
    };
    bool moved_any = false;
    std::set<std::string_view> active_group_ids;
    for (const auto& g : current_layout.groups) {
        active_group_ids.insert(g.group_id);
        if (const auto it = group_visuals.find(g.group_id); it != group_visuals.end()) {
            auto& gv = it->second;
            if (!(std::abs(gv.button.Width() - g.bounds.width) <= 0.1)) {
                gv.button.Width(g.bounds.width);
            }
            if (!(std::abs(gv.button.Height() - g.bounds.height) <= 0.1)) {
                gv.button.Height(g.bounds.height);
            }
            moved_any |= place(gv.button, g.bounds);
            if (inline_arranged && gv.button.Visibility() != Visibility::Visible) {
                gv.button.Visibility(Visibility::Visible);
            }
            const bool show_tray = inline_arranged && !g.member_bounds.empty();
            if (gv.tray && gv.tray_divider) {
                if (show_tray) {
                    float right_edge = g.bounds.x + g.bounds.width;
                    for (const auto& mb : g.member_bounds) {
                        right_edge = std::max(right_edge, mb.x + mb.width);
                    }
                    if (g.overflowed && g.scroll_right_bounds.width > 0) {
                        right_edge = std::max(right_edge, g.scroll_right_bounds.x + g.scroll_right_bounds.width);
                    }
                    const StripRect tray_rect{
                        g.bounds.x - 1.0f,
                        g.bounds.y + 2.0f,
                        (right_edge - g.bounds.x) + 4.0f,
                        std::max(24.0f, g.bounds.height - 4.0f),
                    };
                    gv.tray.Background(tray_bg);
                    gv.tray.BorderBrush(tray_border);
                    gv.tray.Width(tray_rect.width);
                    gv.tray.Height(tray_rect.height);
                    place(gv.tray, tray_rect);
                    gv.tray.Visibility(Visibility::Visible);

                    const StripRect div_rect{
                        g.bounds.x + g.bounds.width + (kExpandedDividerGap * 0.5f) - 0.5f,
                        g.bounds.y + (g.bounds.height - 18.0f) * 0.5f,
                        1.0f,
                        18.0f,
                    };
                    gv.tray_divider.Background(divider_bg);
                    place(gv.tray_divider, div_rect);
                    gv.tray_divider.Visibility(Visibility::Visible);
                    StyleTaskbarButton(gv.button, false);
                } else {
                    gv.tray.Visibility(Visibility::Collapsed);
                    gv.tray_divider.Visibility(Visibility::Collapsed);
                    StyleTaskbarButton(gv.button, gv.last_presentation.activity == Activity::active);
                }
            }
            // F05: Position and show/hide group-internal scroll buttons when overflowed.
            const auto scroll_fg = SolidColorBrush(dark
                ? winrt::Windows::UI::ColorHelper::FromArgb(0xEE, 0xFF, 0xFF, 0xFF)
                : winrt::Windows::UI::ColorHelper::FromArgb(0xDD, 0x10, 0x1E, 0x36));
            if (gv.scroll_left_btn && gv.scroll_right_btn) {
                if (show_tray && g.overflowed && g.scroll_left_bounds.width > 0 && g.scroll_right_bounds.width > 0) {
                    const float btn_y = g.bounds.y + (g.bounds.height - 28.0f) * 0.5f;
                    place(gv.scroll_left_btn, {g.scroll_left_bounds.x, btn_y, kExpandedScrollButtonWidth, 28.0f});
                    place(gv.scroll_right_btn, {g.scroll_right_bounds.x, btn_y, kExpandedScrollButtonWidth, 28.0f});
                    gv.scroll_left_btn.Foreground(scroll_fg);
                    gv.scroll_right_btn.Foreground(scroll_fg);
                    gv.scroll_left_btn.IsEnabled(g.scroll_offset > 0);
                    gv.scroll_left_btn.Opacity(g.scroll_offset > 0 ? 1.0 : 0.35);
                    const bool can_right = (g.scroll_offset + g.visible_members) < g.total_members;
                    gv.scroll_right_btn.IsEnabled(can_right);
                    gv.scroll_right_btn.Opacity(can_right ? 1.0 : 0.35);
                    gv.scroll_left_btn.Visibility(Visibility::Visible);
                    gv.scroll_right_btn.Visibility(Visibility::Visible);
                } else {
                    gv.scroll_left_btn.Visibility(Visibility::Collapsed);
                    gv.scroll_right_btn.Visibility(Visibility::Collapsed);
                }
            }
        }
    }
    for (auto& [gid, gv] : group_visuals) {
        if (active_group_ids.contains(gid)) {
            continue;
        }
        if (gv.button && gv.button.Visibility() != Visibility::Collapsed) {
            gv.button.Visibility(Visibility::Collapsed);
        }
        if (gv.tray && gv.tray.Visibility() != Visibility::Collapsed) {
            gv.tray.Visibility(Visibility::Collapsed);
        }
        if (gv.tray_divider && gv.tray_divider.Visibility() != Visibility::Collapsed) {
            gv.tray_divider.Visibility(Visibility::Collapsed);
        }
        if (gv.scroll_left_btn && gv.scroll_left_btn.Visibility() != Visibility::Collapsed) {
            gv.scroll_left_btn.Visibility(Visibility::Collapsed);
        }
        if (gv.scroll_right_btn && gv.scroll_right_btn.Visibility() != Visibility::Collapsed) {
            gv.scroll_right_btn.Visibility(Visibility::Collapsed);
        }
    }
    std::map<std::string_view, const PlannedDormantButton*> active_dormant;
    for (const auto& d : current_layout.dormant_buttons) {
        active_dormant.emplace(d.app_id, &d);
    }
    for (auto& [aid, dv] : dormant_visuals) {
        if (const auto it = active_dormant.find(aid); it != active_dormant.end()) {
            const auto& d = *it->second;
            if (!(std::abs(dv.button.Width() - d.bounds.width) <= 0.1)) {
                dv.button.Width(d.bounds.width);
            }
            if (!(std::abs(dv.button.Height() - d.bounds.height) <= 0.1)) {
                dv.button.Height(d.bounds.height);
            }
            place(dv.button, d.bounds);
            if (inline_arranged && dv.button.Visibility() != Visibility::Visible) {
                dv.button.Visibility(Visibility::Visible);
            }
        } else if (dv.button && dv.button.Visibility() != Visibility::Collapsed) {
            dv.button.Visibility(Visibility::Collapsed);
        }
    }
}

void Presentation::ScheduleRefresh() {
    refresh_timer.Stop();
    refresh_timer.Start();
}

void Presentation::RefreshStock() {
    refresh_timer.Stop();
    if (!running || restoring || pending_restore) {
        return;
    }
    if (repeater.ItemsSource() != native_source) {
        QueueRestore(*this);
        return;
    }
    const auto view = repeater.ItemsSourceView();
    if (!view || view.Count() > 64) {
        QueueRestore(*this);
        return;
    }
    const auto current_size = repeater.RenderSize();
    if (current_size.Width > 0 && current_size.Height > 0) {
        stock_size = current_size;
    }

    bool changed = (static_cast<std::size_t>(view.Count()) != stock_entries.size());
    std::vector<LiveStockEntry> next_entries;
    next_entries.reserve(view.Count());
    for (int index = 0; index < view.Count(); ++index) {
        const auto model = view.GetAt(index);
        const auto prev = std::ranges::find(stock_entries, model, &LiveStockEntry::model);
        if (model && prev != stock_entries.end()) {
            if (!changed && static_cast<std::size_t>(prev - stock_entries.begin()) != static_cast<std::size_t>(index)) {
                changed = true;
            }
            auto entry = *prev;
            if (entry.item.app_key.empty() || entry.item.bounds.width <= 0.5f || entry.item.bounds.height <= 0.5f) {
                const auto element = repeater.TryGetElement(index);
                if (entry.item.app_key.empty()) {
                    const auto app_key = ExtractAppId(element);
                    if (!app_key.empty()) {
                        entry.item.app_key = app_key;
                        changed = true;
                    }
                }
                if (entry.item.bounds.width <= 0.5f || entry.item.bounds.height <= 0.5f) {
                    const auto fe = element.try_as<FrameworkElement>();
                    StripRect bounds{};
                    if (fe) {
                        const Rect slot = LayoutInformation::GetLayoutSlot(fe);
                        if (slot.Width > 0.5f && slot.Height > 0.5f && slot.X >= -1.0f && slot.Y >= -1.0f) {
                            bounds = {slot.X, slot.Y, slot.Width, slot.Height};
                        }
                    }
                    if (bounds.width <= 0.5f || bounds.height <= 0.5f) {
                        bounds = StockBounds(repeater, fe);
                    }
                    if (bounds.width > 0.5f && bounds.height > 0.5f) {
                        entry.item.bounds = bounds;
                        if (!entry.item.app_key.empty()) {
                            cached_app_bounds[entry.item.app_key] = bounds;
                        }
                        changed = true;
                    }
                }
            }
            next_entries.push_back(std::move(entry));
        } else {
            changed = true;
            const auto element = repeater.TryGetElement(index);
            const auto fe = element.try_as<FrameworkElement>();
            const auto app_key = ExtractAppId(element);
            StripRect bounds{};
            if (fe) {
                const Rect slot = LayoutInformation::GetLayoutSlot(fe);
                if (slot.Width > 0.5f && slot.Height > 0.5f && slot.X >= -1.0f && slot.Y >= -1.0f) {
                    bounds = {slot.X, slot.Y, slot.Width, slot.Height};
                }
            }
            if (bounds.width <= 0.5f || bounds.height <= 0.5f) {
                bounds = StockBounds(repeater, fe);
            }
            if (!app_key.empty()) {
                if (bounds.width > 0 && bounds.height > 0) {
                    cached_app_bounds[app_key] = bounds;
                } else if (const auto cached = cached_app_bounds.find(app_key); cached != cached_app_bounds.end()) {
                    bounds = cached->second;
                }
            }
            next_entries.push_back({model, StripNativeItem{app_key, bounds, FixedNativeSlot(element), true}});
        }
    }
    stock_entries = std::move(next_entries);
    for (const auto& entry : stock_entries) {
        if (!entry.item.app_key.empty()) {
            (void)RequestAppIcon(entry.item.app_key);
        }
    }
    if (changed) {
        ReplanAndApply(true);
    }
    ScheduleStateSync();
}

void Presentation::ScheduleStateSync() {
    if (!running || restoring || pending_restore || !state_timer) {
        return;
    }
    if (!state_timer.IsEnabled()) {
        state_timer.Start();
    }
}

std::vector<AppRuntimeState> Presentation::CollectAppRuntimeStates() const {
    const auto view = repeater.ItemsSourceView();
    if (!view || view.Count() > 64) {
        return {};
    }

    struct ObservedState {
        bool running{};
        bool active{};
        bool attention{};
        bool badge{};
    };
    auto has_visible_badge_child = [](auto&& self, const DependencyObject& node, int depth) -> bool {
        if (!node || depth > 5) return false;
        const int count = VisualTreeHelper::GetChildrenCount(node);
        for (int i = 0; i < count; ++i) {
            const auto child = VisualTreeHelper::GetChild(node, i);
            if (const auto fe = child.try_as<FrameworkElement>()) {
                const auto name = fe.Name();
                const std::wstring_view nv(name);
                if (nv.find(L"Badge") != std::wstring_view::npos &&
                    fe.Visibility() == Visibility::Visible &&
                    fe.Opacity() > 0.05 &&
                    fe.ActualWidth() > 0.5 && fe.ActualHeight() > 0.5) {
                    return true;
                }
            }
            if (self(self, child, depth + 1)) {
                return true;
            }
        }
        return false;
    };

    std::map<std::string, ObservedState> by_aumid;
    for (int index = 0; index < view.Count(); ++index) {
        const auto element = repeater.TryGetElement(index);
        const auto app_key = ExtractAppId(element);
        if (app_key.empty()) {
            continue;
        }
        ObservedState observed{};
        auto scan_visual_states = [&](auto&& self, const DependencyObject& node, int depth) -> void {
            if (!node || depth > 2) return;
            if (const auto fe = node.try_as<FrameworkElement>()) {
                const auto groups = VisualStateManager::GetVisualStateGroups(fe);
                for (std::uint32_t g_idx = 0; g_idx < groups.Size(); ++g_idx) {
                    const auto vg = groups.GetAt(g_idx);
                    const auto cur = vg.CurrentState();
                    if (!cur) {
                        continue;
                    }
                    const auto vg_name = vg.Name();
                    const auto st_name = cur.Name();
                    const std::wstring_view gn(vg_name);
                    const std::wstring_view sv(st_name);
                    if (gn == L"RunningIndicatorStates") {
                        if (sv == L"NoRunningIndicator") {
                            observed.running = false;
                            observed.active = false;
                        } else if (sv.find(L"Active") != std::wstring_view::npos) {
                            observed.running = true;
                            observed.active = true;
                        } else {
                            observed.running = true;
                        }
                    } else if (gn == L"CommonStates" && sv.starts_with(L"Active")) {
                        observed.running = true;
                        observed.active = true;
                    }
                    // F02: Native Windows 11 RequestingAttention / TaskNeedsAttention / ShowFlashing & Badge detection.
                    const bool is_inactive_state =
                        sv == L"None" || sv == L"Normal" || sv == L"Hidden" || sv == L"Collapsed" ||
                        sv.starts_with(L"No") || sv.starts_with(L"Not") || sv.starts_with(L"Hide");
                    if (!is_inactive_state &&
                        (gn.find(L"Attention") != std::wstring_view::npos ||
                         sv.find(L"Attention") != std::wstring_view::npos ||
                         sv.find(L"Flash") != std::wstring_view::npos)) {
                        observed.attention = true;
                    }
                    if (!is_inactive_state && gn.find(L"Badge") != std::wstring_view::npos) {
                        observed.badge = true;
                    }
                }
            }
            if (depth < 2) {
                const int count = VisualTreeHelper::GetChildrenCount(node);
                for (int i = 0; i < count; ++i) {
                    self(self, VisualTreeHelper::GetChild(node, i), depth + 1);
                }
            }
        };
        if (VisualTreeHelper::GetChildrenCount(element) > 0) {
            const auto root = VisualTreeHelper::GetChild(element, 0);
            scan_visual_states(scan_visual_states, root, 0);
            if (!observed.badge && has_visible_badge_child(has_visible_badge_child, root, 0)) {
                observed.badge = true;
            }
        }
        by_aumid[app_key] = observed;
    }

    std::vector<std::wstring> live_flashing_aumids;
    {
        const std::scoped_lock alock(attention_lock);
        for (auto it = flashing_windows.begin(); it != flashing_windows.end(); ) {
            if (!IsWindow(it->first)) {
                it = flashing_windows.erase(it);
                continue;
            }
            live_flashing_aumids.push_back(it->second);
            ++it;
        }
    }

    std::vector<AppRuntimeState> app_states;
    app_states.reserve(settings.apps.size());
    for (const auto& app : settings.apps) {
        ObservedState obs{};
        if (const auto it = by_aumid.find(app.app_user_model_id); it != by_aumid.end()) {
            obs = it->second;
        }
        if (!obs.attention && !obs.active && !live_flashing_aumids.empty()) {
            const auto target_w = Utf8ToWide(app.app_user_model_id);
            for (const auto& fa : live_flashing_aumids) {
                if (MatchesAumidOrExeWide(fa, target_w)) {
                    obs.attention = true;
                    obs.running = true;
                    break;
                }
            }
        }
        app_states.push_back({app.id, obs.running, obs.active, obs.attention, obs.badge});
    }
    return app_states;
}

void Presentation::ExecuteGroupBulkAction(const std::string& group_id, BulkAction action) {
    if (!running || restoring || pending_restore) {
        return;
    }
    const auto g_it = std::ranges::find(settings.groups, group_id, &ConfiguredGroup::id);
    if (g_it == settings.groups.end()) {
        return;
    }
    const auto app_states = CollectAppRuntimeStates();
    const auto targets = PlanBulkAction(settings, *g_it, app_states, action);
    if (targets.empty()) {
        OutputDebugStringA(action == BulkAction::launch
            ? "TGExt: bulk launch had 0 eligible targets (locked or all running)"
            : "TGExt: bulk close had 0 eligible targets (locked or none running)");
        return;
    }
    for (const auto& app_id : targets) {
        const auto a_it = std::ranges::find(settings.apps, app_id, &ConfiguredApp::id);
        if (a_it == settings.apps.end() || a_it->app_user_model_id.empty()) {
            continue;
        }
        if (action == BulkAction::launch) {
            LaunchAppByAumid(a_it->app_user_model_id);
        } else {
            GracefulCloseAppByAumid(a_it->app_user_model_id);
        }
    }
    OutputDebugStringA(action == BulkAction::launch
        ? "TGExt: executed bulk launch for unlocked group"
        : "TGExt: sent graceful WM_CLOSE for unlocked group");
}

void Presentation::ScrollExpandedGroup(const std::string& group_id, int delta) {
    if (!running || restoring || pending_restore || !expanded_set.contains(group_id) || delta == 0) {
        return;
    }
    std::size_t cur = group_scroll_offsets.contains(group_id) ? group_scroll_offsets[group_id] : 0;
    if (delta < 0) {
        cur = cur > 0 ? cur - 1 : 0;
    } else {
        ++cur;
    }
    group_scroll_offsets[group_id] = cur;
    ReplanAndApply(false, true);
}

void Presentation::UpdateGroupIndicators() {
    if (state_timer) {
        state_timer.Stop();
    }
    if (!running || restoring || pending_restore) {
        return;
    }
    const auto app_states = CollectAppRuntimeStates();
    if (app_states.empty() && !settings.apps.empty()) {
        return;
    }

    for (const auto& group : settings.groups) {
        const auto it = group_visuals.find(group.id);
        if (it == group_visuals.end() || !it->second.button || !it->second.indicator) {
            continue;
        }
        const auto summary = SummarizeGroup(settings, group, app_states);
        auto& gv = it->second;
        const bool is_expanded = expanded_set.contains(group.id);
        const bool dark = IsDarkTaskbar();
        const bool tray_visible = std::ranges::any_of(current_layout.groups, [&](const PlannedGroupButton& pg) {
            return pg.group_id == group.id && !pg.member_bounds.empty();
        });

        // Always sync F02 badge dot visibility when expansion state changes (dot shown when collapsed).
        if (gv.badge_dot) {
            const bool show_dot = !is_expanded && (summary.attention || summary.badge);
            if (show_dot) {
                gv.badge_dot.Background(SolidColorBrush(summary.attention
                    ? (dark ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0x6B, 0x6B)
                            : winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xE8, 0x11, 0x23))
                    : (dark ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0x60, 0xCD, 0xFF)
                            : winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0x00, 0x78, 0xD4))));
                gv.badge_dot.BorderBrush(SolidColorBrush(dark
                    ? winrt::Windows::UI::ColorHelper::FromArgb(0xE0, 0x1F, 0x1F, 0x1F)
                    : winrt::Windows::UI::ColorHelper::FromArgb(0xF0, 0xF3, 0xF3, 0xF3)));
                gv.badge_dot.Visibility(Visibility::Visible);
            } else {
                gv.badge_dot.Visibility(Visibility::Collapsed);
            }
        }
        AutomationProperties::SetHelpText(gv.button,
            summary.attention ? L"Attention" : (summary.badge ? L"Badge" : L""));

        if (summary == gv.last_presentation && !summary.attention) {
            continue;
        }
        gv.last_presentation = summary;
        if (summary.activity == Activity::active) {
            gv.indicator.Width(16);
            gv.indicator.Background(SolidColorBrush(dark
                ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0x60, 0xCD, 0xFF)
                : winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0x00, 0x67, 0xC0)));
            gv.indicator.Visibility(Visibility::Visible);
            StyleTaskbarButton(gv.button, !tray_visible);
            AutomationProperties::SetItemStatus(gv.button, L"Active");
        } else if (summary.activity == Activity::running) {
            gv.indicator.Width(6);
            gv.indicator.Background(SolidColorBrush(dark
                ? winrt::Windows::UI::ColorHelper::FromArgb(0xB0, 0xFF, 0xFF, 0xFF)
                : winrt::Windows::UI::ColorHelper::FromArgb(0x88, 0x00, 0x00, 0x00)));
            gv.indicator.Visibility(Visibility::Visible);
            StyleTaskbarButton(gv.button, !tray_visible && is_expanded);
            AutomationProperties::SetItemStatus(gv.button, L"Running");
        } else {
            gv.indicator.Visibility(Visibility::Collapsed);
            StyleTaskbarButton(gv.button, !tray_visible && is_expanded);
            AutomationProperties::SetItemStatus(gv.button, L"Idle");
        }
        // F02: Subtle native Windows orange/red highlight on collapsed group when member requests attention.
        if (summary.attention && !tray_visible) {
            gv.button.Background(SolidColorBrush(dark
                ? winrt::Windows::UI::ColorHelper::FromArgb(0x44, 0xFF, 0x5A, 0x4E)
                : winrt::Windows::UI::ColorHelper::FromArgb(0x34, 0xE8, 0x11, 0x23)));
            gv.indicator.Background(SolidColorBrush(dark
                ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0x6B, 0x6B)
                : winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xE8, 0x11, 0x23)));
            gv.indicator.Visibility(Visibility::Visible);
        }
    }
}
