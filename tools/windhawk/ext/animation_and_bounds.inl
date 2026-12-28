// 125Hz Windows 11 Fluent slide animation engine and TaskbarController bounds synchronization.
// Included inside taskbar-group-extension.wh.cpp anonymous namespace.

CompositeTransform Presentation::EnsureSlideTransform(const UIElement& element, bool is_native) {
    if (auto existing = element.RenderTransform().try_as<CompositeTransform>()) {
        return existing;
    }
    element.RenderTransformOrigin({0.5, 0.5});
    CompositeTransform tr;
    tr.TranslateX(0.0);
    tr.TranslateY(0.0);
    tr.ScaleX(1.0);
    tr.ScaleY(1.0);
    element.RenderTransform(tr);
    if (is_native) {
        const bool already_tracked = std::ranges::any_of(transformed_natives,
            [&element](const UIElement& item) { return item == element; });
        if (!already_tracked) {
            transformed_natives.push_back(element);
        }
    }
    return tr;
}

void SetHighResTimerPeriod(bool enable) {
    using TimePeriodFn = UINT(WINAPI*)(UINT);
    static const auto winmm = LoadLibraryW(L"winmm.dll");
    static const auto begin_fn = winmm ? reinterpret_cast<TimePeriodFn>(GetProcAddress(winmm, "timeBeginPeriod")) : nullptr;
    static const auto end_fn = winmm ? reinterpret_cast<TimePeriodFn>(GetProcAddress(winmm, "timeEndPeriod")) : nullptr;
    if (enable && begin_fn) {
        begin_fn(1);
    } else if (!enable && end_fn) {
        end_fn(1);
    }
}

void Presentation::UpdateRenderingLoop() {
    const bool need = running && !restoring && !pending_restore &&
        frame_timer && (drag_tracking || !active_slides.empty());
    if (need) {
        if (!high_res_timer_active) {
            SetHighResTimerPeriod(true);
            high_res_timer_active = true;
        }
        if (!frame_timer.IsEnabled()) {
            last_render_frame = Clock::now();
            frame_timer.Start();
        }
    } else {
        if (frame_timer && frame_timer.IsEnabled()) {
            frame_timer.Stop();
        }
        if (high_res_timer_active) {
            SetHighResTimerPeriod(false);
            high_res_timer_active = false;
        }
    }
}

void Presentation::OnRenderFrame() {
    const auto now = Clock::now();
    const double dt = std::clamp(
        std::chrono::duration<double>(now - last_render_frame).count(),
        0.001,
        0.05);
    last_render_frame = now;
    if (drag_tracking) {
        TickDrag(dt);
    }
    if (!active_slides.empty()) {
        TickSlideAnimation();
    }
    UpdateRenderingLoop();
}

void Presentation::SyncNativeButtonBounds() {
    PushAdjustedTaskGroupBounds();
    if (!button_update_bounds || !repeater || restoring || pending_restore) {
        return;
    }
    const auto view = repeater.ItemsSourceView();
    if (!view || view.Count() > 64) {
        return;
    }
    for (int idx = 0; idx < view.Count(); ++idx) {
        const auto el = repeater.TryGetElement(idx);
        if (!el || get_class_name(el) != L"Taskbar.TaskListButton") {
            continue;
        }
        try {
            const IInspectable insp = el;
            button_update_bounds(insp);
        } catch (...) {}
    }
}

