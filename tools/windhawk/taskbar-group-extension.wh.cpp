// ==WindhawkMod==
// @id              taskbar-group-extension
// @name            Taskbar Group Extension
// @description     Native Windows 11 inline taskbar group extension driven by shared settings.json
// @version         0.46
// @include         %SystemRoot%\explorer.exe
// @architecture    amd64
// ==/WindhawkMod==

#include "adapter/explorer_build.h"
#include "interaction/drag_controller.h"
#include "interaction/expansion_controller.h"
#include "layout/strip_layout.h"
#include "runtime/group_runtime.h"
#include "runtime/recovery_guard.h"
#include "settings/settings_mutator.h"
#include "settings/settings_snapshot.h"

#undef GetCurrentTime
#define WH_WINRT_WINUI2
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Input.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Automation.Peers.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Hosting.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Interop.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.h>

#include <propsys.h>
#include <robuffer.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace taskbar_group;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Foundation::Collections;
using namespace winrt::Windows::UI::Core;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Automation;
using namespace winrt::Windows::UI::Xaml::Automation::Peers;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Controls::Primitives;
using namespace winrt::Windows::UI::Xaml::Input;
using namespace winrt::Windows::UI::Xaml::Media;
using Microsoft::UI::Xaml::Controls::ItemsRepeater;
using Microsoft::UI::Xaml::Controls::ItemsRepeaterElementClearingEventArgs;
using Microsoft::UI::Xaml::Controls::ItemsRepeaterElementPreparedEventArgs;
using Microsoft::UI::Xaml::Controls::ItemsSourceView;
using Microsoft::UI::Xaml::Controls::IVirtualizingLayoutOverrides;
using Microsoft::UI::Xaml::Controls::Layout;
using Microsoft::UI::Xaml::Controls::VirtualizingLayoutContext;

constexpr auto prepared_symbol = L"?OnElementPrepared@TaskbarFrame@implementation@Taskbar@winrt@@"
    L"AEAAXAEBUItemsRepeater@Controls@Xaml@UI@Microsoft@4@AEBUItemsRepeaterElementPreparedEventArgs@67894@@Z";
constexpr auto clearing_symbol = L"?OnElementClearing@TaskbarFrame@implementation@Taskbar@winrt@@"
    L"AEAAXAEBUItemsRepeater@Controls@Xaml@UI@Microsoft@4@AEBUItemsRepeaterElementClearingEventArgs@67894@@Z";
constexpr auto arrange_symbol = L"?ArrangeOverride@?$produce@UTaskbarCollapsibleLayout@implementation@Taskbar@winrt@@"
    L"UIVirtualizingLayoutOverrides@Controls@Xaml@UI@Microsoft@4@@impl@winrt@@UEAAHPEAXUSize@Foundation@Windows@3@PEAU4563@@Z";
constexpr auto button_enter_symbol = L"?OnPointerEntered@TaskListButton@implementation@Taskbar@winrt@@"
    L"QEAAXAEBUPointerRoutedEventArgs@Input@Xaml@UI@Windows@4@@Z";
constexpr auto button_active_symbol = L"?IsActive@TaskListButton@implementation@Taskbar@winrt@@QEAAX_N@Z";
constexpr auto button_visual_state_symbol = L"?ApplyIconVisualState@TaskListButton@implementation@Taskbar@winrt@@AEAAXXZ";
constexpr auto button_drag_started_symbol = L"?OnDragStartedGesture@TaskListButton@implementation@Taskbar@winrt@@AEAAXUPoint@Foundation@Windows@4@@Z";
constexpr auto button_update_bounds_symbol = L"?UpdateBounds@TaskListButtonHandlers@implementation@Taskbar@winrt@@CAXAEBUIInspectable@Foundation@Windows@4@@Z";
constexpr auto button_handle_context_symbol = L"?HandleContextRequested@TaskListButtonHandlers@implementation@Taskbar@winrt@@SAXAEBUUIElement@Xaml@UI@Windows@4@AEBUContextRequestedEventArgs@Input@6784@@Z";
constexpr auto update_task_group_bounds_symbol = L"?UpdateTaskGroupBounds@TaskbarController@implementation@Taskbar@winrt@@QEAAXAEBV?$vector@URect@Foundation@Windows@winrt@@V?$allocator@URect@Foundation@Windows@winrt@@@std@@@std@@U?$pair@II@6@_N@Z";

#include "ext/runtime_helpers.inl"
#include "ext/icon_renderer.inl"
#include "ext/presentation_state.inl"
#include "ext/visuals_and_layout.inl"
#include "ext/animation_and_bounds.inl"
#include "ext/drag_and_interaction.inl"

enum class AttachOutcome { attached, retry, abort };
void LogButtonStateProbeOnce(const UIElement& element);

