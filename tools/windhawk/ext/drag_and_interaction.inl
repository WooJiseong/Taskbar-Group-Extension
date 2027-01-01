// Drag-and-drop hit-testing/live preview, pointer hover/expand retention, Jump List watch, and Restore.
// Included inside taskbar-group-extension.wh.cpp anonymous namespace.

std::vector<DragTargetSlot> Presentation::BuildDragSlots() const {
    std::vector<DragTargetSlot> slots;
    std::map<std::string_view, const ConfiguredApp*> app_by_key;
    for (const auto& app : settings.apps) {
        app_by_key.emplace(app.app_user_model_id, &app);
    }

    // 1. Visible Group buttons
    for (const auto& g : current_layout.groups) {
        std::size_t root_idx = 0;
        if (const auto it = std::ranges::find(settings.root_order, g.group_id); it != settings.root_order.end()) {
            root_idx = static_cast<std::size_t>(it - settings.root_order.begin());
        }
        const auto cfg = std::ranges::find(settings.groups, g.group_id, &ConfiguredGroup::id);
        slots.push_back({
            .id = g.group_id,
            .display_name = cfg != settings.groups.end() ? cfg->name : g.group_id,
            .is_group = true,
            .parent_group_id = std::nullopt,
            .index_in_parent = root_idx,
            .bounds = g.bounds,
        });
    }

    // 2. Visible live native TaskListButton items (both root and expanded members)
    for (std::size_t i = 0; i < stock_entries.size() && i < current_layout.native_slots.size(); ++i) {
        const auto& entry = stock_entries[i];
        const auto& slot = current_layout.native_slots[i];
        if (slot.hide || entry.item.app_key.empty() || slot.bounds.width <= 0 || slot.bounds.height <= 0) {
            continue;
        }
        std::optional<std::string> parent;
        std::size_t idx = settings.root_order.size();
        std::string name = entry.item.app_key;
        if (const auto it = app_by_key.find(entry.item.app_key); it != app_by_key.end()) {
            name = it->second->name;
            if (const auto p = FindParent(settings, it->second->id); p) {
                parent = *p;
                if (parent) {
                    const auto g = std::ranges::find(settings.groups, *parent, &ConfiguredGroup::id);
                    if (g != settings.groups.end()) {
                        const auto pos = std::ranges::find(g->children, it->second->id);
                        idx = pos == g->children.end() ? g->children.size()
                            : static_cast<std::size_t>(pos - g->children.begin());
                    }
                } else {
                    const auto pos = std::ranges::find(settings.root_order, it->second->id);
                    idx = pos == settings.root_order.end() ? settings.root_order.size()
                        : static_cast<std::size_t>(pos - settings.root_order.begin());
                }
            }
        }
        slots.push_back({
            .id = entry.item.app_key,
            .display_name = std::move(name),
            .is_group = false,
            .parent_group_id = std::move(parent),
            .index_in_parent = idx,
            .bounds = slot.bounds,
        });
    }

    // 3. Visible dormant launch buttons inside expanded groups
    for (const auto& d : current_layout.dormant_buttons) {
        std::size_t idx = 0;
        const auto g = std::ranges::find(settings.groups, d.group_id, &ConfiguredGroup::id);
        if (g != settings.groups.end()) {
            const auto pos = std::ranges::find(g->children, d.app_id);
            idx = pos == g->children.end() ? g->children.size()
                : static_cast<std::size_t>(pos - g->children.begin());
        }
        slots.push_back({
            .id = d.app_key,
            .display_name = d.display_name,
            .is_group = false,
            .parent_group_id = d.group_id,
            .index_in_parent = idx,
            .bounds = d.bounds,
        });
    }
    return slots;
}


UIElement Presentation::FindElementForSlot(const DragTargetSlot& slot) const {
    if (slot.is_group) {
        if (const auto it = group_visuals.find(slot.id); it != group_visuals.end()) {
            return it->second.button;
        }
        return nullptr;
    }
    if (const auto view = repeater.ItemsSourceView()) {
        for (int idx = 0; idx < view.Count(); ++idx) {
            const auto el = repeater.TryGetElement(idx);
            if (ExtractAppId(el) == slot.id) {
                return el;
            }
        }
    }
    for (const auto& [aid, dv] : dormant_visuals) {
        if (dv.app_key == slot.id && dv.button && dv.button.Visibility() == Visibility::Visible) {
            return dv.button;
        }
    }
    return nullptr;
}

