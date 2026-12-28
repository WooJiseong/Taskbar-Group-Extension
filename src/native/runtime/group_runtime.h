#pragma once

#include "settings/settings_snapshot.h"

namespace taskbar_group {

struct AppRuntimeState {
    std::string_view app_id;
    bool running;
    bool active;
    bool attention;
    bool badge;
};

enum class Activity { idle, running, active };

struct GroupPresentation {
    Activity activity{Activity::idle};
    bool attention{};
    bool badge{};
    bool operator==(const GroupPresentation&) const = default;
};

enum class BulkAction { launch, close };

// The adapter supplies current App state rather than process counts. Missing
// states don't affect presentation and never become bulk-action targets.
[[nodiscard]] GroupPresentation SummarizeGroup(
    const SettingsSnapshot& settings, const ConfiguredGroup& group,
    std::span<const AppRuntimeState> apps);

// Returns stable IDs only, before any OS action. Close plans require the adapter
// to re-resolve each identity and use the Native graceful window-close action.
// Bulk actions are limited to direct apps while recursive behavior is undecided.
[[nodiscard]] std::vector<std::string> PlanBulkAction(
    const SettingsSnapshot& settings, const ConfiguredGroup& group,
    std::span<const AppRuntimeState> apps, BulkAction action);

}  // namespace taskbar_group
