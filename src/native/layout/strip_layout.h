#pragma once

#include "settings/settings_snapshot.h"

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace taskbar_group {

inline constexpr float kExpandedMemberWidthScale = 0.86f;
inline constexpr float kExpandedDividerGap = 4.0f;
inline constexpr float kExpandedTrayEndPad = 4.0f;
inline constexpr float kExpandedScrollButtonWidth = 20.0f;

struct StripRect {
    float x{};
    float y{};
    float width{};
    float height{};
    bool operator==(const StripRect&) const = default;
};

struct StripNativeItem {
    std::string app_key;
    StripRect bounds{};
    bool fixed{};
    bool visible{true};
};

struct PlannedNativeSlot {
    std::size_t source_index{};
    StripRect bounds{};
    bool hide{};
    bool in_expanded_group{};
};

struct PlannedGroupButton {
    std::string group_id;
    StripRect bounds{};
    // Bounding boxes of visible child buttons (both live native and dormant)
    // belonging to this group while expanded, used for hover/region hit-testing.
    std::vector<StripRect> member_bounds;
    // F05 group-internal scroll state when expanded members exceed available strip width.
    bool overflowed{};
    std::size_t total_members{};
    std::size_t scroll_offset{};
    std::size_t visible_members{};
    StripRect scroll_left_bounds{};
    StripRect scroll_right_bounds{};
};

struct PlannedDormantButton {
    std::string group_id;
    std::string app_id;
    std::string app_key;
    std::string display_name;
    StripRect bounds{};
};

struct PlannedStripLayout {
    std::vector<PlannedNativeSlot> native_slots;
    std::vector<PlannedGroupButton> groups;
    std::vector<PlannedDormantButton> dormant_buttons;
};

// Plans inline horizontal LTR slots for all configured groups (including empty
// groups, multiple expanded groups, and dormant closed app members) without
// overlapping fixed native taskbar slots or exceeding strip_width.
[[nodiscard]] std::optional<PlannedStripLayout> PlanMultiGroupStrip(
    const SettingsSnapshot& settings,
    std::span<const StripNativeItem> native_items,
    std::span<const std::string_view> expanded_groups,
    float strip_width,
    float strip_height,
    const std::map<std::string_view, std::size_t>& scroll_offsets = {});

}  // namespace taskbar_group