void Presentation::ApplyLiveDragPreview(const DropPlan& plan) {
    const auto source = drag_controller.Source();
    if (!source) {
        return;
    }
    // During quick pass-through over a prohibited center (e.g. sliding G1 past
    // G2 to swap with G2/G3), keep neighbors steady instead of yanking them back!
    if (plan.action == DropAction::prohibited && prohibited_since &&
        Clock::now() - *prohibited_since < Milliseconds{220}) {
        return;
    }
    std::string signature = "N";
    if (plan.action == DropAction::reorder) {
        signature = "R:" + plan.target_id.value_or(std::string{}) + ":" + (plan.zone == DropZone::after ? "A" : "B");
    }
    if (last_preview_signature && *last_preview_signature == signature) {
        return;
    }
    last_preview_signature = signature;

    if (plan.action != DropAction::reorder) {
        StartSlideTransition({});
        return;
    }

    int preview_seq = 0;
    const auto preview_gen = [&preview_seq]() -> std::optional<std::string> {
        char buf[33]{};
        std::snprintf(buf, sizeof(buf), "7000000000000000000000000000%04x", ++preview_seq);
        return std::string(buf);
    };
    const auto preview_next = ApplyDrop(settings, *source, plan, preview_gen);
    if (!preview_next) {
        StartSlideTransition({});
        return;
    }
    const auto preview_plan = PlanMultiGroupStrip(
        *preview_next, BuildPlannerInput(), CurrentExpandedViews(), stock_size.Width, stock_size.Height);
    if (!preview_plan) {
        StartSlideTransition({});
        return;
    }

    std::map<std::string, float> base_x;
    for (const auto& g : current_layout.groups) {
        base_x["G:" + g.group_id] = g.bounds.x;
    }
    for (const auto& d : current_layout.dormant_buttons) {
        base_x["D:" + d.app_id] = d.bounds.x;
    }
    for (std::size_t i = 0; i < stock_entries.size() && i < current_layout.native_slots.size(); ++i) {
        const auto& slot = current_layout.native_slots[i];
        const auto& key = stock_entries[i].item.app_key;
        if (!slot.hide && !key.empty() && slot.bounds.width > 0) {
            base_x["A:" + key] = slot.bounds.x;
        }
    }

    std::map<std::string, float> target_dx;
    for (const auto& g : preview_plan->groups) {
        const std::string key = "G:" + g.group_id;
        if (const auto it = base_x.find(key); it != base_x.end()) {
            target_dx[key] = g.bounds.x - it->second;
        }
    }
    for (const auto& d : preview_plan->dormant_buttons) {
        const std::string key = "D:" + d.app_id;
        if (const auto it = base_x.find(key); it != base_x.end()) {
            target_dx[key] = d.bounds.x - it->second;
        }
    }
    for (std::size_t i = 0; i < stock_entries.size() && i < preview_plan->native_slots.size(); ++i) {
        const auto& slot = preview_plan->native_slots[i];
        const auto& key_raw = stock_entries[i].item.app_key;
        if (!slot.hide && !key_raw.empty() && slot.bounds.width > 0) {
            const std::string key = "A:" + key_raw;
            if (const auto it = base_x.find(key); it != base_x.end()) {
                target_dx[key] = slot.bounds.x - it->second;
            }
        }
    }
    StartSlideTransition(target_dx);
}

void Presentation::HandlePointerPressed(const PointerRoutedEventArgs& args) {
    if (!running || restoring || pending_restore || drag_tracking) {
        return;
    }
    const auto pt_info = args.GetCurrentPoint(repeater);
    if (!pt_info.Properties().IsLeftButtonPressed()) {
        return;
    }
    const auto point = pt_info.Position();
    POINT cursor{};
    if (!GetCursorPos(&cursor)) {
        return;
    }
    const auto scale = static_cast<float>(repeater.XamlRoot().RasterizationScale());
    screen_origin = Point{cursor.x - point.X * scale, cursor.y - point.Y * scale};

    const auto slots = BuildDragSlots();
    for (const auto& slot : slots) {
        if (Contains(slot.bounds, point)) {
            drag_press_slot = slot;
            drag_press_screen = cursor;
            drag_pointer_offset_x = point.X - slot.bounds.x;
            dragged_current_dx = 0.0f;
            drag_tracking = true;
            last_drop_plan = {};
            last_preview_signature.reset();
            // Cancel any armed hover-open timer immediately so moving an app or
            // group never causes a group to pop open mid-drag.
            if (timer) {
                timer.Stop();
            }
            pointer_group.reset();
            if (interaction) {
                interaction->SetPointer(std::nullopt, Clock::now());
            }
            UpdateRenderingLoop();
            return;
        }
    }
}

