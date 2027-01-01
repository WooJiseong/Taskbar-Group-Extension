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

void Presentation::SuppressNativeLayoutAnimations(const UIElement& element) {
    if (!element) {
        return;
    }
    try {
        const bool already = std::ranges::any_of(suppressed_native_anims,
            [&element](const SuppressedNativeAnim& item) { return item.element == element; });
        if (!already) {
            SuppressedNativeAnim rec;
            rec.element = element;
            if (const auto tr = element.Transitions(); tr && tr.Size() > 0) {
                rec.transitions = tr;
                element.Transitions(nullptr);
            }
            if (const auto vis = winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(element)) {
                if (const auto im = vis.ImplicitAnimations()) {
                    rec.implicit_anims = im;
                    vis.ImplicitAnimations(nullptr);
                }
            }
            winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::SetImplicitShowAnimation(element, nullptr);
            winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::SetImplicitHideAnimation(element, nullptr);
            if (VisualTreeHelper::GetChildrenCount(element) > 0) {
                if (const auto child = VisualTreeHelper::GetChild(element, 0).try_as<UIElement>()) {
                    if (const auto cvis = winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(child)) {
                        if (const auto cim = cvis.ImplicitAnimations()) {
                            if (cim.HasKey(L"Offset") || cim.HasKey(L"Translation") || cim.HasKey(L"Opacity")) {
                                rec.root_child = child;
                                rec.root_implicit_anims = cim;
                                cvis.ImplicitAnimations(nullptr);
                            }
                        }
                    }
                }
            }
            suppressed_native_anims.push_back(std::move(rec));
        }

        // Stop any native DirectComposition offset/opacity/translation animations that
        // Taskbar.View.dll may have re-armed or explicitly triggered during original_arrange,
        // and reset Translation back to {0, 0, 0} so stopping an active animation never
        // leaves an element frozen at an intermediate animated offset.
        if (const auto vis = winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(element)) {
            if (vis.ImplicitAnimations()) {
                vis.ImplicitAnimations(nullptr);
            }
            vis.StopAnimation(L"Offset");
            vis.StopAnimation(L"Offset.X");
            vis.StopAnimation(L"Offset.Y");
            vis.StopAnimation(L"Opacity");
            vis.StopAnimation(L"Translation");
            vis.StopAnimation(L"Translation.X");
            vis.StopAnimation(L"Translation.Y");
            winrt::Windows::Foundation::Numerics::float3 tr_val{};
            if (vis.Properties().TryGetVector3(L"Translation", tr_val) ==
                winrt::Windows::UI::Composition::CompositionGetValueStatus::Succeeded) {
                vis.Properties().InsertVector3(L"Translation", {0.0f, 0.0f, 0.0f});
            }
        }
        try {
            const auto el_tr = element.Translation();
            if (std::abs(el_tr.x) > 0.01f || std::abs(el_tr.y) > 0.01f || std::abs(el_tr.z) > 0.01f) {
                element.Translation({0.0f, 0.0f, 0.0f});
            }
        } catch (...) {}
        if (VisualTreeHelper::GetChildrenCount(element) > 0) {
            if (const auto child = VisualTreeHelper::GetChild(element, 0).try_as<UIElement>()) {
                if (const auto cvis = winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(child)) {
                    cvis.StopAnimation(L"Offset");
                    cvis.StopAnimation(L"Offset.X");
                    cvis.StopAnimation(L"Offset.Y");
                    cvis.StopAnimation(L"Translation");
                    cvis.StopAnimation(L"Translation.X");
                    cvis.StopAnimation(L"Translation.Y");
                    winrt::Windows::Foundation::Numerics::float3 ctr_val{};
                    if (cvis.Properties().TryGetVector3(L"Translation", ctr_val) ==
                        winrt::Windows::UI::Composition::CompositionGetValueStatus::Succeeded) {
                        cvis.Properties().InsertVector3(L"Translation", {0.0f, 0.0f, 0.0f});
                    }
                }
                try {
                    const auto child_tr = child.Translation();
                    if (std::abs(child_tr.x) > 0.01f || std::abs(child_tr.y) > 0.01f || std::abs(child_tr.z) > 0.01f) {
                        child.Translation({0.0f, 0.0f, 0.0f});
                    }
                } catch (...) {}
            }
        }
    } catch (...) {}
}