std::vector<Rect> Presentation::BuildAdjustedTaskGroupBounds(const std::vector<Rect>& native_bounds) const {
    std::vector<Rect> adjusted = native_bounds;
    if (native_bounds.empty() || stock_entries.empty() ||
        current_layout.native_slots.size() != stock_entries.size()) {
        return adjusted;
    }

    // Map each app_key belonging to a group to its group button bounds so
    // collapsed members also report their group icon rect instead of offscreen.
    std::map<std::string_view, StripRect> group_rect_by_app_key;
    for (const auto& g : current_layout.groups) {
        const auto cfg = std::ranges::find(settings.groups, g.group_id, &ConfiguredGroup::id);
        if (cfg == settings.groups.end()) {
            continue;
        }
        for (const auto& cid : cfg->children) {
            const auto app = std::ranges::find(settings.apps, cid, &ConfiguredApp::id);
            if (app != settings.apps.end()) {
                group_rect_by_app_key.emplace(app->app_user_model_id, g.bounds);
            }
        }
    }

    const auto apply_for_entry = [&](std::size_t out_idx, std::size_t entry_idx) {
        const auto& stock = stock_entries[entry_idx].item;
        const auto& slot = current_layout.native_slots[entry_idx];
        if (stock.bounds.width <= 0 || stock.bounds.height <= 0) {
            return;
        }
        StripRect target = slot.bounds;
        if (slot.hide) {
            if (const auto it = group_rect_by_app_key.find(stock.app_key); it != group_rect_by_app_key.end()) {
                target = it->second;
            } else {
                return;
            }
        }
        if (target.width <= 0 || target.height <= 0) {
            return;
        }
        const auto& orig = native_bounds[out_idx];
        const float scale_x = orig.Width > 0 ? (orig.Width / stock.bounds.width) : 1.0f;
        const float scale_y = orig.Height > 0 ? (orig.Height / stock.bounds.height) : 1.0f;
        adjusted[out_idx].X = orig.X + (target.x - stock.bounds.x) * scale_x;
        adjusted[out_idx].Y = orig.Y + (target.y - stock.bounds.y) * scale_y;
        adjusted[out_idx].Width = target.width * scale_x;
        adjusted[out_idx].Height = target.height * scale_y;
    };

    if (native_bounds.size() == stock_entries.size()) {
        for (std::size_t i = 0; i < native_bounds.size(); ++i) {
            apply_for_entry(i, i);
        }
        return adjusted;
    }

    // Fallback if TaskbarFrame::ChildItemBounds excludes leading non-task items:
    // match by stock X offset relative to the first matching visible button.
    for (std::size_t i = 0; i < native_bounds.size(); ++i) {
        for (std::size_t j = 0; j < stock_entries.size(); ++j) {
            if (stock_entries[j].item.bounds.width > 0 &&
                std::abs(native_bounds[i].X - stock_entries[j].item.bounds.x) <= 2.0f) {
                apply_for_entry(i, j);
                break;
            }
        }
    }
    return adjusted;
}

void Presentation::PushAdjustedTaskGroupBounds() {
    if (!original_update_task_group_bounds || !last_taskbar_controller ||
        last_native_bounds.empty() || in_bounds_push || restoring || pending_restore) {
        return;
    }
    auto adjusted = BuildAdjustedTaskGroupBounds(last_native_bounds);
    MsvcRectVector vec{adjusted.data(), adjusted.data() + adjusted.size(), adjusted.data() + adjusted.size()};
    in_bounds_push = true;
    try {
        original_update_task_group_bounds(last_taskbar_controller, &vec, last_bounds_range, last_bounds_flag);
    } catch (...) {}
    in_bounds_push = false;
}

void Presentation::StartSlideTransition(const std::map<std::string, float>& target_dx_by_key) {
    active_slides.clear();
    const auto queue_item = [&](const std::string& key, const UIElement& el, bool is_native) {
        if (!el || el == dragged_element) {
            return;
        }
        float target_x = 0.0f;
        if (const auto it = target_dx_by_key.find(key); it != target_dx_by_key.end()) {
            target_x = it->second;
        }
        const auto existing = el.RenderTransform().try_as<CompositeTransform>();
        const float cur_x = existing ? static_cast<float>(existing.TranslateX()) : 0.0f;
        if (std::abs(target_x - cur_x) < 0.5f) {
            if (existing) {
                existing.TranslateX(target_x);
            }
            return;
        }
        auto tr = EnsureSlideTransform(el, is_native);
        active_slides.push_back({el, tr, cur_x, target_x});
    };

    for (const auto& [gid, gv] : group_visuals) {
        if (gv.button && gv.button.Visibility() == Visibility::Visible) {
            queue_item("G:" + gid, gv.button, false);
        }
        if (gv.tray && gv.tray.Visibility() == Visibility::Visible) {
            queue_item("G:" + gid, gv.tray, false);
        }
        if (gv.tray_divider && gv.tray_divider.Visibility() == Visibility::Visible) {
            queue_item("G:" + gid, gv.tray_divider, false);
        }
    }
    for (const auto& [aid, dv] : dormant_visuals) {
        if (dv.button && dv.button.Visibility() == Visibility::Visible) {
            queue_item("D:" + aid, dv.button, false);
        }
    }
    if (const auto view = repeater.ItemsSourceView()) {
        for (int idx = 0; idx < view.Count(); ++idx) {
            const auto el = repeater.TryGetElement(idx);
            const auto aumid = ExtractAppId(el);
            if (!aumid.empty()) {
                queue_item("A:" + aumid, el, true);
            }
        }
    }

    if (!active_slides.empty()) {
        anim_start = Clock::now();
        anim_duration = drag_controller.Active()
            ? Milliseconds{160}
            : std::clamp(settings.interaction.animation + Milliseconds{15}, Milliseconds{150}, Milliseconds{210});
    }
    UpdateRenderingLoop();
}