void Presentation::UpdateDragIndicator(const DropPlan& plan) {
    if (!drag_indicator || !repeater || !frame) {
        return;
    }
    const auto set_status = [this](PCWSTR status) {
        if (drag_indicator_peer) {
            AutomationProperties::SetItemStatus(drag_indicator_peer, status);
        }
        AutomationProperties::SetItemStatus(drag_indicator, status);
    };
    const auto hide_badge = [this]() {
        if (drag_badge) {
            drag_badge.Visibility(Visibility::Collapsed);
        }
    };
    if (plan.action == DropAction::none || plan.target_bounds.width <= 0 || plan.target_bounds.height <= 0) {
        drag_indicator.Visibility(Visibility::Collapsed);
        hide_badge();
        drag_pill.Hide();
        set_status(L"None");
        return;
    }

    const bool dark = IsDarkTaskbar();
    const auto transform = repeater.TransformToVisual(frame);
    const auto show_badge = [&](PCWSTR text, bool prohibited_tone) {
        if (!drag_badge || !drag_badge_text) {
            return;
        }
        drag_badge_text.Text(text);
        if (prohibited_tone) {
            drag_badge_text.Foreground(SolidColorBrush(dark
                ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0x99, 0xA4)
                : winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xC4, 0x2B, 0x1C)));
        } else {
            drag_badge_text.Foreground(SolidColorBrush(dark
                ? winrt::Windows::UI::ColorHelper::FromArgb(0xFF, 0xFF, 0xFF, 0xFF)
                : winrt::Windows::UI::ColorHelper::FromArgb(0xE4, 0x00, 0x00, 0x00)));
        }
        drag_badge.Background(SolidColorBrush(dark
            ? winrt::Windows::UI::ColorHelper::FromArgb(0xF2, 0x2C, 0x2C, 0x2C)
            : winrt::Windows::UI::ColorHelper::FromArgb(0xF5, 0xFA, 0xFA, 0xFA)));
        drag_badge.BorderBrush(SolidColorBrush(dark
            ? winrt::Windows::UI::ColorHelper::FromArgb(0x2E, 0xFF, 0xFF, 0xFF)
            : winrt::Windows::UI::ColorHelper::FromArgb(0x24, 0x00, 0x00, 0x00)));
        const float est_width = 76.0f;
        const float center_x = plan.target_bounds.x + plan.target_bounds.width * 0.5f;
        const float badge_local_x = std::clamp(center_x - est_width * 0.5f, 4.0f,
            std::max(4.0f, stock_size.Width - est_width - 4.0f));
        const auto pt = transform.TransformPoint({badge_local_x, 2.0f});
        drag_badge.Margin({pt.X, pt.Y, 0, 0});
        drag_badge.Visibility(Visibility::Visible);
    };

    const auto origin = transform.TransformPoint({plan.target_bounds.x, plan.target_bounds.y});
    drag_indicator.Width(plan.target_bounds.width);
    drag_indicator.Height(plan.target_bounds.height);
    drag_indicator.Margin({origin.X, origin.Y, 0, 0});
    drag_indicator.BorderThickness({0, 0, 0, 0});

    if (plan.action == DropAction::reorder) {
        // Native Windows 11 style: no loud vertical bar or colored box — neighbors slide aside smoothly!
        // Keep transparent indicator visible so automated UIA tests can still read ItemStatus="Reorder".
        drag_indicator.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0x00, 0x00, 0x00)));
        drag_indicator.Visibility(Visibility::Visible);
        hide_badge();
        drag_pill.Hide();
        set_status(L"Reorder");
        return;
    }

    if (plan.action == DropAction::prohibited) {
        // Restrained Windows-native feedback: forbidden cursor (IDC_NO) + compact text badge, zero loud red box.
        drag_indicator.Background(SolidColorBrush(winrt::Windows::UI::ColorHelper::FromArgb(0x00, 0x00, 0x00, 0x00)));
        drag_indicator.Visibility(Visibility::Visible);
        drag_pill.Hide();
        show_badge(L"\u2298 \uc911\ucca9 \ubd88\uac00", true);
        SetCursor(LoadCursorW(nullptr, IDC_NO));
        set_status(L"Prohibited");
        return;
    }

    if (plan.action == DropAction::waiting_dwell) {
        drag_indicator.Background(SolidColorBrush(dark
            ? winrt::Windows::UI::ColorHelper::FromArgb(0x14, 0xFF, 0xFF, 0xFF)
            : winrt::Windows::UI::ColorHelper::FromArgb(0x10, 0x00, 0x00, 0x00)));
        drag_indicator.Visibility(Visibility::Visible);
        hide_badge();
        drag_pill.Hide();
        set_status(L"WaitingDwell");
        return;
    }

    // Center dwell ready (create_group / add_to_group): subtle slot highlight +
    // floating 4-icon horizontal preview pill right above the target taskbar slot!
    drag_indicator.Background(SolidColorBrush(dark
        ? winrt::Windows::UI::ColorHelper::FromArgb(0x20, 0xFF, 0xFF, 0xFF)
        : winrt::Windows::UI::ColorHelper::FromArgb(0x16, 0x00, 0x00, 0x00)));
    drag_indicator.Visibility(Visibility::Visible);
    hide_badge();

    std::vector<std::string> preview_keys;
    const auto source = drag_controller.Source();
    if (plan.action == DropAction::create_group) {
        if (plan.target_id && !plan.target_id->empty()) {
            preview_keys.push_back(*plan.target_id);
        }
        if (source && !source->is_group && !source->id.empty() &&
            std::ranges::find(preview_keys, source->id) == preview_keys.end()) {
            preview_keys.push_back(source->id);
        }
    } else if (plan.action == DropAction::add_to_group && plan.target_id) {
        std::map<std::string_view, std::string_view> key_by_app_id;
        for (const auto& app : settings.apps) {
            key_by_app_id.emplace(app.id, app.app_user_model_id);
        }
        const auto git = std::ranges::find(settings.groups, *plan.target_id, &ConfiguredGroup::id);
        if (git != settings.groups.end()) {
            const std::size_t max_existing = (source && !source->is_group) ? 3u : 4u;
            for (const auto& cid : git->children) {
                if (preview_keys.size() >= max_existing) break;
                if (const auto ait = key_by_app_id.find(cid); ait != key_by_app_id.end()) {
                    std::string k(ait->second);
                    if (!source || k != source->id) {
                        preview_keys.push_back(std::move(k));
                    }
                }
            }
        }
        if (source && !source->is_group && !source->id.empty() && preview_keys.size() < 4u) {
            preview_keys.push_back(source->id);
        }
    }

    if (!preview_keys.empty() && screen_origin) {
        const float scale = static_cast<float>(repeater.XamlRoot().RasterizationScale());
        const int center_sx = static_cast<int>(std::lround(
            screen_origin->X + (plan.target_bounds.x + plan.target_bounds.width * 0.5f) * scale));
        const int top_sy = static_cast<int>(std::lround(
            screen_origin->Y + plan.target_bounds.y * scale));
        std::vector<std::optional<RgbaImage>> preview_icons;
        preview_icons.reserve(preview_keys.size());
        std::string pill_sig = dark ? "D|" : "L|";
        for (const auto& key : preview_keys) {
            auto img = RequestAppIcon(key);
            pill_sig += key + ((img && img->Valid()) ? ":1;" : ":0;");
            preview_icons.push_back(std::move(img));
        }
        drag_pill.Show(center_sx, top_sy, scale, dark, preview_icons, pill_sig);
    } else {
        drag_pill.Hide();
    }
    set_status(plan.action == DropAction::create_group ? L"CreateGroup" : L"AddToGroup");
}

