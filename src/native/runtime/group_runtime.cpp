#include "runtime/group_runtime.h"

#include <algorithm>
#include <map>

namespace taskbar_group {
namespace {

// Map ambiguous observations to null instead of guessing which state is current.
std::map<std::string_view, const AppRuntimeState*> IndexApps(std::span<const AppRuntimeState> apps) {
    std::map<std::string_view, const AppRuntimeState*> indexed;
    for (const auto& app : apps) {
        const auto [item, inserted] = indexed.try_emplace(app.app_id, &app);
        if (!inserted) {
            item->second = nullptr;
        }
    }
    return indexed;
}

}  // namespace

GroupPresentation SummarizeGroup(
    const SettingsSnapshot& settings, const ConfiguredGroup& group,
    std::span<const AppRuntimeState> apps) {
    if (!settings.enabled) {
        return {};
    }

    const auto by_app = IndexApps(apps);
    std::map<std::string_view, const ConfiguredGroup*> by_group;
    for (const auto& candidate : settings.groups) {
        by_group.emplace(candidate.id, &candidate);
    }
    GroupPresentation presentation;
    const auto summarize = [&](auto&& self, const ConfiguredGroup& parent) -> void {
        for (const auto& child : parent.children) {
            if (const auto nested = by_group.find(child); nested != by_group.end()) {
                self(self, *nested->second);
            } else if (const auto state = by_app.find(child); state != by_app.end() && state->second) {
                const auto& app = *state->second;
                const auto activity = app.active ? Activity::active : (app.running ? Activity::running : Activity::idle);
                presentation.activity = std::max(presentation.activity, activity);
                presentation.attention |= app.attention;
                presentation.badge |= app.badge;
            }
        }
    };
    summarize(summarize, group);
    return presentation;
}

std::vector<std::string> PlanBulkAction(
    const SettingsSnapshot& settings, const ConfiguredGroup& group,
    std::span<const AppRuntimeState> apps, BulkAction action) {
    const bool launch = action == BulkAction::launch;
    if (!settings.enabled || (launch ? group.bulk_launch_locked : group.bulk_close_locked)) {
        return {};
    }

    const auto by_app = IndexApps(apps);
    std::vector<std::string> targets;
    for (const auto& app_id : group.children) {
        const bool direct_app = std::ranges::any_of(settings.apps, [&app_id](const ConfiguredApp& app) {
            return app.id == app_id;
        });
        const auto state = by_app.find(app_id);
        if (!direct_app || state == by_app.end() || !state->second) {
            continue;
        }
        const auto& app = *state->second;
        const bool running = app.running || app.active;
        if (launch ? !running : running) {
            targets.push_back(app_id);
        }
    }
    return targets;
}

}  // namespace taskbar_group