AttachOutcome Attach(const ItemsRepeater& repeater) {
    if (presentation) {
        return AttachOutcome::attached;
    }
    std::optional<SettingsSnapshot> snapshot;
    {
        const std::scoped_lock lock(settings_lock);
        snapshot = latest_settings;
    }
    if (!snapshot || !snapshot->enabled) {
        return AttachOutcome::abort;
    }
    if (!repeater.XamlRoot() || repeater.FlowDirection() != FlowDirection::LeftToRight) {
        return AttachOutcome::retry;
    }
    const auto source = repeater.ItemsSource();
    const auto view = repeater.ItemsSourceView();
    const auto layout = repeater.Layout();
    const auto item_template = repeater.ItemTemplate();
    if (!source || !view || !layout || !item_template || view.Count() < 1 || view.Count() > 64) {
        return AttachOutcome::retry;
    }
    if (get_class_name(item_template) != L"Taskbar.TaskbarItemTemplateSelector" ||
        get_class_name(layout) != L"Taskbar.TaskbarCollapsibleLayout") {
        OutputDebugStringA("TGExt: unsupported stock surface");
        return AttachOutcome::abort;
    }
    const auto stock_size = repeater.RenderSize();
    if (stock_size.Width <= 0 || stock_size.Height <= 0) {
        return AttachOutcome::retry;
    }

    std::vector<LiveStockEntry> entries;
    std::map<std::string, StripRect> bounds_cache;
    entries.reserve(view.Count());
    bool any_valid_button = false;
    for (int index = 0; index < view.Count(); ++index) {
        const auto model = view.GetAt(index);
        if (!model) {
            return AttachOutcome::retry;
        }
        const auto element = repeater.TryGetElement(index);
        const auto app_key = ExtractAppId(element);
        const auto bounds = StockBounds(repeater, element.try_as<FrameworkElement>());
        if (!app_key.empty() && bounds.width > 0 && bounds.height > 0) {
            any_valid_button = true;
            bounds_cache[app_key] = bounds;
            LogButtonStateProbeOnce(element);
        }
        entries.push_back({model, StripNativeItem{app_key, bounds, FixedNativeSlot(element), true}});
    }
    if (!any_valid_button) {
        return AttachOutcome::retry;
    }

    auto next = std::make_unique<Presentation>(repeater, *snapshot);
    next->native_source = source;
    next->native_view = ItemsSourceView(source);
    next->native_layout = layout;
    next->native_arranger = layout.try_as<IVirtualizingLayoutOverrides>();
    if (!next->native_arranger) {
        OutputDebugStringA("TGExt: native arranger interface unavailable");
        return AttachOutcome::abort;
    }
    next->frame = VisualTreeHelper::GetParent(repeater).try_as<Grid>();
    if (!next->frame || next->frame.RowDefinitions().Size() > 1 || next->frame.ColumnDefinitions().Size() > 1 ||
        Grid::GetRow(repeater) != 0 || Grid::GetColumn(repeater) != 0) {
        OutputDebugStringA("TGExt: native grid has no shared row for groups");
        return AttachOutcome::abort;
    }
    next->stock_entries = std::move(entries);
    next->cached_app_bounds = std::move(bounds_cache);
    next->stock_size = stock_size;
    next->last_rasterization_scale = repeater.XamlRoot() ? repeater.XamlRoot().RasterizationScale() : 1.0;
    next->BuildInteractionController();

    // Validate collapsed plan before mutating XAML visual tree.
    if (!PlanMultiGroupStrip(next->settings, next->BuildPlannerInput(), {}, stock_size.Width, stock_size.Height)) {
        return AttachOutcome::retry;
    }

    next->timer = DispatcherTimer();
    next->refresh_timer = DispatcherTimer();
    next->refresh_timer.Interval(Milliseconds{100});
    next->state_timer = DispatcherTimer();
    next->state_timer.Interval(Milliseconds{80});
    next->frame_timer = DispatcherTimer();
    next->frame_timer.Interval(Milliseconds{8});
    next->stability_timer = DispatcherTimer();
    next->stability_timer.Interval(Milliseconds{3000});

    next->drag_indicator = Border();
    next->drag_indicator.CornerRadius({4, 4, 4, 4});
    next->drag_indicator.HorizontalAlignment(HorizontalAlignment::Left);
    next->drag_indicator.VerticalAlignment(VerticalAlignment::Top);
    next->drag_indicator.IsHitTestVisible(false);
    next->drag_indicator.Visibility(Visibility::Collapsed);
    Canvas::SetZIndex(next->drag_indicator, 3);
    next->drag_indicator_peer = TextBlock();
    AutomationProperties::SetAutomationId(next->drag_indicator_peer, L"TaskbarGroupDropPreview");
    AutomationProperties::SetName(next->drag_indicator_peer, L"Taskbar Group Drop Preview");
    AutomationProperties::SetItemStatus(next->drag_indicator_peer, L"None");
    next->drag_indicator_peer.Text(L" ");
    next->drag_indicator_peer.Opacity(0.0);
    next->drag_indicator_peer.IsHitTestVisible(false);
    next->drag_indicator.Child(next->drag_indicator_peer);

    next->drag_badge = Border();
    next->drag_badge.CornerRadius({10, 10, 10, 10});
    next->drag_badge.BorderThickness({1, 1, 1, 1});
    next->drag_badge.Padding({7, 1, 7, 2});
    next->drag_badge.Height(20);
    next->drag_badge.HorizontalAlignment(HorizontalAlignment::Left);
    next->drag_badge.VerticalAlignment(VerticalAlignment::Top);
    next->drag_badge.IsHitTestVisible(false);
    next->drag_badge.Visibility(Visibility::Collapsed);
    Canvas::SetZIndex(next->drag_badge, 15);
    next->drag_badge_text = TextBlock();
    next->drag_badge_text.FontSize(11.0);
    next->drag_badge_text.VerticalAlignment(VerticalAlignment::Center);
    next->drag_badge_text.IsHitTestVisible(false);
    next->drag_badge.Child(next->drag_badge_text);

    presentation = std::move(next);
    auto& state = *presentation;
    try {
        state.SyncGroupVisuals();
        if (!state.ReplanAndApply(false)) {
            state.Restore();
            presentation.reset();
            return AttachOutcome::retry;
        }
        state.source_changed = state.native_view.CollectionChanged([&state](const auto&, const auto&) {
            try {
                if (state.refresh_timer && !state.restoring && !state.pending_restore) {
                    state.ScheduleRefresh();
                } else {
                    QueueRestore(state);
                }
            } catch (...) {
                QueueRestore(state);
            }
        });
        state.size_changed = repeater.SizeChanged([&state](const auto&, const auto&) {
            if (!running || state.restoring || state.pending_restore) {
                return;
            }
            try {
                state.screen_origin.reset();
                state.stock_resync_needed = true;
                if (!state.arranging_inline) {
                    state.repeater.InvalidateArrange();
                }
            } catch (...) {}
        });
        if (const auto xaml_root = repeater.XamlRoot()) {
            state.xaml_root_changed = xaml_root.Changed([&state](const auto&, const auto&) {
                if (!running || state.restoring || state.pending_restore) {
                    return;
                }
                try {
                    state.screen_origin.reset();
                    state.stock_resync_needed = true;
                    if (!state.arranging_inline) {
                        state.repeater.InvalidateArrange();
                    }
                } catch (...) {}
            });
        }
        state.layout_updated = repeater.LayoutUpdated([&state](const auto&, const auto&) {
            if (!running || state.restoring || state.pending_restore) {
                return;
            }
            try {
                if (state.repeater.Layout() != state.native_layout) {
                    QueueRestore(state);
                    return;
                }
                if (state.inline_arranged) {
                    if (!state.pending_native_commit) {
                        state.PositionOverlays();
                        if (state.pending_overlay_commit) {
                            state.CommitPendingOverlaySlides();
                        }
                    }
                    if (state.bounds_sync_needed && state.active_slides.empty() &&
                        !state.pending_native_commit && !state.pending_overlay_commit &&
                        !state.drag_controller.Active()) {
                        state.bounds_sync_needed = false;
                        state.SyncNativeButtonBounds();
                    }
                }
                if (!state.layout_checked && state.inline_arranged) {
                    state.layout_checked = true;
                    OutputDebugStringA("TGExt: stock layout arranged with multi-group inline slots");
                    if (state.stability_timer && !state.stability_scheduled) {
                        state.stability_scheduled = true;
                        state.stability_timer.Start();
                    }
                }
            } catch (...) {
                QueueRestore(state);
            }
        });
        state.applied = true;
        state.PositionOverlays();
        arranging = &state;
        repeater.InvalidateArrange();
        OutputDebugStringA("TGExt: multi-group extension attached to native taskbar grid");

        state.stability_tick = state.stability_timer.Tick([&state](const auto&, const auto&) {
            state.stability_timer.Stop();
            if (!running || state.restoring || state.pending_restore ||
                !state.applied || !state.layout_checked || state.stability_confirmed) {
                return;
            }
            state.stability_confirmed = true;
            if (confirm_work) {
                SubmitThreadpoolWork(confirm_work);
            }
        });
        state.refresh_tick = state.refresh_timer.Tick([&state](const auto&, const auto&) {
            try {
                state.RefreshStock();
            } catch (...) {
                QueueRestore(state);
            }
        });
        state.state_tick = state.state_timer.Tick([&state](const auto&, const auto&) {
            try {
                state.UpdateGroupIndicators();
            } catch (...) {}
        });
        state.frame_tick = state.frame_timer.Tick([&state](const auto&, const auto&) {
            try {
                state.OnRenderFrame();
            } catch (...) {
                state.active_slides.clear();
                if (state.drag_tracking) {
                    state.EndDrag(false);
                }
                state.UpdateRenderingLoop();
            }
        });
        state.frame.Children().Append(state.drag_indicator);
        state.frame.Children().Append(state.drag_badge);
        state.pointer_press_handler = box_value(PointerEventHandler([&state](const auto&, const PointerRoutedEventArgs& args) {
            try {
                state.HandlePointerPressed(args);
            } catch (...) {}
        }));
        state.frame.AddHandler(UIElement::PointerPressedEvent(), state.pointer_press_handler, true);
        state.pointer_press_registered = true;
        state.pointer_release_handler = box_value(PointerEventHandler([&state](const auto&, const PointerRoutedEventArgs&) {
            try {
                if (running && !state.restoring && !state.pending_restore && state.drag_tracking) {
                    state.EndDrag(state.drag_controller.Active());
                }
            } catch (...) {}
        }));
        state.frame.AddHandler(UIElement::PointerReleasedEvent(), state.pointer_release_handler, true);
        state.pointer_release_registered = true;
        state.wheel_handler = box_value(PointerEventHandler([&state](const auto&, const PointerRoutedEventArgs& args) {
            try {
                state.HandlePointerWheel(args);
            } catch (...) {}
        }));
        state.frame.AddHandler(UIElement::PointerWheelChangedEvent(), state.wheel_handler, true);
        state.wheel_registered = true;
        state.UpdateGroupIndicators();
        state.timer_tick = state.timer.Tick([&state](const auto&, const auto&) {
            try {
                if (!running || state.restoring || state.pending_restore ||
                    state.drag_tracking || state.drag_controller.Active() ||
                    (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
                    return;
                }
                if (state.last_drag_end != Clock::time_point{} &&
                    Clock::now() - state.last_drag_end < post_drag_hover_grace) {
                    state.ChangePointer(std::nullopt);
                    return;
                }
                auto current = state.PointerGroupUnderCursor();
                if (current == state.pointer_group) {
                    state.Update();
                } else {
                    state.ChangePointer(std::move(current));
                }
            } catch (...) {
                QueueRestore(state);
            }
        });
        state.pointer_handler = box_value(PointerEventHandler([&state](const auto&, const PointerRoutedEventArgs& args) {
            try {
                state.HandlePointer(args, std::nullopt);
            } catch (...) {
                QueueRestore(state);
            }
        }));
        state.pointer_exit_handler = box_value(PointerEventHandler([&state](const auto&, const PointerRoutedEventArgs&) {
            try {
                if (running && !state.restoring && !state.pending_restore &&
                    !state.drag_tracking && !state.drag_controller.Active()) {
                    if (state.last_drag_end != Clock::time_point{} &&
                        Clock::now() - state.last_drag_end < post_drag_hover_grace) {
                        state.ChangePointer(std::nullopt);
                        return;
                    }
                    state.ChangePointer(state.PointerGroupUnderCursor());
                }
            } catch (...) {
                QueueRestore(state);
            }
        }));
        for (std::size_t index = 0; index < pointer_events.size(); ++index) {
            state.frame.AddHandler(pointer_events[index](),
                index == 2 ? state.pointer_exit_handler : state.pointer_handler, true);
            state.pointer_registered[index] = true;
        }
        state.context_handler = box_value(TypedEventHandler<UIElement, ContextRequestedEventArgs>(
            [&state](const UIElement&, const ContextRequestedEventArgs& args) {
                try {
                    state.BeginJumpList(args);
                } catch (...) {
                    QueueRestore(state);
                }
            }));
        state.frame.AddHandler(UIElement::ContextRequestedEvent(), state.context_handler, true);
        state.context_registered = true;
        return AttachOutcome::attached;
    } catch (...) {
        state.Restore();
        presentation.reset();
        throw;
    }
}

void StartAttachAttempt(weak_ref<ItemsRepeater> weak, Milliseconds delay) {
    StopAttachTimer();
    attach_timer = DispatcherTimer();
    attach_timer.Interval(delay);
    attach_tick = attach_timer.Tick([weak](const auto&, const auto&) {
        try {
            StopAttachTimer();
            if (!running || presentation) {
                return;
            }
            if (auto strip = weak.get()) {
                ++attach_attempts;
                const auto outcome = Attach(strip);
                if (outcome == AttachOutcome::retry && attach_attempts < 20) {
                    StartAttachAttempt(weak, Milliseconds{450});
                }
            }
        } catch (...) {
            OutputDebugStringA("TGExt: attach exception");
        }
    });
    attach_timer.Start();
}

void DiscoverRepeater(const ItemsRepeater& repeater) {
    if (!running || repeater.Name() != L"TaskbarFrameRepeater") {
        return;
    }
    const auto dispatcher = repeater.Dispatcher();
    {
        const std::scoped_lock lock(dispatcher_lock);
        if (!running) {
            return;
        }
        owner_dispatcher = make_agile(dispatcher);
    }
    cached_repeater = make_weak(repeater);
    if (presentation) {
        return;
    }
    if (attach_queued) {
        return;
    }
    attach_queued = true;
    dispatcher.RunAsync(CoreDispatcherPriority::Normal, [weak = make_weak(repeater)] {
        attach_queued = false;
        if (!running || presentation || (attach_timer && attach_timer.IsEnabled())) {
            return;
        }
        try {
            attach_attempts = 0;
            StartAttachAttempt(weak, Milliseconds{350});
        } catch (...) {
            OutputDebugStringA("TGExt: attach timer failed");
        }
    });
}

void WINAPI OnPrepared(void* frame, const ItemsRepeater& repeater, const ItemsRepeaterElementPreparedEventArgs& args) {
    original_prepared(frame, repeater, args);
    try {
        if (!running) {
            return;
        }
        if (presentation && !presentation->restoring && !presentation->pending_restore &&
            presentation->repeater == repeater) {
            presentation->ScheduleRefresh();
            return;
        }
        DiscoverRepeater(repeater);
    } catch (...) {
        attach_queued = false;
    }
}

void LogButtonStateProbeOnce(const UIElement& element) {
    static bool logged = false;
    if (logged || !element) {
        return;
    }
    logged = true;
    try {
        std::string summary = "TGExt: button-probe:";
        // Inspect immediate template root VisualStateGroups and RunningIndicator rectangle.
        if (VisualTreeHelper::GetChildrenCount(element) > 0) {
            if (const auto root = VisualTreeHelper::GetChild(element, 0).try_as<FrameworkElement>()) {
                const auto groups = VisualStateManager::GetVisualStateGroups(root);
                for (std::uint32_t i = 0; i < groups.Size(); ++i) {
                    const auto g = groups.GetAt(i);
                    const auto cur = g.CurrentState();
                    summary += " " + WideToUtf8(g.Name()) + "=" +
                        (cur ? WideToUtf8(cur.Name()) : std::string("none"));
                }
            }
        }
        OutputDebugStringA(summary.c_str());
    } catch (...) {}
}

ItemsRepeater FindTaskbarFrameRepeater(const UIElement& root) {
    if (!root) {
        return nullptr;
    }
    std::vector<DependencyObject> queue;
    queue.reserve(256);
    queue.push_back(root);
    for (std::size_t i = 0; i < queue.size() && i < 256; ++i) {
        const auto current = queue[i];
        if (const auto rep = current.try_as<ItemsRepeater>()) {
            if (rep.Name() == L"TaskbarFrameRepeater") {
                return rep;
            }
        }
        const int count = VisualTreeHelper::GetChildrenCount(current);
        for (int c = 0; c < count && queue.size() < 256; ++c) {
            queue.push_back(VisualTreeHelper::GetChild(current, c));
        }
    }
    return nullptr;
}

void WINAPI OnButtonPointerEntered(void* button, const PointerRoutedEventArgs& args) {
    original_button_enter(button, args);
    if (!running || presentation || attach_queued) {
        return;
    }
    try {
        if (const auto source = args.OriginalSource().try_as<UIElement>()) {
            if (const auto xaml_root = source.XamlRoot()) {
                if (const auto strip = FindTaskbarFrameRepeater(xaml_root.Content())) {
                    DiscoverRepeater(strip);
                }
            }
        }
    } catch (...) {}
}

void WINAPI OnButtonIsActive(void* button, bool active) {
    original_button_active(button, active);
    if (running && presentation && !presentation->restoring && !presentation->pending_restore) {
        presentation->ScheduleStateSync();
    }
}

void WINAPI OnButtonVisualState(void* button) {
    original_button_visual_state(button);
    if (running && presentation && !presentation->restoring && !presentation->pending_restore) {
        presentation->ScheduleStateSync();
    }
}

void WINAPI OnButtonDragStarted(void* button, Point point) {
    if (running && presentation && !presentation->restoring && !presentation->pending_restore &&
        presentation->drag_tracking) {
        // Suppress Windows's built-in taskbar drag reorder while our drag
        // controller tracks the pointer so native pin order is not altered.
        return;
    }
    original_button_drag_started(button, point);
}

void WINAPI OnButtonHandleContextRequested(const UIElement& sender, const ContextRequestedEventArgs& args) {
    if (running && presentation && !presentation->restoring && !presentation->pending_restore) {
        try {
            presentation->PushAdjustedTaskGroupBounds();
            if (button_update_bounds && sender) {
                const IInspectable insp = sender;
                button_update_bounds(insp);
            }
        } catch (...) {}
    }
    original_button_handle_context(sender, args);
}

void WINAPI OnUpdateTaskGroupBounds(
    void* controller, const MsvcRectVector* bounds_vec, std::uint64_t range, bool flag) {
    auto* state = presentation.get();
    if (!running.load(std::memory_order_acquire) || !state || state->restoring ||
        state->pending_restore || state->in_bounds_push || !bounds_vec || !bounds_vec->first ||
        bounds_vec->last < bounds_vec->first || bounds_vec->end < bounds_vec->last) {
        original_update_task_group_bounds(controller, bounds_vec, range, flag);
        return;
    }
    const auto count = static_cast<std::size_t>(bounds_vec->last - bounds_vec->first);
    if (count == 0 || count > 64) {
        original_update_task_group_bounds(controller, bounds_vec, range, flag);
        return;
    }
    try {
        state->last_taskbar_controller = controller;
        state->last_native_bounds.assign(bounds_vec->first, bounds_vec->last);
        state->last_bounds_range = range;
        state->last_bounds_flag = flag;
        if (!state->bounds_hook_logged) {
            state->bounds_hook_logged = true;
            char msg[128]{};
            std::snprintf(msg, sizeof(msg), "TGExt: intercepted UpdateTaskGroupBounds count=%zu stock=%zu firstX=%.1f",
                count, state->stock_entries.size(), bounds_vec->first[0].X);
            OutputDebugStringA(msg);
        }
        auto adjusted = state->BuildAdjustedTaskGroupBounds(state->last_native_bounds);
        MsvcRectVector adj_vec{adjusted.data(), adjusted.data() + adjusted.size(), adjusted.data() + adjusted.size()};
        state->in_bounds_push = true;
        original_update_task_group_bounds(controller, &adj_vec, range, flag);
        state->in_bounds_push = false;
        return;
    } catch (...) {
        state->in_bounds_push = false;
    }
    original_update_task_group_bounds(controller, bounds_vec, range, flag);
}

void WINAPI OnClearing(void* frame, const ItemsRepeater& repeater, const ItemsRepeaterElementClearingEventArgs& args) {
    original_clearing(frame, repeater, args);
}

HRESULT WINAPI OnArrange(void* layout, void* context, Size final_size, Size* result) {
    const auto status = original_arrange(layout, context, final_size, result);
    if (!SUCCEEDED(status) || !running.load(std::memory_order_acquire)) {
        return status;
    }
    auto* state = arranging;
    if (state && !state->restoring && !state->pending_restore && !state->arranging_inline &&
        get_abi(state->native_arranger) == layout) {
        state->arranging_inline = true;
        try {
            state->SyncNativeGeometryDuringArrange(final_size);
            state->ArrangeInline();
        } catch (...) {
            QueueRestore(*state);
        }
        state->arranging_inline = false;
        return status;
    }
    // Hot-attach discovery: obtain TaskbarFrameRepeater from an already-running
    // taskbar without closing or relaunching any application.
    if (!presentation && !attach_queued && context) {
        try {
            VirtualizingLayoutContext ctx{nullptr};
            copy_from_abi(ctx, context);
            if (ctx && ctx.ItemCount() > 0) {
                if (const auto child = ctx.GetOrCreateElementAt(0)) {
                    if (const auto strip = VisualTreeHelper::GetParent(child).try_as<ItemsRepeater>()) {
                        DiscoverRepeater(strip);
                    }
                }
            }
        } catch (...) {}
    }
    return status;
}

void PostIconRefreshToUi() {
    CoreDispatcher dispatcher{nullptr};
    {
        const std::scoped_lock lock(dispatcher_lock);
        if (owner_dispatcher) {
            dispatcher = owner_dispatcher.get();
        }
    }
    if (!dispatcher) {
        return;
    }
    try {
        dispatcher.RunAsync(CoreDispatcherPriority::Normal, [] {
            if (!running || uninitializing || !presentation || presentation->restoring || presentation->pending_restore) {
                return;
            }
            presentation->RefreshVisualIcons();
            if (presentation->drag_controller.Active()) {
                presentation->UpdateDragIndicator(presentation->last_drop_plan);
            }
        });
    } catch (...) {}
}

void PostSettingsReloadToUi(std::optional<SettingsSnapshot> next) {
    {
        const std::scoped_lock lock(settings_lock);
        latest_settings = next;
    }
    CoreDispatcher dispatcher{nullptr};
    {
        const std::scoped_lock lock(dispatcher_lock);
        if (owner_dispatcher) {
            dispatcher = owner_dispatcher.get();
        }
    }
    if (!dispatcher || !running.load(std::memory_order_acquire)) {
        return;
    }
    try {
        dispatcher.RunAsync(CoreDispatcherPriority::Normal, [next = std::move(next)]() mutable {
            if (!running) {
                return;
            }
            if (!next || !next->enabled) {
                StopAttachTimer();
                if (presentation) {
                    OutputDebugStringA("TGExt: settings disabled or invalid; reverting to native taskbar");
                    presentation->Restore();
                    presentation.reset();
                }
                return;
            }
            if (presentation && !presentation->restoring && !presentation->pending_restore) {
                presentation->ApplyNewSettings(std::move(*next));
            } else if (auto strip = cached_repeater.get()) {
                attach_attempts = 0;
                StartAttachAttempt(cached_repeater, Milliseconds{150});
            }
        });
    } catch (...) {}
}

DWORD WINAPI SettingsWatcherThread(void*) {
    PWSTR raw_local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &raw_local)) || !raw_local) {
        return 0;
    }
    std::wstring dir(raw_local);
    CoTaskMemFree(raw_local);
    dir += L"\\TaskbarGroupExtension\\settings";
    CreateDirectoryW((dir.substr(0, dir.rfind(L'\\'))).c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);

    const HANDLE change = FindFirstChangeNotificationW(
        dir.c_str(), FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE);
    if (change == INVALID_HANDLE_VALUE) {
        return 0;
    }
    HANDLE waits[2]{watcher_stop_event.get(), change};
    while (!uninitializing.load(std::memory_order_acquire)) {
        const DWORD signaled = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        if (signaled != WAIT_OBJECT_0 + 1) {
            break;
        }
        // Debounce atomic temp-file + ReplaceFileW sequence.
        if (WaitForSingleObject(watcher_stop_event.get(), 140) != WAIT_TIMEOUT) {
            break;
        }
        PostSettingsReloadToUi(ReadCurrentUserSettings());
        if (!FindNextChangeNotification(change)) {
            break;
        }
    }
    FindCloseChangeNotification(change);
    return 0;
}

