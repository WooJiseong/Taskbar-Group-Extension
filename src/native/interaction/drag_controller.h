#pragma once

#include "interaction/expansion_controller.h"
#include "layout/strip_layout.h"
#include "settings/settings_snapshot.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace taskbar_group {

enum class DropZone {
    none,
    before,  // Left 30% (outer reorder)
    center,  // Center 40% (create group / add to group after dwell)
    after,   // Right 30% (outer reorder)
};

enum class DropAction {
    none,
    waiting_dwell,
    prohibited,
    reorder,
    create_group,
    add_to_group,
};

struct DragTargetSlot {
    std::string id;                // group_id if is_group, else app_user_model_id
    std::string display_name;      // human-readable name for auto-registering an unconfigured native app
    bool is_group{};
    std::optional<std::string> parent_group_id;  // nullopt = taskbar root
    std::size_t index_in_parent{};
    StripRect bounds{};
};

struct DragSessionConfig {
    float outer_zone_fraction{0.30f};
    Milliseconds center_dwell{350};
};

struct RootStripPeer {
    std::string id;            // group_id if is_group, else app_user_model_id
    std::string display_name;
    bool is_group{};
};

struct DropPlan {
    DropAction action{DropAction::none};
    DropZone zone{DropZone::none};
    std::optional<std::string> target_id;
    bool target_is_group{};
    std::optional<std::string> destination_group_id;
    std::size_t destination_index{};
    StripRect target_bounds{};
    // Complete left-to-right visual order of all visible root taskbar peers
    // (both Groups and Apps treated equally) so root reorders never disturb
    // unrelated groups or apps.
    std::vector<RootStripPeer> root_strip_order;
};

// Classifies x within [bounds.x, bounds.x + bounds.width) into left 30%,
// center 40%, or right 30% hit zones (SPEC Section 5).
[[nodiscard]] DropZone ClassifyHorizontalDropZone(
    const StripRect& bounds, float x, float outer_fraction = 0.30f);

class DragController {
public:
    explicit DragController(DragSessionConfig config = {}) : config_(config) {}

    void Begin(DragTargetSlot source, Clock::time_point now);
    void Cancel();
    [[nodiscard]] bool Active() const noexcept { return source_.has_value(); }
    [[nodiscard]] const std::optional<DragTargetSlot>& Source() const noexcept { return source_; }

    // Evaluates pointer position against visible strip slots and current settings.
    // Never mutates settings; callers commit only on release via ApplyDrop.
    [[nodiscard]] DropPlan Evaluate(
        const SettingsSnapshot& settings,
        std::span<const DragTargetSlot> slots,
        float x,
        float y,
        Clock::time_point now);

    [[nodiscard]] std::optional<Clock::time_point> DwellDeadline() const noexcept {
        return center_dwell_deadline_;
    }

private:
    DragSessionConfig config_;
    std::optional<DragTargetSlot> source_;
    std::optional<std::string> dwell_target_id_;
    std::optional<Clock::time_point> center_dwell_deadline_;
};

// Executes a validated DropPlan transactionally on a SettingsSnapshot.
// Returns std::nullopt on prohibited/waiting/none/invalid plans so the
// original snapshot stays untouched (C03).
[[nodiscard]] std::optional<SettingsSnapshot> ApplyDrop(
    const SettingsSnapshot& settings,
    const DragTargetSlot& source,
    const DropPlan& plan,
    const std::function<std::optional<std::string>()>& id_generator,
    std::string_view default_new_group_name = "New Group");

}  // namespace taskbar_group
