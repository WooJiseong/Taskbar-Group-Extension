// Presentation state types, UI-thread lifecycle helpers, and interaction controller wiring.
// Included inside taskbar-group-extension.wh.cpp anonymous namespace.

struct LiveStockEntry {
    IInspectable model{nullptr};
    StripNativeItem item;
};

struct GroupVisual {
    std::string group_id;
    Border tray{nullptr};
    Border tray_divider{nullptr};
    Button button{nullptr};
    Image icon_image{nullptr};
    FontIcon glyph_icon{nullptr};
    TextBlock emoji_text{nullptr};
    Border indicator{nullptr};
    Border badge_dot{nullptr};
    Button scroll_left_btn{nullptr};
    Button scroll_right_btn{nullptr};
    event_token click_token{};
    event_token context_token{};
    event_token scroll_left_token{};
    event_token scroll_right_token{};
    IInspectable enter_handler{nullptr};
    bool enter_registered{};
    GroupPresentation last_presentation{};
    std::string rendered_icon_sig;
};

struct DormantVisual {
    std::string app_id;
    std::string app_key;
    Button button{nullptr};
    Image icon_image{nullptr};
    TextBlock label{nullptr};
    event_token click_token{};
    Clock::time_point last_launch{};
    std::string rendered_icon_sig;
};

struct SlideAnimation {
    UIElement element{nullptr};
    CompositeTransform transform{nullptr};
    float from_dx{};
    float target_dx{};
    bool animate_scale_x{};
    float from_scale_x{1.0f};
    float target_scale_x{1.0f};
    bool animate_opacity{};
    float from_opacity{1.0f};
    float target_opacity{1.0f};
};

struct SuppressedNativeAnim {
    UIElement element{nullptr};
    winrt::Windows::UI::Xaml::Media::Animation::TransitionCollection transitions{nullptr};
    winrt::Windows::UI::Composition::ImplicitAnimationCollection implicit_anims{nullptr};
    UIElement root_child{nullptr};
    winrt::Windows::UI::Composition::ImplicitAnimationCollection root_implicit_anims{nullptr};
};

struct Presentation {
    Presentation(ItemsRepeater strip, SettingsSnapshot initial_settings)
        : repeater(std::move(strip)), settings(std::move(initial_settings)) {}

    ItemsRepeater repeater;
    IInspectable native_source{nullptr};
    ItemsSourceView native_view{nullptr};
    Layout native_layout{nullptr};
    IVirtualizingLayoutOverrides native_arranger{nullptr};
    Grid frame{nullptr};
    SettingsSnapshot settings;
    std::unique_ptr<ExpansionController> interaction;

    std::vector<LiveStockEntry> stock_entries;
    std::map<std::string, StripRect> cached_app_bounds;
    Size stock_size{};
    double last_rasterization_scale{1.0};
    PlannedStripLayout current_layout;
    std::set<std::string> expanded_set;
    std::vector<std::string> expand_order;
    std::map<std::string, std::size_t> group_scroll_offsets;

    std::map<std::string, GroupVisual> group_visuals;
    std::map<std::string, DormantVisual> dormant_visuals;
    bool editor_flyout_open{};
    Flyout active_editor_flyout{nullptr};

    DispatcherTimer timer{nullptr};
    DispatcherTimer refresh_timer{nullptr};
    DispatcherTimer state_timer{nullptr};
    DispatcherTimer frame_timer{nullptr};
    DispatcherTimer stability_timer{nullptr};
    event_token source_changed{};
    event_token layout_updated{};
    event_token size_changed{};
    event_token xaml_root_changed{};
    event_token timer_tick{};
    event_token refresh_tick{};
    event_token state_tick{};
    event_token frame_tick{};
    event_token stability_tick{};
    bool high_res_timer_active{};
    Clock::time_point last_render_frame{};
    IInspectable pointer_handler{nullptr};
    IInspectable pointer_exit_handler{nullptr};
    IInspectable pointer_press_handler{nullptr};
    IInspectable pointer_release_handler{nullptr};
    IInspectable wheel_handler{nullptr};
    IInspectable context_handler{nullptr};
    bool context_registered{};
    bool pointer_press_registered{};
    bool pointer_release_registered{};
    bool wheel_registered{};
    std::array<bool, 3> pointer_registered{};