winrt::handle shell_hook_thread{nullptr};
std::atomic<HWND> shell_hook_hwnd{nullptr};
UINT shell_hook_msg{0};

void PostStateSyncToUi() {
    CoreDispatcher dispatcher{nullptr};
    {
        const std::scoped_lock lock(dispatcher_lock);
        if (owner_dispatcher) {
            dispatcher = owner_dispatcher.get();
        }
    }
    if (!dispatcher || !running.load(std::memory_order_acquire)) {
        return;
    }
    try {
        dispatcher.RunAsync(CoreDispatcherPriority::Normal, [] {
            if (running && presentation && !presentation->restoring && !presentation->pending_restore) {
                presentation->ScheduleStateSync();
            }
        });
    } catch (...) {}
}

LRESULT CALLBACK ShellHookAttentionWndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    if (shell_hook_msg != 0 && msg == shell_hook_msg && running.load(std::memory_order_acquire)) {
        const auto target = reinterpret_cast<HWND>(lparam);
        bool changed = false;
        if (wparam == HSHELL_FLASH && target && IsWindow(target)) {
            const auto aumid = ResolveWindowAumid(target);
            if (!aumid.empty()) {
                const std::scoped_lock alock(attention_lock);
                auto& slot = flashing_windows[target];
                if (slot != aumid) {
                    slot = aumid;
                    changed = true;
                }
            }
        } else if (wparam == HSHELL_WINDOWACTIVATED || wparam == HSHELL_RUDEAPPACTIVATED) {
            const auto aumid = (target && IsWindow(target)) ? ResolveWindowAumid(target) : std::wstring{};
            const std::scoped_lock alock(attention_lock);
            for (auto it = flashing_windows.begin(); it != flashing_windows.end(); ) {
                if (it->first == target || (!aumid.empty() && MatchesAumidOrExeWide(it->second, aumid))) {
                    it = flashing_windows.erase(it);
                    changed = true;
                } else {
                    ++it;
                }
            }
        } else if (wparam == HSHELL_WINDOWDESTROYED && target) {
            const std::scoped_lock alock(attention_lock);
            if (flashing_windows.erase(target) > 0) {
                changed = true;
            }
        }
        if (changed) {
            PostStateSyncToUi();
        }
        return 0;
    }
    if (msg == WM_CLOSE) {
        DestroyWindow(hwnd);
        return 0;
    }
    if (msg == WM_DESTROY) {
        DeregisterShellHookWindow(hwnd);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

DWORD WINAPI ShellHookAttentionThread(void*) {
    constexpr PCWSTR kCls = L"TaskbarGroupExtShellHookWnd";
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<PCWSTR>(&ShellHookAttentionWndProc), &self);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = ShellHookAttentionWndProc;
    wc.hInstance = self;
    wc.lpszClassName = kCls;
    RegisterClassExW(&wc);

    shell_hook_msg = RegisterWindowMessageW(L"SHELLHOOK");
    const HWND hwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kCls, L"", WS_POPUP,
        0, 0, 0, 0, nullptr, nullptr, self, nullptr);
    if (!hwnd) {
        UnregisterClassW(kCls, self);
        return 0;
    }
    shell_hook_hwnd.store(hwnd, std::memory_order_release);
    RegisterShellHookWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    shell_hook_hwnd.store(nullptr, std::memory_order_release);
    UnregisterClassW(kCls, self);
    {
        const std::scoped_lock alock(attention_lock);
        flashing_windows.clear();
    }
    return 0;
}

