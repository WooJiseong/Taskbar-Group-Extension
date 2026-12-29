#include "settings/settings_mutator.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <iterator>
#include <utility>

namespace taskbar_group {
namespace {

using Json = nlohmann::json;

std::string TrimAscii(std::string_view input) {
    std::size_t begin = 0;
    while (begin < input.size() && (input[begin] == ' ' || input[begin] == '\t' ||
           input[begin] == '\r' || input[begin] == '\n')) {
        ++begin;
    }
    std::size_t end = input.size();
    while (end > begin && (input[end - 1] == ' ' || input[end - 1] == '\t' ||
           input[end - 1] == '\r' || input[end - 1] == '\n')) {
        --end;
    }
    return std::string(input.substr(begin, end - begin));
}

Json InteractionToJson(const InteractionSettings& interaction) {
    return Json{
        {"clickMode", interaction.click_mode == ClickMode::toggle ? "toggle" : "timed"},
        {"hoverOpenMs", static_cast<int>(interaction.hover_open.count())},
        {"hoverCloseMs", static_cast<int>(interaction.hover_close.count())},
        {"timedLockMs", static_cast<int>(interaction.timed_lock.count())},
        {"animationMs", static_cast<int>(interaction.animation.count())},
    };
}

std::optional<SettingsSnapshot> Validated(SettingsSnapshot candidate) {
    const auto json = SerializeSettings(candidate);
    if (!json) {
        return std::nullopt;
    }
    return ParseSettings(*json);
}

std::vector<std::string>* MutableChildren(SettingsSnapshot& snapshot, std::optional<std::string_view> parent_id) {
    if (!parent_id) {
        return &snapshot.root_order;
    }
    const auto group = std::ranges::find(snapshot.groups, *parent_id, &ConfiguredGroup::id);
    return group == snapshot.groups.end() ? nullptr : &group->children;
}

bool ContainsId(const std::vector<std::string>& ids, std::string_view target) {
    return std::ranges::find(ids, target) != ids.end();
}

}  // namespace

std::optional<std::string> SerializeSettings(const SettingsSnapshot& snapshot) {
    try {
        Json apps = Json::array();
        for (const auto& app : snapshot.apps) {
            apps.push_back(Json{
                {"id", app.id},
                {"name", app.name},
                {"appUserModelId", app.app_user_model_id},
            });
        }
        Json groups = Json::array();
        for (const auto& group : snapshot.groups) {
            Json g{
                {"id", group.id},
                {"name", group.name},
                {"children", group.children},
                {"bulkLaunchLocked", group.bulk_launch_locked},
                {"bulkCloseLocked", group.bulk_close_locked},
                {"interactionOverride", group.interaction_override
                    ? InteractionToJson(*group.interaction_override)
                    : Json(nullptr)},
            };
            if (group.icon.mode == GroupIconMode::solid) {
                g["icon"] = Json{{"mode", "solid"}, {"color", group.icon.color}};
            } else if (group.icon.mode == GroupIconMode::glyph) {
                g["icon"] = Json{{"mode", "glyph"}, {"glyph", group.icon.glyph}, {"color", group.icon.color}};
            } else if (group.icon.mode == GroupIconMode::emoji) {
                g["icon"] = Json{{"mode", "emoji"}, {"emoji", group.icon.emoji}};
            } else if (group.icon.mode == GroupIconMode::image) {
                g["icon"] = Json{{"mode", "image"}, {"imageFile", group.icon.image_file}};
            }
            groups.push_back(std::move(g));
        }
        const Json root{
            {"schemaVersion", 1},
            {"revision", snapshot.revision},
            {"enabled", snapshot.enabled},
            {"interaction", InteractionToJson(snapshot.interaction)},
            {"labs", Json{
                {"nestedGroups", snapshot.nested_groups},
                {"groupOverrides", snapshot.group_overrides},
            }},
            {"apps", std::move(apps)},
            {"groups", std::move(groups)},
            {"rootOrder", snapshot.root_order},
        };
        auto text = root.dump(2);
        if (text.size() > max_settings_bytes || !ParseSettings(text)) {
            return std::nullopt;
        }
        return text;
    } catch (...) {
        return std::nullopt;
    }
}

std::optional<std::optional<std::string>> FindParent(
    const SettingsSnapshot& snapshot, std::string_view item_id) {
    if (ContainsId(snapshot.root_order, item_id)) {
        return std::optional<std::string>{std::nullopt};
    }
    for (const auto& group : snapshot.groups) {
        if (ContainsId(group.children, item_id)) {
            return std::optional<std::string>{group.id};
        }
    }
    return std::nullopt;
}

std::optional<SettingsSnapshot> AddApp(
    const SettingsSnapshot& snapshot, std::string id, std::string_view name, std::string_view app_user_model_id) {
    auto next = snapshot;
    next.apps.push_back({
        .id = id,
        .name = TrimAscii(name),
        .app_user_model_id = TrimAscii(app_user_model_id),
    });
    next.root_order.push_back(std::move(id));
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> AddGroup(
    const SettingsSnapshot& snapshot, std::string id, std::string_view name) {
    auto next = snapshot;
    next.groups.push_back({
        .id = id,
        .name = TrimAscii(name),
        .children = {},
        .bulk_launch_locked = false,
        .bulk_close_locked = true,
        .interaction_override = std::nullopt,
    });
    next.root_order.push_back(std::move(id));
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> RenameGroup(
    const SettingsSnapshot& snapshot, std::string_view group_id, std::string_view new_name) {
    auto next = snapshot;
    const auto group = std::ranges::find(next.groups, group_id, &ConfiguredGroup::id);
    if (group == next.groups.end()) {
        return std::nullopt;
    }
    group->name = TrimAscii(new_name);
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> SetGroupIcon(
    const SettingsSnapshot& snapshot, std::string_view group_id, GroupIcon icon) {
    auto next = snapshot;
    const auto group = std::ranges::find(next.groups, group_id, &ConfiguredGroup::id);
    if (group == next.groups.end()) {
        return std::nullopt;
    }
    group->icon = std::move(icon);
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> SetGroupBulkLocks(
    const SettingsSnapshot& snapshot, std::string_view group_id,
    std::optional<bool> bulk_launch_locked, std::optional<bool> bulk_close_locked) {
    auto next = snapshot;
    const auto group = std::ranges::find(next.groups, group_id, &ConfiguredGroup::id);
    if (group == next.groups.end()) {
        return std::nullopt;
    }
    if (bulk_launch_locked) {
        group->bulk_launch_locked = *bulk_launch_locked;
    }
    if (bulk_close_locked) {
        group->bulk_close_locked = *bulk_close_locked;
    }
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> MoveItem(
    const SettingsSnapshot& snapshot, std::string_view item_id,
    std::optional<std::string_view> destination_group_id, std::size_t destination_index) {
    const auto previous_parent = FindParent(snapshot, item_id);
    if (!previous_parent) {
        return std::nullopt;
    }
    auto next = snapshot;
    auto* source = MutableChildren(next, *previous_parent
        ? std::optional<std::string_view>{**previous_parent}
        : std::nullopt);
    if (!source) {
        return std::nullopt;
    }
    const auto it = std::ranges::find(*source, item_id);
    if (it == source->end()) {
        return std::nullopt;
    }
    std::string moved = std::move(*it);
    source->erase(it);

    auto* destination = MutableChildren(next, destination_group_id);
    if (!destination || destination_index > destination->size()) {
        return std::nullopt;
    }
    destination->insert(destination->begin() + static_cast<std::ptrdiff_t>(destination_index), std::move(moved));
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> CreateGroupFromApps(
    const SettingsSnapshot& snapshot, std::string group_id, std::string_view group_name,
    std::string_view anchor_app_id, std::string_view dragged_app_id) {
    if (anchor_app_id == dragged_app_id) {
        return std::nullopt;
    }
    const bool anchor_is_app = std::ranges::any_of(snapshot.apps, [&](const ConfiguredApp& app) {
        return app.id == anchor_app_id;
    });
    const bool dragged_is_app = std::ranges::any_of(snapshot.apps, [&](const ConfiguredApp& app) {
        return app.id == dragged_app_id;
    });
    if (!anchor_is_app || !dragged_is_app) {
        return std::nullopt;
    }
    const auto anchor_parent = FindParent(snapshot, anchor_app_id);
    const auto dragged_parent = FindParent(snapshot, dragged_app_id);
    if (!anchor_parent || !dragged_parent) {
        return std::nullopt;
    }

    auto next = snapshot;
    // Remove dragged app from its current parent first.
    auto* dragged_list = MutableChildren(next, *dragged_parent
        ? std::optional<std::string_view>{**dragged_parent}
        : std::nullopt);
    if (!dragged_list) {
        return std::nullopt;
    }
    const auto dragged_it = std::ranges::find(*dragged_list, dragged_app_id);
    if (dragged_it == dragged_list->end()) {
        return std::nullopt;
    }
    dragged_list->erase(dragged_it);

    // Replace anchor app in its parent with the new group.
    auto* anchor_list = MutableChildren(next, *anchor_parent
        ? std::optional<std::string_view>{**anchor_parent}
        : std::nullopt);
    if (!anchor_list) {
        return std::nullopt;
    }
    const auto anchor_it = std::ranges::find(*anchor_list, anchor_app_id);
    if (anchor_it == anchor_list->end()) {
        return std::nullopt;
    }
    *anchor_it = group_id;

    next.groups.push_back({
        .id = std::move(group_id),
        .name = TrimAscii(group_name),
        .children = {std::string(anchor_app_id), std::string(dragged_app_id)},
        .bulk_launch_locked = false,
        .bulk_close_locked = true,
        .interaction_override = std::nullopt,
    });
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> Ungroup(
    const SettingsSnapshot& snapshot, std::string_view group_id) {
    const auto parent = FindParent(snapshot, group_id);
    if (!parent) {
        return std::nullopt;
    }
    auto next = snapshot;
    const auto group_it = std::ranges::find(next.groups, group_id, &ConfiguredGroup::id);
    if (group_it == next.groups.end()) {
        return std::nullopt;
    }
    auto children = std::move(group_it->children);
    next.groups.erase(group_it);

    auto* siblings = MutableChildren(next, *parent
        ? std::optional<std::string_view>{**parent}
        : std::nullopt);
    if (!siblings) {
        return std::nullopt;
    }
    const auto slot = std::ranges::find(*siblings, group_id);
    if (slot == siblings->end()) {
        return std::nullopt;
    }
    const auto insert_at = siblings->erase(slot);
    siblings->insert(insert_at, std::make_move_iterator(children.begin()), std::make_move_iterator(children.end()));
    return Validated(std::move(next));
}

std::optional<SettingsSnapshot> RemoveApp(
    const SettingsSnapshot& snapshot, std::string_view app_id) {
    const auto parent = FindParent(snapshot, app_id);
    if (!parent) {
        return std::nullopt;
    }
    auto next = snapshot;
    const auto app_it = std::ranges::find(next.apps, app_id, &ConfiguredApp::id);
    if (app_it == next.apps.end()) {
        return std::nullopt;
    }
    next.apps.erase(app_it);

    auto* siblings = MutableChildren(next, *parent
        ? std::optional<std::string_view>{**parent}
        : std::nullopt);
    if (!siblings) {
        return std::nullopt;
    }
    const auto slot = std::ranges::find(*siblings, app_id);
    if (slot == siblings->end()) {
        return std::nullopt;
    }
    siblings->erase(slot);
    return Validated(std::move(next));
}

}  // namespace taskbar_group