void Presentation::EndDrag(bool commit) {
    const bool was_active = drag_controller.Active();
    const auto source = drag_controller.Source();
    const auto plan = last_drop_plan;
    drag_controller.Cancel();
    drag_press_slot.reset();
    drag_base_slots.clear();
    drag_tracking = false;
    dragged_current_dx = 0.0f;
    last_drop_plan = {};
    last_preview_signature.reset();
    prohibited_since.reset();

    if (dragged_element) {
        try {
            dragged_element.Opacity(1.0);
            Canvas::SetZIndex(dragged_element, dragged_orig_zindex);
        } catch (...) {}
        dragged_element = nullptr;
        dragged_transform = nullptr;
    }
    if (repeater) {
        try { Canvas::SetZIndex(repeater, 0); } catch (...) {}
    }

    if (drag_indicator) {
        drag_indicator.Visibility(Visibility::Collapsed);
        AutomationProperties::SetItemStatus(drag_indicator, L"None");
        if (drag_indicator_peer) {
            AutomationProperties::SetItemStatus(drag_indicator_peer, L"None");
        }
    }
    if (drag_badge) {
        drag_badge.Visibility(Visibility::Collapsed);
    }
    drag_pill.Hide();

    const auto now = Clock::now();
    if (interaction) {
        for (const auto& gid : drag_protected_groups) {
            if ((!menu_open_group || *menu_open_group != gid) &&
                (!jump_list_group || *jump_list_group != gid)) {
                interaction->SetProtected(gid, false, now);
            }
        }
    }
    drag_protected_groups.clear();

    bool submitted_mutation = false;
    if (was_active) {
        last_drag_end = now;
        if (commit && source &&
            (plan.action == DropAction::create_group ||
             plan.action == DropAction::add_to_group ||
             plan.action == DropAction::reorder)) {
            SettingsSnapshot dry_run = settings;
            int seq = 0;
            const auto dry_gen = [&seq]() -> std::optional<std::string> {
                char buf[33]{};
                std::snprintf(buf, sizeof(buf), "8000000000000000000000000000%04x", ++seq);
                return std::string(buf);
            };
            if (ApplyDrop(dry_run, *source, plan, dry_gen)) {
                submitted_mutation = true;
                SubmitDropMutation(*source, plan);
            }
        }
        if (!submitted_mutation) {
            // Smoothly glide dragged element and neighbors back to resting slots.
            StartSlideTransition({});
            OutputDebugStringA(commit ? "TGExt: drag ended without mutation" : "TGExt: drag cancelled");
        }
    }
    UpdateRenderingLoop();
    // Do not immediately arm hover-expand at the drop location; wait for real
    // pointer movement after the drag completes.
    ChangePointer(std::nullopt);
    Update();
}