void StopShellHookAttentionMonitor() {
    if (const HWND hwnd = shell_hook_hwnd.load(std::memory_order_acquire)) {
        PostMessageW(hwnd, WM_CLOSE, 0, 0);
    }
    if (shell_hook_thread) {
        WaitForSingleObject(shell_hook_thread.get(), 3000);
        shell_hook_thread.close();
    }
}

void StartSettingsWatcher() {
    watcher_stop_event.attach(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (watcher_stop_event) {
        watcher_thread.attach(CreateThread(nullptr, 0, SettingsWatcherThread, nullptr, 0, nullptr));
    }
    if (!shell_hook_thread) {
        shell_hook_thread.attach(CreateThread(nullptr, 0, ShellHookAttentionThread, nullptr, 0, nullptr));
    }
}

struct TaskbarSymbols {
    void* prepared{};
    void* clearing{};
    void* arrange{};
    void* button_enter{};
    void* button_active{};
    void* button_visual_state{};
    void* button_drag_started{};
    void* button_update_bounds{};
    void* button_handle_context{};
    void* update_task_group_bounds{};
};

std::optional<TaskbarSymbols> ResolveTaskbarSymbols() {
    const auto module = GetModuleHandleW(L"Taskbar.View.dll");
    const WH_FIND_SYMBOL_OPTIONS options{sizeof(options), nullptr, TRUE};
    WH_FIND_SYMBOL symbol{};
    const auto search = module ? Wh_FindFirstSymbol(module, &options, &symbol) : nullptr;
    if (!search) {
        OutputDebugStringA("TGExt: startup: could not enumerate Taskbar.View symbols");
        return std::nullopt;
    }
    TaskbarSymbols found;
    do {
        if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, prepared_symbol) == 0) {
            found.prepared = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, clearing_symbol) == 0) {
            found.clearing = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, arrange_symbol) == 0) {
            found.arrange = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, button_enter_symbol) == 0) {
            found.button_enter = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, button_active_symbol) == 0) {
            found.button_active = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, button_visual_state_symbol) == 0) {
            found.button_visual_state = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, button_drag_started_symbol) == 0) {
            found.button_drag_started = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, button_update_bounds_symbol) == 0) {
            found.button_update_bounds = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, button_handle_context_symbol) == 0) {
            found.button_handle_context = symbol.address;
        } else if (symbol.symbolDecorated && std::wcscmp(symbol.symbolDecorated, update_task_group_bounds_symbol) == 0) {
            found.update_task_group_bounds = symbol.address;
        }
    } while ((!found.prepared || !found.clearing || !found.arrange ||
              !found.button_enter || !found.button_active || !found.button_visual_state ||
              !found.button_drag_started || !found.button_update_bounds ||
              !found.button_handle_context || !found.update_task_group_bounds) &&
        Wh_FindNextSymbol(search, &symbol));
    Wh_FindCloseSymbol(search);
    if (!found.prepared || !found.clearing || !found.arrange ||
        found.prepared == found.clearing || found.arrange == found.prepared || found.arrange == found.clearing) {
        OutputDebugStringA("TGExt: startup: expected Taskbar.View symbols were not found");
        return std::nullopt;
    }
    return found;
}

