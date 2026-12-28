#include "layout/strip_layout.h"

#include "layout/group_projection.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace taskbar_group {
namespace {

std::optional<StripRect> DefaultSlotMetrics(std::span<const StripNativeItem> items) {
    // Prefer a visible, non-fixed TaskListButton with an app key; fall back to
    // any visible non-fixed native item with positive bounds.
    std::optional<StripRect> fallback;
    for (const auto& item : items) {
        if (!item.visible || item.fixed || item.bounds.width <= 0 || item.bounds.height <= 0) {
            continue;
        }
        if (!item.app_key.empty()) {
            return item.bounds;
        }
        if (!fallback) {
            fallback = item.bounds;
        }
    }
    return fallback;
}

}  // namespace

std::optional<PlannedStripLayout> PlanMultiGroupStrip(
    const SettingsSnapshot& settings,
    std::span<const StripNativeItem> native_items,
    std::span<const std::string_view> expanded_groups,
    float strip_width,
    float strip_height) {
    if (!settings.enabled || strip_width <= 0 || strip_height <= 0) {
        return std::nullopt;
    }
    const auto slot_metrics = DefaultSlotMetrics(native_items);
    if (!slot_metrics) {
        return std::nullopt;
    }

    std::vector<ResolvedNativeItem> resolved;
    resolved.reserve(native_items.size());
    for (const auto& item : native_items) {
        resolved.push_back({item.app_key, item.visible});
    }

    const auto projection = BuildConfiguredProjection(settings, resolved, expanded_groups);
    if (!projection) {
        return std::nullopt;
    }

    // Build lookup maps for group membership and app metadata.
    std::map<std::string_view, const ConfiguredApp*> app_by_key;
    for (const auto& app : settings.apps) {
        app_by_key.emplace(app.app_user_model_id, &app);
    }
    std::map<std::string_view, std::string_view> group_by_app_key;
    std::map<std::string_view, std::optional<StripRect>> first_visible_member_rect;
    for (const auto& group : settings.groups) {
        std::optional<StripRect> first_rect;
        for (const auto& child_id : group.children) {
            const auto app_it = std::ranges::find(settings.apps, child_id, &ConfiguredApp::id);
            if (app_it == settings.apps.end()) {
                continue;
            }
            group_by_app_key.emplace(app_it->app_user_model_id, group.id);
            for (const auto& item : native_items) {
                if (item.visible && item.app_key == app_it->app_user_model_id &&
                    item.bounds.width > 0 && item.bounds.height > 0) {
                    if (!first_rect || item.bounds.x < first_rect->x) {
                        first_rect = item.bounds;
                    }
                    break;
                }
            }
        }
        first_visible_member_rect.emplace(group.id, first_rect);
    }

    // Reposition any end-anchored GroupMarkers before trailing fixed native items
    // (such as OverflowToggleButton) so empty groups sit right after normal apps.
    Projection ordered = *projection;
    {
        auto first_trailing_fixed = ordered.end();
        for (auto it = ordered.begin(); it != ordered.end(); ++it) {
            if (const auto* ref = std::get_if<NativeItemRef>(&*it)) {
                if (native_items[ref->source_index].fixed) {
                    first_trailing_fixed = it;
                    continue;
                }
            }
            // Reset if a normal native item appears after a fixed slot (e.g. left-side extension).
            if (std::holds_alternative<NativeItemRef>(*it)) {
                first_trailing_fixed = ordered.end();
            }
        }
        if (first_trailing_fixed != ordered.end()) {
            // Move any GroupMarkers appearing after first_trailing_fixed right before it.
            Projection relocated;
            relocated.reserve(ordered.size());
            std::vector<ProjectedItem> trailing_groups;
            for (auto it = first_trailing_fixed; it != ordered.end(); ++it) {
                if (std::holds_alternative<GroupMarker>(*it)) {
                    trailing_groups.push_back(*it);
                }
            }
            if (!trailing_groups.empty()) {
                for (auto it = ordered.begin(); it != first_trailing_fixed; ++it) {
                    relocated.push_back(*it);
                }
                for (auto& g : trailing_groups) {
                    relocated.push_back(std::move(g));
                }
                for (auto it = first_trailing_fixed; it != ordered.end(); ++it) {
                    if (!std::holds_alternative<GroupMarker>(*it)) {
                        relocated.push_back(*it);
                    }
                }
                ordered = std::move(relocated);
            }
        }
    }

    PlannedStripLayout result;
    result.native_slots.reserve(native_items.size());
    for (std::size_t index = 0; index < native_items.size(); ++index) {
        const bool is_grouped = !native_items[index].app_key.empty() &&
            group_by_app_key.contains(native_items[index].app_key);
        result.native_slots.push_back({index, native_items[index].bounds, is_grouped, false});
    }

    // Helper: find the leftmost visible non-fixed native slot at or after min_x.
    // Anchoring the start of the shifted region here prevents floating gaps when
    // reordered groups (e.g. G2 moved before G1) precede earlier native members.
    const auto first_native_slot_from = [&](float min_x) -> std::optional<StripRect> {
        std::optional<StripRect> best;
        for (const auto& item : native_items) {
            if (!item.visible || item.fixed || item.bounds.width <= 0 || item.bounds.height <= 0) {
                continue;
            }
            if (item.bounds.x + 0.5f < min_x) {
                continue;
            }
            if (!best || item.bounds.x < best->x) {
                best = item.bounds;
            }
        }
        return best;
    };

    bool shifting = false;
    float left = 0.0f;
    float last_right = 0.0f;
    float row_y = slot_metrics->y;
    std::size_t next_unshifted_native = 0;
    std::map<std::string_view, std::size_t> group_result_index;
    std::string_view active_expanded_group;
    bool active_group_has_members = false;

    const auto close_expanded_group_if_needed = [&]() {
        if (!active_expanded_group.empty() && active_group_has_members) {
            left += kExpandedTrayEndPad;
        }
        active_expanded_group = {};
        active_group_has_members = false;
    };

    const auto begin_shifting = [&]() {
        if (shifting) {
            return;
        }
        shifting = true;
        if (const auto anchor_slot = first_native_slot_from(last_right)) {
            left = anchor_slot->x;
            row_y = anchor_slot->y;
        } else {
            left = last_right;
        }
    };

    for (const auto& entry : ordered) {
        if (const auto* marker = std::get_if<GroupMarker>(&entry)) {
            close_expanded_group_if_needed();
            const auto member_rect_it = first_visible_member_rect.find(marker->group_id);
            const auto member_rect = member_rect_it != first_visible_member_rect.end()
                ? member_rect_it->second
                : std::nullopt;
            begin_shifting();
            const float width = member_rect ? member_rect->width : slot_metrics->width;
            const float height = member_rect ? member_rect->height : slot_metrics->height;
            const StripRect bounds{left, row_y, width, height};
            left += width;
            if (left > strip_width + 0.5f) {
                return std::nullopt;
            }
            group_result_index.emplace(marker->group_id, result.groups.size());
            result.groups.push_back({marker->group_id, bounds, {}});
            if (std::ranges::find(expanded_groups, marker->group_id) != expanded_groups.end()) {
                active_expanded_group = marker->group_id;
                active_group_has_members = false;
            }
            continue;
        }

        const auto index = std::get<NativeItemRef>(entry).source_index;
        const auto& item = native_items[index];
        if (!item.visible) {
            // Dormant (closed) configured group member: place a compact launch button inline.
            const auto app_it = app_by_key.find(item.app_key);
            const auto group_it = group_by_app_key.find(item.app_key);
            if (app_it == app_by_key.end() || group_it == group_by_app_key.end()) {
                return std::nullopt;
            }
            begin_shifting();
            if (!active_expanded_group.empty() && group_it->second == active_expanded_group &&
                !active_group_has_members) {
                left += kExpandedDividerGap;
                active_group_has_members = true;
            }
            const float base_width = item.bounds.width > 0 ? item.bounds.width : slot_metrics->width;
            const float width = std::round(base_width * kExpandedMemberWidthScale);
            const float height = item.bounds.height > 0 ? item.bounds.height : slot_metrics->height;
            const StripRect bounds{left, row_y, width, height};
            left += width;
            if (left > strip_width + 0.5f) {
                return std::nullopt;
            }
            result.dormant_buttons.push_back({
                .group_id = std::string(group_it->second),
                .app_id = app_it->second->id,
                .app_key = item.app_key,
                .display_name = app_it->second->name,
                .bounds = bounds,
            });
            if (const auto g_idx = group_result_index.find(group_it->second);
                g_idx != group_result_index.end()) {
                result.groups[g_idx->second].member_bounds.push_back(bounds);
            }
            continue;
        }

        StripRect bounds = item.bounds;
        if (bounds.width <= 0 || bounds.height <= 0) {
            result.native_slots[index] = {index, bounds, false, false};
            continue;
        }

        const auto group_it = group_by_app_key.find(item.app_key);
        const bool is_expanded_member = group_it != group_by_app_key.end() &&
            !active_expanded_group.empty() && group_it->second == active_expanded_group;
        if (!is_expanded_member) {
            close_expanded_group_if_needed();
        }

        // If a root app was reordered ahead of earlier visible native items,
        // start shifting right from the first displaced slot.
        if (!shifting) {
            while (next_unshifted_native < native_items.size() &&
                   (!native_items[next_unshifted_native].visible ||
                    native_items[next_unshifted_native].bounds.width <= 0 ||
                    native_items[next_unshifted_native].bounds.height <= 0)) {
                ++next_unshifted_native;
            }
            if (index != next_unshifted_native) {
                begin_shifting();
            } else {
                ++next_unshifted_native;
            }
        }

        if (!shifting) {
            last_right = std::max(last_right, bounds.x + bounds.width);
            if (!item.fixed) {
                row_y = bounds.y;
            }
        } else {
            if (item.fixed) {
                if (left > bounds.x + 0.5f) {
                    return std::nullopt;
                }
                left = bounds.x + bounds.width;
            } else {
                if (is_expanded_member) {
                    if (!active_group_has_members) {
                        left += kExpandedDividerGap;
                        active_group_has_members = true;
                    }
                    bounds.width = std::round(bounds.width * kExpandedMemberWidthScale);
                }
                bounds.x = left;
                bounds.y = row_y;
                left += bounds.width;
            }
            if (left > strip_width + 0.5f) {
                return std::nullopt;
            }
        }

        result.native_slots[index] = {index, bounds, false, is_expanded_member};
        if (group_it != group_by_app_key.end()) {
            if (const auto g_idx = group_result_index.find(group_it->second);
                g_idx != group_result_index.end()) {
                result.groups[g_idx->second].member_bounds.push_back(bounds);
            }
        }
    }
    close_expanded_group_if_needed();
    if (shifting && left > strip_width + 0.5f) {
        return std::nullopt;
    }

    return result;
}

}  // namespace taskbar_group
