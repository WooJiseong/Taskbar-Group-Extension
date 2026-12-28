#include "interaction/drag_controller.h"

#include "settings/settings_mutator.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace taskbar_group {
namespace {

bool PointInRect(const StripRect& r, float x, float y) {
    return r.width > 0 && r.height > 0 &&
        x >= r.x && y >= r.y && x < r.x + r.width && y < r.y + r.height;
}

const ConfiguredApp* FindAppByAumid(const SettingsSnapshot& settings, std::string_view aumid) {
    const auto it = std::ranges::find(settings.apps, aumid, &ConfiguredApp::app_user_model_id);
    return it == settings.apps.end() ? nullptr : &*it;
}

bool IsGroupId(const SettingsSnapshot& settings, std::string_view id) {
    return std::ranges::any_of(settings.groups, [&](const ConfiguredGroup& g) { return g.id == id; });
}

bool IsAncestorGroup(const SettingsSnapshot& settings, std::string_view possible_ancestor, std::string_view node_id) {
    if (possible_ancestor == node_id) {
        return true;
    }
    auto current = FindParent(settings, node_id);
    int guard = 0;
    while (current && *current && guard++ < 64) {
        if (**current == possible_ancestor) {
            return true;
        }
        current = FindParent(settings, **current);
    }
    return false;
}

std::optional<std::size_t> RootIndexOf(const SettingsSnapshot& settings, std::string_view item_id) {
    const auto it = std::ranges::find(settings.root_order, item_id);
    if (it == settings.root_order.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(it - settings.root_order.begin());
}

std::optional<std::size_t> ChildIndexOf(const SettingsSnapshot& settings, std::string_view group_id, std::string_view child_id) {
    const auto g = std::ranges::find(settings.groups, group_id, &ConfiguredGroup::id);
    if (g == settings.groups.end()) {
        return std::nullopt;
    }
    const auto it = std::ranges::find(g->children, child_id);
    if (it == g->children.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(it - g->children.begin());
}

}  // namespace

DropZone ClassifyHorizontalDropZone(const StripRect& bounds, float x, float outer_fraction) {
    if (bounds.width <= 0 || x < bounds.x || x >= bounds.x + bounds.width) {
        return DropZone::none;
    }
    const float rel = (x - bounds.x) / bounds.width;
    if (rel < outer_fraction) {
        return DropZone::before;
    }
    if (rel > 1.0f - outer_fraction) {
        return DropZone::after;
    }
    return DropZone::center;
}

void DragController::Begin(DragTargetSlot source, Clock::time_point) {
    source_ = std::move(source);
    dwell_target_id_.reset();
    center_dwell_deadline_.reset();
}

void DragController::Cancel() {
    source_.reset();
    dwell_target_id_.reset();
    center_dwell_deadline_.reset();
}

DropPlan DragController::Evaluate(
    const SettingsSnapshot& settings,
    std::span<const DragTargetSlot> slots,
    float x,
    float y,
    Clock::time_point now) {
    if (!source_ || slots.empty()) {
        return {};
    }

    // Compute taskbar strip vertical band with generous drag tolerance so slight
    // upward/downward cursor drift while sliding horizontally never drops out.
    float min_y = slots.front().bounds.y;
    float max_y = slots.front().bounds.y + slots.front().bounds.height;
    const DragTargetSlot* leftmost = nullptr;
    const DragTargetSlot* rightmost = nullptr;
    for (const auto& slot : slots) {
        if (slot.bounds.width <= 0 || slot.bounds.height <= 0) {
            continue;
        }
        min_y = std::min(min_y, slot.bounds.y);
        max_y = std::max(max_y, slot.bounds.y + slot.bounds.height);
        if (!leftmost || slot.bounds.x < leftmost->bounds.x) {
            leftmost = &slot;
        }
        if (!rightmost || (slot.bounds.x + slot.bounds.width) > (rightmost->bounds.x + rightmost->bounds.width)) {
            rightmost = &slot;
        }
    }
    if (!leftmost || !rightmost || y < min_y - 40.0f || y > max_y + 32.0f) {
        dwell_target_id_.reset();
        center_dwell_deadline_.reset();
        return {};
    }

    const DragTargetSlot* target = nullptr;
    DropZone zone = DropZone::none;
    for (const auto& slot : slots) {
        if (slot.bounds.width > 0 && slot.bounds.height > 0 &&
            x >= slot.bounds.x && x < slot.bounds.x + slot.bounds.width) {
            target = &slot;
            // When dragging a Group across root items (another Group while
            // nesting is off, or any root App), treat Groups as equal native
            // taskbar items with a clean 50%/50% midpoint reorder split!
            const bool midpoint_reorder = source_->is_group && !slot.parent_group_id.has_value() &&
                (!slot.is_group || !settings.nested_groups);
            if (midpoint_reorder) {
                const float mid = slot.bounds.x + slot.bounds.width * 0.5f;
                zone = (x < mid) ? DropZone::before : DropZone::after;
            } else {
                zone = ClassifyHorizontalDropZone(slot.bounds, x, config_.outer_zone_fraction);
            }
            break;
        }
    }
    // Edge-gutter & inter-slot snapping: dragging past the left edge of the first
    // slot or right edge of the last slot (or into a gap between slots) smoothly
    // maps to reorder before/after the adjacent slot just like native Windows 11.
    if (!target) {
        if (x < leftmost->bounds.x) {
            target = leftmost;
            zone = DropZone::before;
        } else if (x >= rightmost->bounds.x + rightmost->bounds.width) {
            target = rightmost;
            zone = DropZone::after;
        } else {
            float best_dist = 1e9f;
            for (const auto& slot : slots) {
                if (slot.bounds.width <= 0 || slot.bounds.height <= 0) {
                    continue;
                }
                const float left_dist = std::abs(x - slot.bounds.x);
                const float right_dist = std::abs(x - (slot.bounds.x + slot.bounds.width));
                if (left_dist < best_dist) {
                    best_dist = left_dist;
                    target = &slot;
                    zone = DropZone::before;
                }
                if (right_dist < best_dist) {
                    best_dist = right_dist;
                    target = &slot;
                    zone = DropZone::after;
                }
            }
        }
    }
    if (!target || zone == DropZone::none) {
        dwell_target_id_.reset();
        center_dwell_deadline_.reset();
        return {};
    }

    DropPlan plan;
    plan.zone = zone;
    plan.target_id = target->id;
    plan.target_is_group = target->is_group;
    plan.target_bounds = target->bounds;

    // Returning a dragged icon over its own starting slot is a neutral no-op
    // (never show a "prohibited" error badge on the user's own slot).
    if (target->id == source_->id && target->is_group == source_->is_group) {
        dwell_target_id_.reset();
        center_dwell_deadline_.reset();
        plan.action = DropAction::none;
        return plan;
    }

    if (zone == DropZone::center) {
        // Group -> Group center requires labs.nestedGroups and no cycle.
        if (source_->is_group) {
            dwell_target_id_.reset();
            center_dwell_deadline_.reset();
            if (!target->is_group || !settings.nested_groups ||
                IsAncestorGroup(settings, source_->id, target->id)) {
                plan.action = DropAction::prohibited;
                return plan;
            }
        } else {
            // App -> App or App -> Group center: prohibit if App is already a direct child of that target Group.
            if (target->is_group && source_->parent_group_id && *source_->parent_group_id == target->id) {
                dwell_target_id_.reset();
                center_dwell_deadline_.reset();
                plan.action = DropAction::prohibited;
                return plan;
            }
            // Prohibit App -> App when target app is already inside a group (dropping into that group uses Group center or reorder).
            if (!target->is_group && target->parent_group_id.has_value()) {
                // If both are inside the same group, center drop on sibling is invalid/duplicate.
                if (source_->parent_group_id == target->parent_group_id) {
                    dwell_target_id_.reset();
                    center_dwell_deadline_.reset();
                    plan.action = DropAction::prohibited;
                    return plan;
                }
            }
        }

        // Enforce center dwell delay before arming Group/Add (SPEC Section 5).
        if (!dwell_target_id_ || *dwell_target_id_ != target->id) {
            dwell_target_id_ = target->id;
            center_dwell_deadline_ = now + config_.center_dwell;
            plan.action = DropAction::waiting_dwell;
            return plan;
        }
        if (center_dwell_deadline_ && now < *center_dwell_deadline_) {
            plan.action = DropAction::waiting_dwell;
            return plan;
        }

        center_dwell_deadline_.reset();
        if (target->is_group) {
            const auto g = std::ranges::find(settings.groups, target->id, &ConfiguredGroup::id);
            if (g == settings.groups.end()) {
                plan.action = DropAction::prohibited;
                return plan;
            }
            plan.action = DropAction::add_to_group;
            plan.destination_group_id = target->id;
            plan.destination_index = g->children.size();
            return plan;
        }
        // App -> App center -> Create new group!
        plan.action = DropAction::create_group;
        return plan;
    }

    // Outer 30% (before / after): immediate reorder!
    dwell_target_id_.reset();
    center_dwell_deadline_.reset();

    // Dragging a group into a non-root parent (inside another group's members) when nested_groups is off -> prohibited!
    if (source_->is_group && target->parent_group_id.has_value()) {
        if (!settings.nested_groups || IsAncestorGroup(settings, source_->id, *target->parent_group_id)) {
            plan.action = DropAction::prohibited;
            return plan;
        }
    }

    plan.action = DropAction::reorder;
    plan.destination_group_id = target->parent_group_id;
    if (!target->parent_group_id.has_value()) {
        // Capture the COMPLETE visible root strip (both Groups and Apps as
        // equal peers in left-to-right visual order) so reordering any two
        // root items never shifts or pulls unrelated groups/apps!
        std::vector<const DragTargetSlot*> root_slots;
        for (const auto& s : slots) {
            if (!s.parent_group_id.has_value() && s.bounds.width > 0 && s.bounds.height > 0) {
                root_slots.push_back(&s);
            }
        }
        std::ranges::sort(root_slots, [](const DragTargetSlot* a, const DragTargetSlot* b) {
            return a->bounds.x < b->bounds.x;
        });
        for (const auto* s : root_slots) {
            plan.root_strip_order.push_back({s->id, s->display_name, s->is_group});
        }
    }
    std::size_t raw_index = target->index_in_parent + (zone == DropZone::after ? 1 : 0);
    // Adjust index when moving forward inside the same parent list (MoveItem indexes after detaching source).
    if (source_->parent_group_id == target->parent_group_id && source_->index_in_parent < raw_index) {
        --raw_index;
    }
    plan.destination_index = raw_index;
    return plan;
}

std::optional<SettingsSnapshot> ApplyDrop(
    const SettingsSnapshot& settings,
    const DragTargetSlot& source,
    const DropPlan& plan,
    const std::function<std::optional<std::string>()>& id_generator,
    std::string_view default_new_group_name) {
    if (plan.action != DropAction::create_group &&
        plan.action != DropAction::add_to_group &&
        plan.action != DropAction::reorder) {
        return std::nullopt;
    }

    SettingsSnapshot working = settings;

    // Ensure an app exists in settings.apps (if dragged directly from unconfigured native taskbar).
    const auto ensure_app_id = [&](std::string_view aumid, std::string_view name) -> std::optional<std::string> {
        if (const auto* existing = FindAppByAumid(working, aumid)) {
            return existing->id;
        }
        const auto new_id = id_generator ? id_generator() : std::nullopt;
        if (!new_id) {
            return std::nullopt;
        }
        const std::string_view label = name.empty() ? aumid : name;
        const auto added = AddApp(working, *new_id, label, aumid);
        if (!added) {
            return std::nullopt;
        }
        working = *added;
        return new_id;
    };

    std::string source_item_id;
    if (source.is_group) {
        if (!IsGroupId(working, source.id)) {
            return std::nullopt;
        }
        source_item_id = source.id;
    } else {
        const auto id = ensure_app_id(source.id, source.display_name);
        if (!id) {
            return std::nullopt;
        }
        source_item_id = *id;
    }

    if (plan.action == DropAction::create_group) {
        if (source.is_group || !plan.target_id || plan.target_is_group) {
            return std::nullopt;
        }
        const auto target_app_id = ensure_app_id(*plan.target_id, *plan.target_id);
        if (!target_app_id) {
            return std::nullopt;
        }
        const auto group_id = id_generator ? id_generator() : std::nullopt;
        if (!group_id) {
            return std::nullopt;
        }
        return CreateGroupFromApps(working, *group_id, default_new_group_name, *target_app_id, source_item_id);
    }

    if (plan.action == DropAction::add_to_group) {
        if (!plan.destination_group_id) {
            return std::nullopt;
        }
        const auto g = std::ranges::find(working.groups, *plan.destination_group_id, &ConfiguredGroup::id);
        if (g == working.groups.end()) {
            return std::nullopt;
        }
        std::size_t idx = g->children.size();
        const auto current_parent = FindParent(working, source_item_id);
        if (current_parent && *current_parent && **current_parent == *plan.destination_group_id) {
            return std::nullopt;
        }
        return MoveItem(working, source_item_id, std::optional<std::string_view>{*plan.destination_group_id}, idx);
    }

    // Reorder (inside group, between groups, out to root, or root group reorder).
    std::optional<std::string_view> dest_group;
    std::size_t dest_index = plan.destination_index;
    if (plan.destination_group_id) {
        dest_group = *plan.destination_group_id;
        const auto g = std::ranges::find(working.groups, *dest_group, &ConfiguredGroup::id);
        if (g == working.groups.end()) {
            return std::nullopt;
        }
        // Compute exact index relative to target_id in working.groups if target is a configured member.
        if (plan.target_id && !plan.target_is_group) {
            if (const auto* target_app = FindAppByAumid(working, *plan.target_id)) {
                if (const auto pos = ChildIndexOf(working, *dest_group, target_app->id)) {
                    const auto src_pos = ChildIndexOf(working, *dest_group, source_item_id);
                    dest_index = *pos + (plan.zone == DropZone::after ? 1 : 0);
                    if (src_pos && *src_pos < dest_index) {
                        --dest_index;
                    }
                }
            }
        }
        const std::size_t max_index = g->children.size() -
            (ChildIndexOf(working, *dest_group, source_item_id).has_value() ? 1 : 0);
        dest_index = std::min(dest_index, max_index);
    } else {
        // Destination is taskbar root: unify ALL visible root items (Groups and
        // Apps equally) into working.root_order in their exact current visual
        // left-to-right order, then move source_item_id relative to target.
        if (!plan.root_strip_order.empty()) {
            std::vector<std::string> visual_root_ids;
            visual_root_ids.reserve(plan.root_strip_order.size() + working.root_order.size());
            for (const auto& peer : plan.root_strip_order) {
                std::string resolved_id;
                if (peer.is_group) {
                    if (IsGroupId(working, peer.id)) {
                        resolved_id = peer.id;
                    }
                } else {
                    if (const auto ensured = ensure_app_id(peer.id, peer.display_name)) {
                        resolved_id = *ensured;
                    }
                }
                if (!resolved_id.empty() &&
                    std::ranges::find(visual_root_ids, resolved_id) == visual_root_ids.end()) {
                    // Only include items that are actually at root (not inside a group).
                    const auto p = FindParent(working, resolved_id);
                    if (p && !p->has_value()) {
                        visual_root_ids.push_back(std::move(resolved_id));
                    }
                }
            }
            // Append any remaining configured root items (e.g. offscreen/dormant).
            for (const auto& existing_id : working.root_order) {
                if (std::ranges::find(visual_root_ids, existing_id) == visual_root_ids.end()) {
                    visual_root_ids.push_back(existing_id);
                }
            }
            working.root_order = std::move(visual_root_ids);
        }

        if (plan.target_id) {
            std::string target_root_id;
            if (plan.target_is_group) {
                target_root_id = *plan.target_id;
            } else {
                const auto ensured = ensure_app_id(*plan.target_id, *plan.target_id);
                if (ensured) {
                    target_root_id = *ensured;
                }
            }
            if (!target_root_id.empty()) {
                if (const auto pos = RootIndexOf(working, target_root_id)) {
                    const auto src_pos = RootIndexOf(working, source_item_id);
                    dest_index = *pos + (plan.zone == DropZone::after ? 1 : 0);
                    if (src_pos && *src_pos < dest_index) {
                        --dest_index;
                    }
                }
            }
        }
        const std::size_t max_index = working.root_order.size() -
            (RootIndexOf(working, source_item_id).has_value() ? 1 : 0);
        dest_index = std::min(dest_index, max_index);
    }

    if (const auto moved = MoveItem(working, source_item_id, dest_group, dest_index)) {
        return moved;
    }
    return std::nullopt;
}

}  // namespace taskbar_group