bool CreateReadinessEvent() {
    wchar_t name[64]{};
    std::swprintf(name, std::size(name), L"Local\\TaskbarGroupExtensionReady-%lu", GetCurrentProcessId());
    const auto event = CreateEventW(nullptr, TRUE, FALSE, name);
    if (!event || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (event) {
            CloseHandle(event);
        }
        OutputDebugStringA("TGExt: startup: could not create readiness event");
        return false;
    }
    hooks_ready.attach(event);
    return true;
}

bool RegisterTaskbarHooks(const TaskbarSymbols& symbols) {
    if (!Wh_SetFunctionHook(symbols.prepared, reinterpret_cast<void*>(OnPrepared), reinterpret_cast<void**>(&original_prepared)) ||
        !Wh_SetFunctionHook(symbols.clearing, reinterpret_cast<void*>(OnClearing), reinterpret_cast<void**>(&original_clearing)) ||
        !Wh_SetFunctionHook(symbols.arrange, reinterpret_cast<void*>(OnArrange), reinterpret_cast<void**>(&original_arrange))) {
        OutputDebugStringA("TGExt: startup: could not register taskbar hooks");
        return false;
    }
    if (symbols.button_enter) {
        if (!Wh_SetFunctionHook(symbols.button_enter, reinterpret_cast<void*>(OnButtonPointerEntered),
                reinterpret_cast<void**>(&original_button_enter))) {
            OutputDebugStringA("TGExt: startup: could not register button enter hook");
            return false;
        }
    }
    if (symbols.button_active) {
        Wh_SetFunctionHook(symbols.button_active, reinterpret_cast<void*>(OnButtonIsActive),
            reinterpret_cast<void**>(&original_button_active));
    }
    if (symbols.button_visual_state) {
        Wh_SetFunctionHook(symbols.button_visual_state, reinterpret_cast<void*>(OnButtonVisualState),
            reinterpret_cast<void**>(&original_button_visual_state));
    }
    if (symbols.button_drag_started) {
        Wh_SetFunctionHook(symbols.button_drag_started, reinterpret_cast<void*>(OnButtonDragStarted),
            reinterpret_cast<void**>(&original_button_drag_started));
    }
    if (symbols.button_update_bounds) {
        button_update_bounds = reinterpret_cast<ButtonUpdateBoundsFn>(symbols.button_update_bounds);
    }
    if (symbols.button_handle_context) {
        Wh_SetFunctionHook(symbols.button_handle_context, reinterpret_cast<void*>(OnButtonHandleContextRequested),
            reinterpret_cast<void**>(&original_button_handle_context));
    }
    if (symbols.update_task_group_bounds) {
        Wh_SetFunctionHook(symbols.update_task_group_bounds, reinterpret_cast<void*>(OnUpdateTaskGroupBounds),
            reinterpret_cast<void**>(&original_update_task_group_bounds));
    }
    if (button_update_bounds && symbols.button_handle_context && symbols.update_task_group_bounds) {
        OutputDebugStringA("TGExt: button bounds sync enabled");
    }
    return true;
}