void Presentation::RestoreNativeLayoutAnimations() {
    for (auto& rec : suppressed_native_anims) {
        try {
            if (rec.element) {
                if (rec.transitions) {
                    rec.element.Transitions(rec.transitions);
                }
                if (rec.implicit_anims) {
                    if (const auto vis = winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(rec.element)) {
                        vis.ImplicitAnimations(rec.implicit_anims);
                    }
                }
            }
            if (rec.root_child && rec.root_implicit_anims) {
                if (const auto cvis = winrt::Windows::UI::Xaml::Hosting::ElementCompositionPreview::GetElementVisual(rec.root_child)) {
                    cvis.ImplicitAnimations(rec.root_implicit_anims);
                }
            }
        } catch (...) {}
    }
    suppressed_native_anims.clear();
}

void Presentation::CommitPendingNativeSlides() {
    if (!pending_native_commit) {
        return;
    }
    pending_native_commit = false;
    if (drag_controller.Active()) {
        return;
    }

    active_slides.clear();
    for (const auto& el : transformed_natives) {
        if (!el || el == dragged_element) {
            continue;
        }
        if (const auto tr = el.RenderTransform().try_as<CompositeTransform>()) {
            tr.TranslateX(0.0);
        }
    }

    if (!pending_transition_animate) {
        return;
    }

    if (const auto view = repeater ? repeater.ItemsSourceView() : ItemsSourceView{nullptr}) {
        for (int idx = 0; idx < view.Count(); ++idx) {
            const auto el = repeater.TryGetElement(idx);
            if (!el || el == dragged_element) {
                continue;
            }
            const auto model = view.GetAt(idx);
            const auto aumid = ExtractAppId(el);
            const std::string key = NativeItemSlideKey(model, aumid);
            if (key.empty()) {
                continue;
            }
            const auto dx_it = pending_start_dx.find(key);
            const float dx = dx_it != pending_start_dx.end() ? dx_it->second : 0.0f;
            const bool fade_in = pending_fade_in_keys.contains(key);
            if (std::abs(dx) < 0.5f && !fade_in) {
                continue;
            }
            auto tr = EnsureSlideTransform(el, true);
            tr.TranslateX(dx);
            if (fade_in) {
                el.Opacity(0.0);
            }
            active_slides.push_back({
                el, tr, dx, 0.0f,
                false, 1.0f, 1.0f,
                fade_in, fade_in ? 0.0f : 1.0f, 1.0f,
            });
        }
    }
}

