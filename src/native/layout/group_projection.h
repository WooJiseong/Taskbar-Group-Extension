#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace taskbar_group {

struct SettingsSnapshot;

struct NativeItemRef {
    std::size_t source_index;
    bool operator==(const NativeItemRef&) const = default;
};

struct GroupMarker {
    std::string group_id;
    bool operator==(const GroupMarker&) const = default;
};

using ProjectedItem = std::variant<NativeItemRef, GroupMarker>;
using Projection = std::vector<ProjectedItem>;

struct ResolvedNativeItem {
    std::string_view app_key;
    // A verified Native reference can be retained while an unpinned app is
    // closed. Such an item is only shown when its configured group is expanded.
    bool visible{true};
};

// Candidate layout over a validated settings snapshot and one ordered Native
// strip. Group slots are anchored to the first visible descendant, or to the
// end of the modeled strip for empty/all-hidden groups. Native root items keep
// their baseline order unless explicitly ordered in root_order.
[[nodiscard]] std::optional<Projection> BuildConfiguredProjection(
    const SettingsSnapshot& settings,
    std::span<const ResolvedNativeItem> native_items,
    std::span<const std::string_view> expanded_groups);

}  // namespace taskbar_group