void Presentation::TickDrag(double dt) {
    if (!running || restoring || pending_restore || !drag_tracking) {
        EndDrag(false);
        return;
    }
    if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0 || (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0) {
        EndDrag(false);
        return;
    }
    const bool lbutton_down = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
    POINT cursor{};
    if (!GetCursorPos(&cursor)) {
        EndDrag(false);
        return;
    }

    if (!drag_controller.Active()) {
        if (!lbutton_down) {
            EndDrag(false);
            return;
        }
        const double dist = std::hypot(
            static_cast<double>(cursor.x - drag_press_screen.x),
            static_cast<double>(cursor.y - drag_press_screen.y));
        if (dist < 8.0 || !drag_press_slot) {
            return;
        }
        const auto now = Clock::now();
        // Keep hover timers paused during the entire drag so hovering over other
        // groups while dragging an app or group never expands them.
        if (timer) {
            timer.Stop();
        }
        pointer_group.reset();
        if (interaction) {
            interaction->SetPointer(std::nullopt, now);
        }
        // Collapse the dragged group (if expanded) and any transient hover-expanded
        // groups that do not own the dragged app so dragging feels clean and calm.
        std::vector<std::string> to_collapse;
        for (const auto& gid : expanded_set) {
            const bool is_dragged_group = drag_press_slot->is_group && gid == drag_press_slot->id;
            const bool is_source_parent = !drag_press_slot->is_group &&
                drag_press_slot->parent_group_id && *drag_press_slot->parent_group_id == gid;
            const bool is_hover_only = interaction && interaction->State(gid) == ExpansionState::hover;
            if (is_dragged_group || (!is_source_parent && is_hover_only)) {
                to_collapse.push_back(gid);
            }
        }
        if (!to_collapse.empty()) {
            for (const auto& gid : to_collapse) {
                if (interaction) {
                    interaction->Collapse(gid);
                }
                expanded_set.erase(gid);
                if (preview_hovered_group && *preview_hovered_group == gid) {
                    preview_hovered_group.reset();
                }
            }
            ReplanAndApply(false, false);
            if (drag_press_slot->is_group) {
                for (const auto& g : current_layout.groups) {
                    if (g.group_id == drag_press_slot->id) {
                        drag_press_slot->bounds = g.bounds;
                        break;
                    }
                }
            } else {
                for (std::size_t i = 0; i < stock_entries.size() && i < current_layout.native_slots.size(); ++i) {
                    if (!current_layout.native_slots[i].hide &&
                        stock_entries[i].item.app_key == drag_press_slot->id) {
                        drag_press_slot->bounds = current_layout.native_slots[i].bounds;
                        break;
                    }
                }
            }
        }
        drag_base_slots = BuildDragSlots();
        drag_controller.Begin(*drag_press_slot, now);

        dragged_element = FindElementForSlot(*drag_press_slot);
        dragged_current_dx = 0.0f;
        if (dragged_element) {
            const bool is_native = !drag_press_slot->is_group &&
                get_class_name(dragged_element) == L"Taskbar.TaskListButton";
            dragged_orig_zindex = Canvas::GetZIndex(dragged_element);
            Canvas::SetZIndex(dragged_element, 10);
            if (is_native && repeater) {
                Canvas::SetZIndex(repeater, 5);
            }
            // Match Windows 11 native taskbar drag: keep dragged icon crisp and opaque (Opacity 1.0).
            dragged_element.Opacity(1.0);
            dragged_transform = EnsureSlideTransform(dragged_element, is_native);
        }

        // Protect remaining expanded groups during drag so drop targets stay stable (SPEC Section 5).
        drag_protected_groups.clear();
        if (interaction) {
            for (const auto& gid : expanded_set) {
                interaction->SetProtected(gid, true, now);
                drag_protected_groups.push_back(gid);
            }
        }
        OutputDebugStringA("TGExt: drag started");
    }

    if (screen_origin) {
        const auto scale = static_cast<float>(repeater.XamlRoot().RasterizationScale());
        const float lx = (static_cast<float>(cursor.x) - screen_origin->X) / scale;
        const float ly = (static_cast<float>(cursor.y) - screen_origin->Y) / scale;

        const auto& slots = drag_base_slots.empty() ? BuildDragSlots() : drag_base_slots;
        if (dragged_transform && drag_press_slot) {
            float min_left = 0.0f;
            float max_left = std::max(0.0f, stock_size.Width - drag_press_slot->bounds.width);
            if (!slots.empty()) {
                float strip_min = slots.front().bounds.x;
                float strip_max_r = slots.front().bounds.x + slots.front().bounds.width;
                for (const auto& s : slots) {
                    if (s.bounds.width > 0) {
                        strip_min = std::min(strip_min, s.bounds.x);
                        strip_max_r = std::max(strip_max_r, s.bounds.x + s.bounds.width);
                    }
                }
                min_left = std::max(0.0f, strip_min - 8.0f);
                max_left = std::min(max_left, std::max(min_left, strip_max_r - drag_press_slot->bounds.width + 8.0f));
            }
            // Match native Windows 11 1:1 cursor tracking on the dragged icon (zero rubber-band lag).
            const float desired_left = std::clamp(lx - drag_pointer_offset_x, min_left, max_left);
            dragged_current_dx = desired_left - drag_press_slot->bounds.x;
            dragged_transform.TranslateX(dragged_current_dx);
        }

        const auto now = Clock::now();
        last_drop_plan = drag_controller.Evaluate(settings, slots, lx, ly, now);
        if (last_drop_plan.action == DropAction::prohibited) {
            if (!prohibited_since) {
                prohibited_since = now;
            }
        } else {
            prohibited_since.reset();
        }
        ApplyLiveDragPreview(last_drop_plan);
        UpdateDragIndicator(last_drop_plan);
    }

    if (!lbutton_down) {
        EndDrag(true);
    }
}