void Presentation::CommitPendingOverlaySlides() {
    if (!pending_overlay_commit) {
        return;
    }
    pending_overlay_commit = false;
    last_rendered_x = std::move(pending_next_x);
    last_committed_expanded_groups.clear();
    for (const auto& g : current_layout.groups) {
        if (!g.member_bounds.empty()) {
            last_committed_expanded_groups.insert(g.group_id);
        }
    }

    if (!drag_controller.Active()) {
        for (const auto& [gid, gv] : group_visuals) {
            if (gv.button) {
                if (const auto tr = gv.button.RenderTransform().try_as<CompositeTransform>()) {
                    tr.TranslateX(0.0);
                }
            }
            if (gv.tray) {
                if (const auto tr = gv.tray.RenderTransform().try_as<CompositeTransform>()) {
                    tr.TranslateX(0.0);
                    tr.ScaleX(1.0);
                }
            }
            if (gv.tray_divider) {
                if (const auto tr = gv.tray_divider.RenderTransform().try_as<CompositeTransform>()) {
                    tr.TranslateX(0.0);
                }
                if (gv.tray_divider.Opacity() < 0.99) {
                    gv.tray_divider.Opacity(1.0);
                }
            }
        }
        for (const auto& [aid, dv] : dormant_visuals) {
            if (dv.button) {
                if (const auto tr = dv.button.RenderTransform().try_as<CompositeTransform>()) {
                    tr.TranslateX(0.0);
                }
                if (dv.button.Visibility() == Visibility::Visible && dv.button.Opacity() < 0.99) {
                    dv.button.Opacity(1.0);
                }
            }
        }

        if (pending_transition_animate) {
            for (const auto& g : current_layout.groups) {
                const auto gv_it = group_visuals.find(g.group_id);
                if (gv_it == group_visuals.end()) {
                    continue;
                }
                auto& gv = gv_it->second;
                const auto dx_it = pending_start_dx.find("G:" + g.group_id);
                const float dx = dx_it != pending_start_dx.end() ? dx_it->second : 0.0f;
                const auto tray_it = pending_tray_from_scale.find(g.group_id);
                const bool animate_tray = tray_it != pending_tray_from_scale.end();
                const float from_scale = animate_tray ? tray_it->second : 1.0f;

                if (std::abs(dx) >= 0.5f && gv.button && gv.button != dragged_element &&
                    gv.button.Visibility() == Visibility::Visible) {
                    auto tr = EnsureSlideTransform(gv.button, false);
                    tr.TranslateX(dx);
                    active_slides.push_back({gv.button, tr, dx, 0.0f});
                }
                if (gv.tray && gv.tray.Visibility() == Visibility::Visible &&
                    (std::abs(dx) >= 0.5f || animate_tray)) {
                    auto tr = EnsureSlideTransform(gv.tray, false);
                    gv.tray.RenderTransformOrigin({0.0, 0.5});
                    tr.TranslateX(dx);
                    if (animate_tray) {
                        tr.ScaleX(from_scale);
                    }
                    active_slides.push_back({
                        gv.tray, tr, dx, 0.0f,
                        animate_tray, from_scale, 1.0f,
                        false, 1.0f, 1.0f,
                    });
                }
                if (gv.tray_divider && gv.tray_divider.Visibility() == Visibility::Visible &&
                    (std::abs(dx) >= 0.5f || animate_tray)) {
                    auto tr = EnsureSlideTransform(gv.tray_divider, false);
                    tr.TranslateX(dx);
                    if (animate_tray) {
                        gv.tray_divider.Opacity(0.0);
                    }
                    active_slides.push_back({
                        gv.tray_divider, tr, dx, 0.0f,
                        false, 1.0f, 1.0f,
                        animate_tray, animate_tray ? 0.0f : 1.0f, 1.0f,
                    });
                }
            }
            for (const auto& d : current_layout.dormant_buttons) {
                const auto dv_it = dormant_visuals.find(d.app_id);
                if (dv_it == dormant_visuals.end() || !dv_it->second.button ||
                    dv_it->second.button == dragged_element ||
                    dv_it->second.button.Visibility() != Visibility::Visible) {
                    continue;
                }
                const std::string key = "D:" + d.app_id;
                const auto dx_it = pending_start_dx.find(key);
                const float dx = dx_it != pending_start_dx.end() ? dx_it->second : 0.0f;
                const bool fade_in = pending_fade_in_keys.contains(key);
                if (std::abs(dx) < 0.5f && !fade_in) {
                    continue;
                }
                auto tr = EnsureSlideTransform(dv_it->second.button, false);
                tr.TranslateX(dx);
                if (fade_in) {
                    dv_it->second.button.Opacity(0.0);
                }
                active_slides.push_back({
                    dv_it->second.button, tr, dx, 0.0f,
                    false, 1.0f, 1.0f,
                    fade_in, fade_in ? 0.0f : 1.0f, 1.0f,
                });
            }
        }

        if (!active_slides.empty()) {
            anim_start = Clock::now();
            anim_duration = std::clamp(
                settings.interaction.animation + Milliseconds{15},
                Milliseconds{150},
                Milliseconds{210});
        }
    }

    pending_start_dx.clear();
    pending_fade_in_keys.clear();
    pending_tray_from_scale.clear();
    pending_transition_animate = false;
    UpdateRenderingLoop();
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
                if (slide.animate_scale_x) {
                    const double sx = slide.from_scale_x + (slide.target_scale_x - slide.from_scale_x) * ease;
                    slide.transform.ScaleX(sx);
                }
            }
            if (slide.animate_opacity && slide.element) {
                const double op = slide.from_opacity + (slide.target_opacity - slide.from_opacity) * ease;
                slide.element.Opacity(op);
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
    pending_native_commit = false;
    pending_overlay_commit = false;
    pending_transition_animate = false;
    pending_start_dx.clear();
    pending_fade_in_keys.clear();
    pending_tray_from_scale.clear();
    pending_next_x.clear();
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
                gv.tray.RenderTransformOrigin({0.0, 0.0});
            }
            if (gv.tray_divider) {
                gv.tray_divider.RenderTransform(nullptr);
                gv.tray_divider.Opacity(1.0);
            }
        } catch (...) {}
    }
    for (auto& [aid, dv] : dormant_visuals) {
        try {
            if (dv.button) {
                dv.button.RenderTransform(nullptr);
                dv.button.RenderTransformOrigin({0.0, 0.0});
                dv.button.Opacity(1.0);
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