bool EqualsInsensitive(std::wstring_view a, std::wstring_view b) {
    return a.size() == b.size() &&
        CompareStringOrdinal(a.data(), static_cast<int>(a.size()), b.data(), static_cast<int>(b.size()), TRUE) == CSTR_EQUAL;
}

bool IsTargetTaskbarModuleName(LPCWSTR path) {
    if (!path || !*path) {
        return false;
    }
    const std::wstring_view text(path);
    const auto pos = text.find_last_of(L"\\/");
    const auto base = pos == std::wstring_view::npos ? text : text.substr(pos + 1);
    return EqualsInsensitive(base, L"Taskbar.View.dll") ||
        EqualsInsensitive(base, L"taskbar.dll") ||
        EqualsInsensitive(base, L"Microsoft.UI.Xaml.dll");
}

void TryDeferredActivate() {
    if (!deferred_waiting.load(std::memory_order_acquire) || uninitializing.load(std::memory_order_acquire)) {
        return;
    }
    std::unique_lock lock(deferred_lock, std::try_to_lock);
    if (!lock.owns_lock() || !deferred_waiting.load(std::memory_order_acquire) ||
        uninitializing.load(std::memory_order_acquire)) {
        return;
    }
    const auto shell_window = GetShellWindow();
    DWORD shell_pid{};
    if (shell_window) {
        if (!GetWindowThreadProcessId(shell_window, &shell_pid) || shell_pid != GetCurrentProcessId()) {
            deferred_waiting.store(false, std::memory_order_release);
            return;
        }
    }
    if (!GetModuleHandleW(L"Taskbar.View.dll")) {
        return;
    }
    taskbar_view_seen.store(true, std::memory_order_release);
    if (!shell_window) {
        return;
    }
    const auto build = InspectExplorerBuild();
    if (!build) {
        return;
    }
    if (!MatchesExplorerTarget(*build)) {
        OutputDebugStringA("TGExt: startup: Explorer images do not match the supported build");
        deferred_waiting.store(false, std::memory_order_release);
        return;
    }
    RecoveryDecision decision;
    {
        const std::scoped_lock rlock(recovery_lock);
        decision = CheckRecoveryStartup();
        if (!decision.Allowed() || !decision.next_armed_record) {
            OutputDebugStringA("TGExt: startup: recovery marker prevented activation");
            deferred_waiting.store(false, std::memory_order_release);
            return;
        }
    }
    const auto symbols = ResolveTaskbarSymbols();
    if (!symbols ||
        !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<PCWSTR>(&TryDeferredActivate), &module_lease) ||
        !CreateReadinessEvent()) {
        deferred_waiting.store(false, std::memory_order_release);
        return;
    }
    confirm_work = CreateThreadpoolWork(ConfirmHealthyWorkCallback, nullptr, nullptr);
    mutation_work = CreateThreadpoolWork(SettingsMutationWorkCallback, nullptr, nullptr);
    icon_load_work = CreateThreadpoolWork(IconLoadWorkCallback, nullptr, nullptr);
    if (!confirm_work || !mutation_work || !icon_load_work) {
        deferred_waiting.store(false, std::memory_order_release);
        return;
    }
    {
        const std::scoped_lock rlock(recovery_lock);
        if (uninitializing.load(std::memory_order_acquire) ||
            !WriteRecoveryRecord(*decision.next_armed_record)) {
            deferred_waiting.store(false, std::memory_order_release);
            return;
        }
        armed_record = *decision.next_armed_record;
        recovery_armed = true;
    }
    if (uninitializing.load(std::memory_order_acquire) ||
        !RegisterTaskbarHooks(*symbols) || !Wh_ApplyHookOperations()) {
        deferred_waiting.store(false, std::memory_order_release);
        return;
    }
    running.store(true, std::memory_order_release);
    deferred_waiting.store(false, std::memory_order_release);
    StartSettingsWatcher();
    if (hooks_ready) {
        SetEvent(hooks_ready.get());
    }
    if (decision.kind == RecoveryDecisionKind::allow_auto_recovery) {
        OutputDebugStringA("TGExt: startup: automatic restart recovery activated");
    }
    OutputDebugStringA("TGExt: hooks enabled");
}