    // VSync-locked quartic ease-out horizontal slide engine (0% idle CPU).
    std::map<std::string, float> last_rendered_x;
    std::set<std::string> last_committed_expanded_groups;
    std::vector<PlannedNativeSlot> last_arranged_slots;
    std::vector<SuppressedNativeAnim> suppressed_native_anims;
    bool pending_native_commit{};
    bool pending_overlay_commit{};
    bool pending_transition_animate{};
    std::map<std::string, float> pending_start_dx;
    std::set<std::string> pending_fade_in_keys;
    std::map<std::string, float> pending_tray_from_scale;
    std::map<std::string, float> pending_next_x;
    std::vector<SlideAnimation> active_slides;
    std::vector<UIElement> transformed_natives;
    Clock::time_point anim_start{};
    Milliseconds anim_duration{200};
    bool bounds_sync_needed{};
    void* last_taskbar_controller{};
    std::vector<Rect> last_native_bounds;
    std::uint64_t last_bounds_range{};
    bool last_bounds_flag{};
    bool in_bounds_push{};
    bool bounds_hook_logged{};

    // Subtle Windows-native drag feedback (floating 4-icon preview pill + prohibited badge).
    Border drag_indicator{nullptr};
    TextBlock drag_indicator_peer{nullptr};
    Border drag_badge{nullptr};
    TextBlock drag_badge_text{nullptr};
    DragPreviewPillWindow drag_pill;
    DragController drag_controller;
    std::optional<DragTargetSlot> drag_press_slot;
    std::vector<DragTargetSlot> drag_base_slots;
    POINT drag_press_screen{};
    float drag_pointer_offset_x{};
    float dragged_current_dx{};
    UIElement dragged_element{nullptr};
    CompositeTransform dragged_transform{nullptr};
    int dragged_orig_zindex{};
    bool drag_tracking{};
    DropPlan last_drop_plan{};
    std::optional<std::string> last_preview_signature;
    std::optional<Clock::time_point> prohibited_since;
    Clock::time_point last_drag_end{};
    std::vector<std::string> drag_protected_groups;

    bool applied{};
    bool restoring{};
    bool pending_restore{};
    bool layout_checked{};
    bool inline_arranged{};
    bool arranging_inline{};
    bool stock_resync_needed{};
    bool stability_scheduled{};
    bool stability_confirmed{};

    std::optional<std::string> pointer_group;
    std::optional<std::string> preview_hovered_group;
    std::optional<std::string> menu_open_group;
    std::optional<std::string> jump_list_group;
    HWINEVENTHOOK jump_list_focus_hook{};
    HWINEVENTHOOK jump_list_hide_hook{};
    HWND jump_list_window{};
    std::optional<Clock::time_point> jump_list_pending;
    std::optional<Point> screen_origin;