double EvalWindowsFluentEase(double t) {
    // Exact Windows 11 XAML / DirectComposition KeySpline(0.1, 0.9, 0.2, 1.0)
    // used by Taskbar.View.dll for native taskbar icon switching.
    if (t <= 0.0) {
        return 0.0;
    }
    if (t >= 1.0) {
        return 1.0;
    }
    constexpr double x1 = 0.1, y1 = 0.9, x2 = 0.2, y2 = 1.0;
    double u = t;
    for (int i = 0; i < 6; ++i) {
        const double inv = 1.0 - u;
        const double bx = 3.0 * inv * inv * u * x1 + 3.0 * inv * u * u * x2 + u * u * u;
        const double dbx = 3.0 * inv * inv * x1 + 6.0 * inv * u * (x2 - x1) + 3.0 * u * u * (1.0 - x2);
        if (std::abs(dbx) < 1e-6) {
            break;
        }
        u = std::clamp(u - (bx - t) / dbx, 0.0, 1.0);
    }
    const double inv = 1.0 - u;
    return 3.0 * inv * inv * u * y1 + 3.0 * inv * u * u * y2 + u * u * u;
}

void Presentation::TickSlideAnimation() {
    if (active_slides.empty()) {
        return;
    }
    const auto elapsed = std::chrono::duration_cast<std::chrono::duration<double, std::milli>>(
        Clock::now() - anim_start).count();
    const double total = std::max(1.0, static_cast<double>(anim_duration.count()));
    const double t = std::clamp(elapsed / total, 0.0, 1.0);
    const double ease = EvalWindowsFluentEase(t);

    for (auto& slide : active_slides) {
        try {
            if (slide.transform) {
                const double x = slide.from_dx + (slide.target_dx - slide.from_dx) * ease;
                slide.transform.TranslateX(x);
            }
        } catch (...) {}
    }
    if (t >= 1.0) {
        active_slides.clear();
        if (!drag_controller.Active()) {
            bounds_sync_needed = false;
            SyncNativeButtonBounds();
        }
    }
}

void Presentation::ClearAllSlideTransforms() {
    active_slides.clear();
    UpdateRenderingLoop();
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
    for (auto& [gid, gv] : group_visuals) {
        try {
            if (gv.button) {
                gv.button.RenderTransform(nullptr);
                gv.button.RenderTransformOrigin({0.0, 0.0});
            }
            if (gv.tray) {
                gv.tray.RenderTransform(nullptr);
            }
            if (gv.tray_divider) {
                gv.tray_divider.RenderTransform(nullptr);
            }
        } catch (...) {}
    }
    for (auto& [aid, dv] : dormant_visuals) {
        try {
            if (dv.button) {
                dv.button.RenderTransform(nullptr);
                dv.button.RenderTransformOrigin({0.0, 0.0});
            }
        } catch (...) {}
    }
    for (auto& el : transformed_natives) {
        try {
            if (el) {
                el.RenderTransform(nullptr);
                el.RenderTransformOrigin({0.0, 0.0});
            }
        } catch (...) {}
    }
    transformed_natives.clear();
}

