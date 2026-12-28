#include "layout/group_projection.h"
#include "settings/settings_snapshot.h"

#include <algorithm>
#include <iterator>
#include <map>
#include <set>
#include <utility>

namespace taskbar_group {

std::optional<Projection> BuildConfiguredProjection(
    const SettingsSnapshot& settings,
    std::span<const ResolvedNativeItem> native_items,
    std::span<const std::string_view> expanded_groups) {
    if (!settings.enabled) {
        return std::nullopt;
    }

    const auto end_slot = native_items.size();
    std::map<std::string_view, std::size_t> native_by_app_key;
    std::set<std::string_view> ambiguous;
    for (std::size_t index = 0; index < native_items.size(); ++index) {
        const auto key = native_items[index].app_key;
        if (!key.empty() && !native_by_app_key.try_emplace(key, index).second) {
            ambiguous.insert(key);
        }
    }

    std::map<std::string_view, std::string_view> app_keys;
    std::map<std::string_view, const ConfiguredGroup*> groups;
    for (const auto& app : settings.apps) {
        app_keys.emplace(app.id, app.app_user_model_id);
    }
    for (const auto& group : settings.groups) {
        groups.emplace(group.id, &group);
    }

    std::vector<bool> grouped(native_items.size());
    std::multimap<std::size_t, Projection> root_slots;
    const auto project_group = [&](auto&& self, const ConfiguredGroup& group, bool visible,
                                   std::size_t& anchor, Projection& group_items) -> bool {
        if (visible) {
            group_items.emplace_back(GroupMarker{group.id});
        }
        const bool show_children = visible &&
            std::ranges::find(expanded_groups, group.id) != expanded_groups.end();
        for (const auto& id : group.children) {
            if (const auto nested = groups.find(id); nested != groups.end()) {
                if (!self(self, *nested->second, show_children, anchor, group_items)) {
                    return false;
                }
                continue;
            }
            const auto key = app_keys.at(id);
            const auto item = native_by_app_key.find(key);
            if (item == native_by_app_key.end() || ambiguous.contains(key)) {
                return false;
            }
            const auto index = item->second;
            grouped[index] = true;
            if (native_items[index].visible) {
                anchor = std::min(anchor, index);
            }
            if (show_children) {
                group_items.emplace_back(NativeItemRef{index});
            }
        }
        return true;
    };

    struct RootOrderSlot {
        std::size_t anchor;
        Projection items;
    };
    std::vector<RootOrderSlot> ordered_roots;
    for (const auto& id : settings.root_order) {
        if (const auto group = groups.find(id); group != groups.end()) {
            std::size_t anchor = end_slot;
            Projection group_items;
            if (!project_group(project_group, *group->second, true, anchor, group_items)) {
                return std::nullopt;
            }
            ordered_roots.push_back({anchor, std::move(group_items)});
        } else if (const auto app = app_keys.find(id); app != app_keys.end()) {
            const auto item = native_by_app_key.find(app->second);
            if (item == native_by_app_key.end() || ambiguous.contains(app->second)) {
                return std::nullopt;
            }
            const auto index = item->second;
            grouped[index] = true;
            if (native_items[index].visible) {
                ordered_roots.push_back({index, Projection{NativeItemRef{index}}});
            }
        }
    }
    // Preserve explicit root_order across BOTH groups and reordered root apps
    // (App<->App, Group<->App, Group<->Group) without altering OS native pins.
    for (std::size_t i = ordered_roots.size(); i > 1; --i) {
        if (ordered_roots[i - 2].anchor > ordered_roots[i - 1].anchor) {
            ordered_roots[i - 2].anchor = ordered_roots[i - 1].anchor;
        }
    }
    for (auto& slot : ordered_roots) {
        root_slots.emplace(slot.anchor, std::move(slot.items));
    }

    Projection projection;
    const auto append_roots = [&](std::size_t slot) {
        const auto [first, last] = root_slots.equal_range(slot);
        for (auto item = first; item != last; ++item) {
            std::ranges::move(item->second, std::back_inserter(projection));
        }
    };
    for (std::size_t index = 0; index < native_items.size(); ++index) {
        append_roots(index);
        if (!grouped[index] && native_items[index].visible) {
            projection.emplace_back(NativeItemRef{index});
        }
    }
    append_roots(end_slot);
    return projection;
}

}  // namespace taskbar_group