HMODULE WINAPI OnLoadLibraryExW(LPCWSTR lib_file_name, HANDLE file, DWORD flags) {
    const auto module = original_load_library_ex(lib_file_name, file, flags);
    if (!module || !deferred_waiting.load(std::memory_order_acquire) || in_load_library_hook) {
        return module;
    }
    if ((flags & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)) != 0) {
        return module;
    }
    if (IsTargetTaskbarModuleName(lib_file_name) ||
        (taskbar_view_seen.load(std::memory_order_acquire) && GetShellWindow() != nullptr)) {
        in_load_library_hook = true;
        TryDeferredActivate();
        in_load_library_hook = false;
    }
    return module;
}

DWORD WINAPI DeferredStartupWatcher(void*) {
    for (int attempt = 0; attempt < 50 && deferred_waiting.load(std::memory_order_acquire) &&
        !uninitializing.load(std::memory_order_acquire); ++attempt) {
        if (deferred_stop_event && WaitForSingleObject(deferred_stop_event.get(), 200) != WAIT_TIMEOUT) {
            break;
        }
        TryDeferredActivate();
    }
    return 0;
}

}  // namespace

BOOL Wh_ModInit() {
    OutputDebugStringA("TGExt: startup: module initialization entered");
    uninitializing.store(false, std::memory_order_release);
    deferred_waiting.store(false, std::memory_order_release);
    taskbar_view_seen.store(false, std::memory_order_release);
    deferred_mode = false;

    const auto shell_window = GetShellWindow();
    DWORD shell_pid{};
    if (shell_window && (!GetWindowThreadProcessId(shell_window, &shell_pid) || shell_pid != GetCurrentProcessId())) {
        OutputDebugStringA("TGExt: startup: Explorer is not the desktop shell");
        return FALSE;
    }

    const bool taskbar_ready_now = shell_window && shell_pid == GetCurrentProcessId() &&
        GetModuleHandleW(L"Taskbar.View.dll") != nullptr;
    if (taskbar_ready_now) {
        const auto build = InspectExplorerBuild();
        if (!build) {
            OutputDebugStringA("TGExt: startup: Explorer image inspection failed");
            return FALSE;
        }
#ifdef TGX_STANDALONE
        // Gate 3 Symbol/ABI runtime verification mode: allow any Windows 11 x64 build (>= 22621)
        // whose Taskbar.View.dll passes exact PDB symbol resolution and live XAML contract probes.
        if (build->build < 22621) {
            OutputDebugStringA("TGExt: startup: unsupported Windows OS build (< 22621)");
            return FALSE;
        }
#else
        if (!MatchesExplorerTarget(*build)) {
            OutputDebugStringA("TGExt: startup: Explorer images do not match the supported build");
            return FALSE;
        }
#endif
    } else
#ifdef TGX_STANDALONE
    {
        // Deferred startup waiting for Taskbar.View.dll on Windows 11.
    }
#else
    if (!MatchesCurrentExplorerProcessTarget()) {
        OutputDebugStringA("TGExt: startup: Explorer images do not match the supported build");
        return FALSE;
    }
#endif

    const auto snapshot = ReadCurrentUserSettings();
    if (!snapshot) {
        OutputDebugStringA("TGExt: startup: invalid or missing shared settings");
        return FALSE;
    }
    if (!snapshot->enabled) {
        OutputDebugStringA("TGExt: startup: shared settings disabled");
        return FALSE;
    }
    {
        const std::scoped_lock lock(settings_lock);
        latest_settings = snapshot;
    }

    const auto decision = CheckRecoveryStartup();
    if (!decision.Allowed() || !decision.next_armed_record) {
        OutputDebugStringA("TGExt: startup: recovery marker prevented activation");
        return FALSE;
    }
    if (decision.kind == RecoveryDecisionKind::allow_auto_recovery) {
        OutputDebugStringA("TGExt: startup: automatic restart recovery approved");
    }

    if (taskbar_ready_now) {
        const auto symbols = ResolveTaskbarSymbols();
        if (!symbols || !CreateReadinessEvent() || !RegisterTaskbarHooks(*symbols)) {
            return FALSE;
        }
        return TRUE;
    }

    const auto kernelbase = GetModuleHandleW(L"kernelbase.dll");
    const auto load_library_ex = kernelbase
        ? reinterpret_cast<void*>(GetProcAddress(kernelbase, "LoadLibraryExW"))
        : nullptr;
    if (!load_library_ex ||
        !Wh_SetFunctionHook(load_library_ex, reinterpret_cast<void*>(OnLoadLibraryExW),
            reinterpret_cast<void**>(&original_load_library_ex))) {
        OutputDebugStringA("TGExt: startup: could not register deferred module hook");
        return FALSE;
    }
    deferred_mode = true;
    OutputDebugStringA("TGExt: startup: waiting for taskbar modules");
    return TRUE;
}