std::optional<std::string> Presentation::HitTestGroup(Point point, bool& hit_live_member) const {
    hit_live_member = false;
    for (const auto& g : current_layout.groups) {
        if (Contains(g.bounds, point)) {
            return g.group_id;
        }
        if (g.overflowed &&
            (Contains(g.scroll_left_bounds, point) || Contains(g.scroll_right_bounds, point))) {
            return g.group_id;
        }
        for (const auto& member_rect : g.member_bounds) {
            if (Contains(member_rect, point)) {
                // Distinguish live native members from dormant launch buttons for preview retention.
                const bool is_dormant = std::ranges::any_of(current_layout.dormant_buttons,
                    [&](const PlannedDormantButton& d) {
                        return d.group_id == g.group_id && Contains(d.bounds, point);
                    });
                hit_live_member = !is_dormant;
                return g.group_id;
            }
        }
    }
    return std::nullopt;
}

std::optional<std::string> Presentation::PointerGroupUnderCursor() const {
    POINT cursor{};
    if (!GetCursorPos(&cursor)) {
        return pointer_group;
    }
    if (!screen_origin) {
        const auto taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
        if (pointer_group && taskbar && GetAncestor(WindowFromPoint(cursor), GA_ROOT) == taskbar) {
            return pointer_group;
        }
        return std::nullopt;
    }
    const auto scale = static_cast<float>(repeater.XamlRoot().RasterizationScale());
    const Point local{
        (static_cast<float>(cursor.x) - screen_origin->X) / scale,
        (static_cast<float>(cursor.y) - screen_origin->Y) / scale,
    };
    bool hit_live = false;
    if (auto group = HitTestGroup(local, hit_live)) {
        return group;
    }
    if (preview_hovered_group && expanded_set.contains(*preview_hovered_group)) {
        const auto window = WindowFromPoint(cursor);
        wchar_t window_class[64]{};
        if (window && GetWindowThreadProcessId(window, nullptr) == GetCurrentThreadId() &&
            GetClassNameW(window, window_class, std::size(window_class)) &&
            std::wcscmp(window_class, L"XamlExplorerHostIslandWindow") == 0) {
            return preview_hovered_group;
        }
    }
    return std::nullopt;
}

constexpr Milliseconds post_drag_hover_grace{850};