    void BuildInteractionController();
    void SyncGroupVisuals();
    void RefreshVisualIcons();
    void ShowGroupMenuFlyout(const std::string& group_id);
    UIElement BuildRenamePanel(const std::string& group_id, const Flyout& flyout, TextBox& out_box);
    UIElement BuildIconPickerPanel(const std::string& group_id, const Flyout& flyout);
    void ClearVisuals();
    std::vector<StripNativeItem> BuildPlannerInput() const;
    std::vector<std::string_view> CurrentExpandedViews() const;
    bool ReplanAndApply(bool allow_fallback_restore, bool animate = true);
    void ApplyNewSettings(SettingsSnapshot next_settings);
    void SyncNativeGeometryDuringArrange(Size final_size);
    void ArrangeInline();
    void PositionOverlays();
    void ScheduleRefresh();
    void RefreshStock();
    void ScheduleStateSync();
    std::vector<AppRuntimeState> CollectAppRuntimeStates() const;
    void UpdateGroupIndicators();
    void ExecuteGroupBulkAction(const std::string& group_id, BulkAction action);
    void ScrollExpandedGroup(const std::string& group_id, int delta);
    void HandlePointerWheel(const PointerRoutedEventArgs& args);
    std::vector<DragTargetSlot> BuildDragSlots() const;
    bool IsDarkTaskbar() const;
    void StyleTaskbarButton(const Button& btn, bool active_tint = false) const;
    CompositeTransform EnsureSlideTransform(const UIElement& element, bool is_native);
    void SuppressNativeLayoutAnimations(const UIElement& element);
    void RestoreNativeLayoutAnimations();
    void CommitPendingNativeSlides();
    void CommitPendingOverlaySlides();
    void UpdateRenderingLoop();
    void OnRenderFrame();
    void SyncNativeButtonBounds();
    std::vector<Rect> BuildAdjustedTaskGroupBounds(const std::vector<Rect>& native_bounds) const;
    void PushAdjustedTaskGroupBounds();
    void StartSlideTransition(const std::map<std::string, float>& target_dx_by_key);
    void TickSlideAnimation();
    void ClearAllSlideTransforms();
    void ApplyLiveDragPreview(const DropPlan& plan);
    UIElement FindElementForSlot(const DragTargetSlot& slot) const;
    void HandlePointerPressed(const PointerRoutedEventArgs& args);
    void UpdateDragIndicator(const DropPlan& plan);
    void TickDrag(double dt);
    void EndDrag(bool commit);
    std::optional<std::string> HitTestGroup(Point point, bool& hit_live_member) const;
    std::optional<std::string> PointerGroupUnderCursor() const;
    void HandlePointer(const PointerRoutedEventArgs& args, std::optional<std::string_view> forced_group);
    void ChangePointer(std::optional<std::string> target);
    void BeginJumpList(const ContextRequestedEventArgs& args);
    void JumpListForegroundChanged();
    void StopJumpListWatch();
    void Update();
    void Restore();
};

const std::array pointer_events{
    &UIElement::PointerEnteredEvent,
    &UIElement::PointerMovedEvent,
    &UIElement::PointerExitedEvent,
};

// Taskbar UI thread state.
std::unique_ptr<Presentation> presentation;
weak_ref<ItemsRepeater> cached_repeater;
thread_local Presentation* arranging{};
bool attach_queued{};
unsigned attach_attempts{};
DispatcherTimer attach_timer{nullptr};
event_token attach_tick{};

void StopAttachTimer() {
    if (attach_timer) {
        attach_timer.Stop();
        if (attach_tick) {
            attach_timer.Tick(attach_tick);
            attach_tick = {};
        }
        attach_timer = nullptr;
    }
}

void QueueRestore(Presentation& current) noexcept {
    if (current.pending_restore || current.restoring) {
        return;
    }
    current.pending_restore = true;
    try {
        current.repeater.Dispatcher().RunAsync(CoreDispatcherPriority::Normal, [] {
            if (!running || !presentation || !presentation->pending_restore) {
                return;
            }
            try {
                presentation->Restore();
                presentation.reset();
            } catch (...) {
                OutputDebugStringA("TGExt: restore did not complete");
            }
        });
    } catch (...) {
        current.pending_restore = false;
    }
}

void Presentation::BuildInteractionController() {
    std::vector<GroupInteractionSettings> configs;
    configs.reserve(settings.groups.size());
    for (const auto& group : settings.groups) {
        configs.push_back({group.id, settings.InteractionFor(group)});
    }
    interaction = std::make_unique<ExpansionController>(configs);
    expanded_set.clear();
    pointer_group.reset();
    preview_hovered_group.reset();
    menu_open_group.reset();
}