void Wh_ModAfterInit() {
    if (deferred_mode) {
        deferred_stop_event.attach(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        deferred_waiting.store(true, std::memory_order_release);
        TryDeferredActivate();
        if (deferred_waiting.load(std::memory_order_acquire) && deferred_stop_event) {
            deferred_thread.attach(CreateThread(nullptr, 0, DeferredStartupWatcher, nullptr, 0, nullptr));
        }
        return;
    }

    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
            reinterpret_cast<PCWSTR>(&Wh_ModAfterInit), &module_lease)) {
        confirm_work = CreateThreadpoolWork(ConfirmHealthyWorkCallback, nullptr, nullptr);
        mutation_work = CreateThreadpoolWork(SettingsMutationWorkCallback, nullptr, nullptr);
        icon_load_work = CreateThreadpoolWork(IconLoadWorkCallback, nullptr, nullptr);
        if (!confirm_work || !mutation_work || !icon_load_work) {
            return;
        }
        {
            const std::scoped_lock lock(recovery_lock);
            const auto decision = CheckRecoveryStartup();
            if (!decision.Allowed() || !decision.next_armed_record ||
                !WriteRecoveryRecord(*decision.next_armed_record)) {
                OutputDebugStringA("TGExt: startup: could not write recovery marker");
                return;
            }
            armed_record = *decision.next_armed_record;
            recovery_armed = true;
        }
        running.store(true, std::memory_order_release);
        StartSettingsWatcher();
        if (hooks_ready && !SetEvent(hooks_ready.get())) {
            running.store(false, std::memory_order_release);
            return;
        }
        OutputDebugStringA("TGExt: hooks enabled");
    }
}

void Wh_ModBeforeUninit() {
    uninitializing.store(true, std::memory_order_release);
    deferred_waiting.store(false, std::memory_order_release);
    running.store(false, std::memory_order_release);
    if (deferred_stop_event) {
        SetEvent(deferred_stop_event.get());
    }
    if (deferred_thread) {
        WaitForSingleObject(deferred_thread.get(), 4000);
        deferred_thread.close();
    }
    deferred_stop_event.close();
    if (watcher_stop_event) {
        SetEvent(watcher_stop_event.get());
    }
    if (watcher_thread) {
        WaitForSingleObject(watcher_thread.get(), 4000);
        watcher_thread.close();
    }
    watcher_stop_event.close();
    StopShellHookAttentionMonitor();
    {
        const std::scoped_lock lock(deferred_lock);
    }
    if (hooks_ready) {
        ResetEvent(hooks_ready.get());
        hooks_ready.close();
    }
    try {
        CoreDispatcher dispatcher{nullptr};
        {
            const std::scoped_lock lock(dispatcher_lock);
            if (owner_dispatcher) {
                dispatcher = owner_dispatcher.get();
            }
        }
        if (dispatcher) {
            auto restore = dispatcher.RunAsync(CoreDispatcherPriority::Normal, [] {
                StopAttachTimer();
                if (presentation) {
                    presentation->Restore();
                    presentation.reset();
                }
                cached_repeater = nullptr;
            });
            if (restore.wait_for(std::chrono::seconds(4)) != AsyncStatus::Completed) {
                OutputDebugStringA("TGExt: restore timed out; keeping module loaded");
                return;
            }
            restore.GetResults();
        }
        if (icon_load_work) {
            WaitForThreadpoolWorkCallbacks(icon_load_work, TRUE);
            CloseThreadpoolWork(icon_load_work);
            icon_load_work = nullptr;
        }
        if (mutation_work) {
            WaitForThreadpoolWorkCallbacks(mutation_work, TRUE);
            CloseThreadpoolWork(mutation_work);
            mutation_work = nullptr;
        }
        if (confirm_work) {
            WaitForThreadpoolWorkCallbacks(confirm_work, TRUE);
            CloseThreadpoolWork(confirm_work);
            confirm_work = nullptr;
        }
        {
            const std::scoped_lock lock(recovery_lock);
            if (recovery_armed) {
                WriteRecoveryRecord(CleanRecoveryRecord());
                recovery_armed = false;
            }
        }
        if (module_lease) {
            FreeLibrary(module_lease);
            module_lease = nullptr;
        }
    } catch (...) {
        OutputDebugStringA("TGExt: restore failed; keeping module loaded");
    }
}