void Presentation::HandlePointer(const PointerRoutedEventArgs& args, std::optional<std::string_view> forced_group) {
    if (!running || restoring || pending_restore || drag_tracking || drag_controller.Active() ||
        (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
        return;
    }
    if (last_drag_end != Clock::time_point{} && Clock::now() - last_drag_end < post_drag_hover_grace) {
        ChangePointer(std::nullopt);
        return;
    }
    const auto point = args.GetCurrentPoint(repeater).Position();
    POINT cursor{};
    if (GetCursorPos(&cursor)) {
        const auto scale = static_cast<float>(repeater.XamlRoot().RasterizationScale());
        screen_origin = Point{cursor.x - point.X * scale, cursor.y - point.Y * scale};
    }
    if (forced_group) {
        preview_hovered_group.reset();
        ChangePointer(std::string(*forced_group));
        return;
    }
    bool hit_live = false;
    auto hit = HitTestGroup(point, hit_live);
    if (hit && hit_live && expanded_set.contains(*hit)) {
        preview_hovered_group = *hit;
    } else if (!hit) {
        // Keep preview_hovered_group until cursor actually leaves both member and preview.
        if (!PointerGroupUnderCursor()) {
            preview_hovered_group.reset();
        }
    } else {
        preview_hovered_group.reset();
    }
    ChangePointer(std::move(hit));
}

void Presentation::ChangePointer(std::optional<std::string> target) {
    if (pointer_group == target) {
        return;
    }
    pointer_group = std::move(target);
    if (interaction) {
        interaction->SetPointer(pointer_group ? std::optional<std::string_view>{*pointer_group} : std::nullopt,
            Clock::now());
        Update();
    }
}

void CALLBACK OnJumpListWindowEvent(HWINEVENTHOOK hook, DWORD event, HWND window, LONG object, LONG child, DWORD, DWORD) {
    auto* state = presentation.get();
    if (!running || !state || state->restoring || state->pending_restore ||
        object != OBJID_WINDOW || child != CHILDID_SELF) {
        return;
    }
    try {
        if (hook == state->jump_list_focus_hook && event == EVENT_SYSTEM_FOREGROUND) {
            state->JumpListForegroundChanged();
        } else if (hook == state->jump_list_hide_hook && event == EVENT_OBJECT_HIDE &&
            window == state->jump_list_window) {
            state->StopJumpListWatch();
            state->ChangePointer(state->PointerGroupUnderCursor());
            state->Update();
        }
    } catch (...) {
        QueueRestore(*state);
    }
}

void Presentation::BeginJumpList(const ContextRequestedEventArgs& args) {
    if (!running || restoring || pending_restore || expanded_set.empty() || jump_list_focus_hook || !interaction) {
        return;
    }
    auto source = args.OriginalSource().try_as<DependencyObject>();
    std::string matched_aumid;
    for (; source && source != repeater; source = VisualTreeHelper::GetParent(source)) {
        if (matched_aumid.empty()) {
            matched_aumid = ExtractAppId(source.try_as<UIElement>());
        }
    }
    if (!source || matched_aumid.empty()) {
        return;
    }
    // Find which expanded group owns matched_aumid.
    std::optional<std::string> owner_group;
    for (const auto& app : settings.apps) {
        if (app.app_user_model_id == matched_aumid) {
            if (const auto parent = FindParent(settings, app.id); parent && *parent &&
                expanded_set.contains(**parent)) {
                owner_group = **parent;
            }
            break;
        }
    }
    if (!owner_group) {
        return;
    }
    jump_list_focus_hook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND,
        nullptr, OnJumpListWindowEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
    if (jump_list_focus_hook) {
        const auto now = Clock::now();
        jump_list_group = *owner_group;
        jump_list_pending = now + Milliseconds{1500};
        interaction->SetProtected(*owner_group, true, now);
        JumpListForegroundChanged();
    }
}

void Presentation::JumpListForegroundChanged() {
    const auto foreground = GetForegroundWindow();
    if (jump_list_window) {
        if (foreground == jump_list_window) {
            return;
        }
        StopJumpListWatch();
        ChangePointer(PointerGroupUnderCursor());
    } else if (const auto thread = JumpListWindowThread(foreground)) {
        jump_list_hide_hook = SetWinEventHook(EVENT_OBJECT_HIDE, EVENT_OBJECT_HIDE,
            nullptr, OnJumpListWindowEvent, 0, thread, WINEVENT_OUTOFCONTEXT);
        if (jump_list_hide_hook && GetForegroundWindow() == foreground && IsWindowVisible(foreground)) {
            jump_list_window = foreground;
            jump_list_pending.reset();
            OutputDebugStringA("TGExt: native Jump List opened");
        } else {
            StopJumpListWatch();
        }
    }
    Update();
}

void Presentation::StopJumpListWatch() {
    if (jump_list_hide_hook) {
        UnhookWinEvent(jump_list_hide_hook);
        jump_list_hide_hook = nullptr;
    }
    if (jump_list_focus_hook) {
        UnhookWinEvent(jump_list_focus_hook);
        jump_list_focus_hook = nullptr;
    }
    if (jump_list_window) {
        OutputDebugStringA("TGExt: native Jump List closed");
    }
    jump_list_window = nullptr;
    jump_list_pending.reset();
    if (jump_list_group && interaction) {
        if (!menu_open_group || *menu_open_group != *jump_list_group) {
            interaction->SetProtected(*jump_list_group, false, Clock::now());
        }
    }
    jump_list_group.reset();
}

void Presentation::HandlePointerWheel(const PointerRoutedEventArgs& args) {
    if (!running || restoring || pending_restore || drag_controller.Active()) {
        return;
    }
    const auto pt_info = args.GetCurrentPoint(repeater);
    const int wheel_delta = pt_info.Properties().MouseWheelDelta();
    if (wheel_delta == 0) {
        return;
    }
    bool hit_live = false;
    const auto gid = HitTestGroup(pt_info.Position(), hit_live);
    if (!gid) {
        return;
    }
    for (const auto& g : current_layout.groups) {
        if (g.group_id == *gid && g.overflowed) {
            args.Handled(true);
            ScrollExpandedGroup(*gid, wheel_delta < 0 ? +1 : -1);
            return;
        }
    }
}

void Presentation::Update() {
    if (!running || restoring || pending_restore || !interaction || drag_tracking || drag_controller.Active()) {
        return;
    }
    timer.Stop();
    const auto now = Clock::now();
    if (jump_list_pending && *jump_list_pending <= now) {
        StopJumpListWatch();
    }
    interaction->Advance(now);

    std::set<std::string> next_expanded;
    for (const auto& group : settings.groups) {
        if (interaction->State(group.id) != ExpansionState::collapsed) {
            next_expanded.insert(group.id);
        }
    }
    if (next_expanded != expanded_set) {
        // Track expansion recency for F05 overflow auto-collapse priority.
        for (const auto& gid : next_expanded) {
            if (!expanded_set.contains(gid)) {
                std::erase(expand_order, gid);
                expand_order.push_back(gid);
            }
        }
        std::erase_if(expand_order, [&](const std::string& gid) {
            return !next_expanded.contains(gid);
        });
        expanded_set = std::move(next_expanded);
        if (preview_hovered_group && !expanded_set.contains(*preview_hovered_group)) {
            preview_hovered_group.reset();
        }
        if (!ReplanAndApply(true)) {
            return;
        }
        UpdateGroupIndicators();
    }

    const auto deadline = jump_list_pending ? jump_list_pending : interaction->NextDeadline();
    if (deadline) {
        timer.Interval(std::max(Milliseconds{1}, std::chrono::ceil<Milliseconds>(*deadline - now)));
        timer.Start();
    } else if (!expanded_set.empty() && !jump_list_window && !menu_open_group &&
               (pointer_group || preview_hovered_group)) {
        timer.Interval(Milliseconds{180});
        timer.Start();
    }
}

void Presentation::Restore() {
    restoring = true;
    if (jump_list_focus_hook || jump_list_hide_hook) {
        StopJumpListWatch();
    }
    if (context_registered) {
        frame.RemoveHandler(UIElement::ContextRequestedEvent(), context_handler);
        context_registered = false;
    }
    context_handler = nullptr;
    if (arranging == this) {
        arranging = nullptr;
    }
    if (timer) {
        timer.Stop();
        if (timer_tick) {
            timer.Tick(timer_tick);
            timer_tick = {};
        }
    }
    if (refresh_timer) {
        refresh_timer.Stop();
        if (refresh_tick) {
            refresh_timer.Tick(refresh_tick);
            refresh_tick = {};
        }
    }
    if (state_timer) {
        state_timer.Stop();
        if (state_tick) {
            state_timer.Tick(state_tick);
            state_tick = {};
        }
    }
    if (frame_timer) {
        frame_timer.Stop();
        if (frame_tick) {
            frame_timer.Tick(frame_tick);
            frame_tick = {};
        }
    }
    if (high_res_timer_active) {
        SetHighResTimerPeriod(false);
        high_res_timer_active = false;
    }
    drag_tracking = false;
    drag_controller.Cancel();
    drag_press_slot.reset();
    drag_base_slots.clear();
    last_preview_signature.reset();
    drag_protected_groups.clear();
    ClearAllSlideTransforms();
    RestoreNativeLayoutAnimations();
    if (drag_indicator && frame) {
        auto children = frame.Children();
        std::uint32_t idx{};
        if (children.IndexOf(drag_indicator, idx)) {
            children.RemoveAt(idx);
        }
        drag_indicator = nullptr;
        drag_indicator_peer = nullptr;
    }
    editor_flyout_open = false;
    if (active_editor_flyout) {
        try { active_editor_flyout.Hide(); } catch (...) {}
        active_editor_flyout = nullptr;
    }
    drag_pill.Destroy();
    if (drag_badge && frame) {
        auto children = frame.Children();
        std::uint32_t idx{};
        if (children.IndexOf(drag_badge, idx)) {
            children.RemoveAt(idx);
        }
        drag_badge = nullptr;
        drag_badge_text = nullptr;
    }
    if (pointer_press_registered) {
        frame.RemoveHandler(UIElement::PointerPressedEvent(), pointer_press_handler);
        pointer_press_registered = false;
    }
    pointer_press_handler = nullptr;
    if (pointer_release_registered) {
        frame.RemoveHandler(UIElement::PointerReleasedEvent(), pointer_release_handler);
        pointer_release_registered = false;
    }
    pointer_release_handler = nullptr;
    if (wheel_registered) {
        frame.RemoveHandler(UIElement::PointerWheelChangedEvent(), wheel_handler);
        wheel_registered = false;
    }
    wheel_handler = nullptr;
    if (stability_timer) {
        stability_timer.Stop();
        if (stability_tick) {
            stability_timer.Tick(stability_tick);
            stability_tick = {};
        }
    }
    if (source_changed) {
        native_view.CollectionChanged(source_changed);
        source_changed = {};
    }
    if (layout_updated) {
        repeater.LayoutUpdated(layout_updated);
        layout_updated = {};
    }
    if (size_changed) {
        repeater.SizeChanged(size_changed);
        size_changed = {};
    }
    if (xaml_root_changed) {
        try {
            if (const auto xr = repeater ? repeater.XamlRoot() : XamlRoot{nullptr}) {
                xr.Changed(xaml_root_changed);
            }
        } catch (...) {}
        xaml_root_changed = {};
    }
    for (std::size_t index = 0; index < pointer_events.size(); ++index) {
        if (pointer_registered[index]) {
            frame.RemoveHandler(pointer_events[index](), index == 2 ? pointer_exit_handler : pointer_handler);
            pointer_registered[index] = false;
        }
    }
    pointer_handler = nullptr;
    pointer_exit_handler = nullptr;
    ClearVisuals();
    if (const auto view = repeater ? repeater.ItemsSourceView() : ItemsSourceView{nullptr}) {
        for (int idx = 0; idx < view.Count() && idx < 64; ++idx) {
            try {
                if (const auto el = repeater.TryGetElement(idx)) {
                    el.Opacity(1.0);
                    el.IsHitTestVisible(true);
                }
            } catch (...) {}
        }
    }
    if (applied) {
        if (original_update_task_group_bounds && last_taskbar_controller && !last_native_bounds.empty()) {
            auto restored_bounds = last_native_bounds;
            MsvcRectVector vec{restored_bounds.data(), restored_bounds.data() + restored_bounds.size(),
                restored_bounds.data() + restored_bounds.size()};
            in_bounds_push = true;
            try {
                original_update_task_group_bounds(last_taskbar_controller, &vec, last_bounds_range, last_bounds_flag);
            } catch (...) {}
            in_bounds_push = false;
        }
        last_taskbar_controller = nullptr;
        last_native_bounds.clear();
        if (native_arranger) {
            repeater.InvalidateArrange();
        }
        applied = false;
        OutputDebugStringA("TGExt: native taskbar restored");
    }
}
