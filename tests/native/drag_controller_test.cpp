#include "interaction/drag_controller.h"

#include <cstdio>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace taskbar_group;
using namespace std::literals;

constexpr auto kRev = "11111111111111111111111111111111";
constexpr auto kAppA = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr auto kAppB = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
constexpr auto kAppC = "cccccccccccccccccccccccccccccccc";
constexpr auto kGroup1 = "11111111111111111111111111111111";
constexpr auto kGroup2 = "22222222222222222222222222222222";
constexpr auto kNewId1 = "99999999999999999999999999999901";
constexpr auto kNewId2 = "99999999999999999999999999999902";

void Expect(bool condition, std::string_view name) {
    if (!condition) {
        throw std::runtime_error(std::string(name));
    }
}

void TestHitZones() {
    constexpr StripRect slot{100.0f, 4.0f, 100.0f, 40.0f};
    Expect(ClassifyHorizontalDropZone(slot, 99.9f) == DropZone::none, "outside left");
    Expect(ClassifyHorizontalDropZone(slot, 100.0f) == DropZone::before, "left edge 0%");
    Expect(ClassifyHorizontalDropZone(slot, 129.9f) == DropZone::before, "left 29.9%");
    Expect(ClassifyHorizontalDropZone(slot, 130.0f) == DropZone::center, "center start 30%");
    Expect(ClassifyHorizontalDropZone(slot, 150.0f) == DropZone::center, "center 50%");
    Expect(ClassifyHorizontalDropZone(slot, 170.0f) == DropZone::center, "center end 70%");
    Expect(ClassifyHorizontalDropZone(slot, 170.1f) == DropZone::after, "right 70.1%");
    Expect(ClassifyHorizontalDropZone(slot, 199.9f) == DropZone::after, "right edge");
    Expect(ClassifyHorizontalDropZone(slot, 200.0f) == DropZone::none, "outside right");
}

void TestDragScenarios() {
    SettingsSnapshot base{
        .revision = kRev,
        .enabled = true,
        .interaction = {},
        .nested_groups = false,
        .group_overrides = false,
        .apps = {
            {kAppA, "App A", "App.A"},
            {kAppB, "App B", "App.B"},
            {kAppC, "App C", "App.C"},
        },
        .groups = {
            {kGroup1, "Group 1", {kAppA, kAppB}, false, true, std::nullopt},
            {kGroup2, "Group 2", {}, false, true, std::nullopt},
        },
        .root_order = {kGroup1, kAppC, kGroup2},
    };

    const std::vector<DragTargetSlot> slots{
        {kGroup1, "Group 1", true, std::nullopt, 0, {100, 4, 44, 40}},
        {"App.A", "App A", false, kGroup1, 0, {144, 4, 44, 40}},
        {"App.B", "App B", false, kGroup1, 1, {188, 4, 44, 40}},
        {"App.C", "App C", false, std::nullopt, 1, {232, 4, 44, 40}},
        {kGroup2, "Group 2", true, std::nullopt, 2, {276, 4, 44, 40}},
    };

    int next_seq = 0;
    const auto gen_id = [&]() -> std::optional<std::string> {
        return (++next_seq == 1) ? std::string(kNewId1) : std::string(kNewId2);
    };

    const Clock::time_point t0{};
    DragController drag;

    // C02: Reorder inside group (drag App B onto left 30% of App A -> [App B, App A]).
    drag.Begin(slots[2], t0);
    auto plan = drag.Evaluate(base, slots, 148.0f, 20.0f, t0 + 50ms);
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::before &&
        plan.destination_group_id == kGroup1, "reorder inside group immediate on outer 30%");
    auto res = ApplyDrop(base, slots[2], plan, gen_id);
    Expect(res.has_value() && res->groups[0].children == (std::vector<std::string>{kAppB, kAppA}),
        "applied reorder inside group");

    // C02: Move App B into Group 2 via center 40% dwell!
    plan = drag.Evaluate(base, slots, 298.0f, 20.0f, t0 + 100ms);
    Expect(plan.action == DropAction::waiting_dwell, "center drop waits for dwell");
    Expect(!ApplyDrop(base, slots[2], plan, gen_id).has_value(), "releasing before dwell does not mutate");
    plan = drag.Evaluate(base, slots, 298.0f, 20.0f, t0 + 460ms);
    Expect(plan.action == DropAction::add_to_group && plan.destination_group_id == kGroup2,
        "after 350ms dwell, App B adds to Group 2");
    res = ApplyDrop(base, slots[2], plan, gen_id);
    Expect(res.has_value() && res->groups[0].children == std::vector<std::string>{kAppA} &&
        res->groups[1].children == std::vector<std::string>{kAppB}, "moved App B from Group 1 to Group 2");

    // C02: Move App B out of Group 1 to root (outer 30% after App C).
    plan = drag.Evaluate(base, slots, 272.0f, 20.0f, t0 + 500ms);
    Expect(plan.action == DropAction::reorder && !plan.destination_group_id.has_value(), "move out to root");
    res = ApplyDrop(base, slots[2], plan, gen_id);
    Expect(res.has_value() && res->groups[0].children == std::vector<std::string>{kAppA} &&
        res->root_order == (std::vector<std::string>{kGroup1, kAppC, kAppB, kGroup2}),
        "App B moved out of Group 1 to root after App C");

    // C03: Invalid drops — Group 2 into expanded Group 1's members (nested_groups=false),
    // duplicate App->own Group center, and neutral self-drop (DropAction::none, no error badge!).
    drag.Begin(slots[4], t0);
    plan = drag.Evaluate(base, slots, 166.0f, 20.0f, t0 + 50ms);
    Expect(plan.action == DropAction::prohibited, "dragging group into another group's members prohibited when labs off");
    Expect(!ApplyDrop(base, slots[4], plan, gen_id).has_value(), "prohibited nested drop does not mutate");

    // Self-drop over own slot is neutral (DropAction::none), never prohibited.
    plan = drag.Evaluate(base, slots, 298.0f, 20.0f, t0 + 50ms);
    Expect(plan.action == DropAction::none, "self-drop is neutral no-op");

    // Duplicate App->own Group center is prohibited.
    drag.Begin(slots[1], t0);
    plan = drag.Evaluate(base, slots, 122.0f, 20.0f, t0 + 500ms);
    Expect(plan.action == DropAction::prohibited, "App onto its own parent group is prohibited");

    // C02: Reorder Group 2 before Group 1 at root using natural 50% midpoint split!
    drag.Begin(slots[4], t0);
    plan = drag.Evaluate(base, slots, 118.0f, 20.0f, t0 + 50ms); // 41% of Group 1 -> before Group 1!
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::before && !plan.destination_group_id.has_value(),
        "group midpoint left half reorders before Group 1");
    res = ApplyDrop(base, slots[4], plan, gen_id);
    Expect(res.has_value() && res->root_order == (std::vector<std::string>{kGroup2, kGroup1, kAppC}),
        "Group 2 reordered before Group 1");
    // Dragging past left edge of Group 1 with upward vertical drift still reorders before Group 1!
    plan = drag.Evaluate(base, slots, 88.0f, -15.0f, t0 + 60ms);
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::before && plan.target_id == kGroup1,
        "left-gutter + upward drift still reorders before Group 1");
    // Dragging Group 1 rightward past 50% midpoint of Group 2 reorders after Group 2!
    drag.Begin(slots[0], t0);
    plan = drag.Evaluate(base, slots, 302.0f, 20.0f, t0 + 50ms); // 59% of Group 2 -> after Group 2!
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::after && plan.target_id == kGroup2,
        "Group 1 right half of Group 2 reorders after Group 2");
    res = ApplyDrop(base, slots[0], plan, gen_id);
    Expect(res.has_value() && res->root_order == (std::vector<std::string>{kAppC, kGroup2, kGroup1}),
        "Group 1 moved after Group 2");
    // Dragging Group 1 over root App C right half also smoothly reorders after App C (no prohibited error!).
    plan = drag.Evaluate(base, slots, 260.0f, 20.0f, t0 + 50ms);
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::after && plan.target_id == "App.C",
        "Group over root App right half smoothly reorders after App C");
    plan = drag.Evaluate(base, slots, 340.0f, 20.0f, t0 + 60ms);
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::after && plan.target_id == kGroup2,
        "right-gutter reorders after Group 2");

    // C01: Create Group from two ungrouped apps via center 40% dwell (including unconfigured native App D!).
    const std::vector<DragTargetSlot> root_slots{
        {"App.C", "App C", false, std::nullopt, 0, {100, 4, 44, 40}},
        {"App.D", "App D", false, std::nullopt, 1, {144, 4, 44, 40}},
    };
    drag.Begin(root_slots[1], t0);
    plan = drag.Evaluate(base, root_slots, 122.0f, 20.0f, t0 + 100ms);
    Expect(plan.action == DropAction::waiting_dwell, "App->App center waits for dwell");
    plan = drag.Evaluate(base, root_slots, 122.0f, 20.0f, t0 + 500ms);
    Expect(plan.action == DropAction::create_group, "App->App center arms create_group after dwell");
    res = ApplyDrop(base, root_slots[1], plan, gen_id, "Paired");
    Expect(res.has_value() && res->groups.size() == 3 && res->apps.size() == 4 &&
        res->groups[2].name == "Paired" && res->groups[2].children.size() == 2,
        "App->App center drop creates new group with both apps");

    // C03: Cancel leaves DragController inactive and produces no drop.
    drag.Cancel();
    Expect(!drag.Active(), "cancel deactivates drag");
}

void TestUngroupedRootAppReorder() {
    SettingsSnapshot empty{};
    empty.revision = kRev;
    empty.enabled = true;
    int seq = 0;
    const auto gen_id = [&seq]() -> std::optional<std::string> {
        char buf[33]{};
        std::snprintf(buf, sizeof(buf), "9999999999999999999999999999%04x", ++seq);
        return std::string(buf);
    };

    const std::vector<DragTargetSlot> slots{
        {"App.Edge", "Edge", false, std::nullopt, 0, {100, 4, 44, 40}},
        {"App.Explorer", "Explorer", false, std::nullopt, 0, {144, 4, 44, 40}},
        {"App.Notepad", "Notepad", false, std::nullopt, 0, {188, 4, 44, 40}},
        {"App.Calc", "Calc", false, std::nullopt, 0, {232, 4, 44, 40}},
    };

    DragController drag;
    const auto t0 = Clock::now();

    const auto find_id = [](const SettingsSnapshot& s, std::string_view aumid) -> std::string {
        for (const auto& app : s.apps) {
            if (app.app_user_model_id == aumid) {
                return app.id;
            }
        }
        throw std::runtime_error("missing app " + std::string(aumid));
    };

    // Adjacent ungrouped swap: drag Calc onto left 30% of Notepad -> unified [Edge, Explorer, Calc, Notepad].
    drag.Begin(slots[3], t0);
    auto plan = drag.Evaluate(empty, slots, 192.0f, 20.0f, t0 + 50ms);
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::before, "adjacent app reorder before");
    auto res = ApplyDrop(empty, slots[3], plan, gen_id);
    Expect(res.has_value() && res->root_order.size() == 4,
        "adjacent ungrouped app swap builds unified rootOrder");
    const auto edge_id = find_id(*res, "App.Edge");
    const auto exp_id = find_id(*res, "App.Explorer");
    const auto calc_id = find_id(*res, "App.Calc");
    const auto note_id = find_id(*res, "App.Notepad");
    Expect(res->root_order == (std::vector<std::string>{edge_id, exp_id, calc_id, note_id}),
        "Calc placed before Notepad preserving Edge and Explorer");

    // Multi-hop rightward swap: drag Explorer onto right 30% of Calc -> [Edge, Notepad, Calc, Explorer].
    drag.Begin(slots[1], t0);
    plan = drag.Evaluate(empty, slots, 270.0f, 20.0f, t0 + 50ms);
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::after, "multi-hop app reorder after");
    res = ApplyDrop(empty, slots[1], plan, gen_id);
    Expect(res.has_value() && res->root_order.size() == 4,
        "multi-hop rightward swap builds unified rootOrder");
    const auto ed2 = find_id(*res, "App.Edge");
    const auto n_id = find_id(*res, "App.Notepad");
    const auto c_id = find_id(*res, "App.Calc");
    const auto e_id = find_id(*res, "App.Explorer");
    Expect(res->root_order == (std::vector<std::string>{ed2, n_id, c_id, e_id}),
        "Explorer placed after Calc without pulling Calc ahead of Notepad");

    // Issue 2 regression: swapping two ungrouped apps to the LEFT of an unrelated Group 1
    // MUST NOT pull Group 1 in front of them!
    SettingsSnapshot with_later_group{
        .revision = kRev,
        .enabled = true,
        .apps = {{kAppA, "Store", "App.Store"}, {kAppB, "Note", "App.Note"}},
        .groups = {{kGroup1, "G1", {kAppA, kAppB}, false, true, std::nullopt}},
        .root_order = {kGroup1},
    };
    const std::vector<DragTargetSlot> mixed_slots{
        {"App.Firefox", "Firefox", false, std::nullopt, 0, {100, 4, 44, 40}},
        {"App.Explorer", "Explorer", false, std::nullopt, 1, {144, 4, 44, 40}},
        {"App.Edge", "Edge", false, std::nullopt, 2, {188, 4, 44, 40}},
        {kGroup1, "G1", true, std::nullopt, 0, {232, 4, 44, 40}},
        {"App.Calc", "Calc", false, std::nullopt, 3, {276, 4, 44, 40}},
    };
    drag.Begin(mixed_slots[1], t0); // Explorer
    plan = drag.Evaluate(with_later_group, mixed_slots, 105.0f, 20.0f, t0 + 50ms); // left 30% of Firefox
    Expect(plan.action == DropAction::reorder && plan.zone == DropZone::before, "Explorer before Firefox");
    res = ApplyDrop(with_later_group, mixed_slots[1], plan, gen_id);
    Expect(res.has_value() && res->root_order.size() == 5, "unified mixed rootOrder has 5 peers");
    const auto ff_id = find_id(*res, "App.Firefox");
    const auto ex_id = find_id(*res, "App.Explorer");
    const auto eg_id = find_id(*res, "App.Edge");
    const auto ca_id = find_id(*res, "App.Calc");
    Expect(res->root_order == (std::vector<std::string>{ex_id, ff_id, eg_id, kGroup1, ca_id}),
        "Group 1 stays at slot 3 and does NOT jump ahead of Explorer/Firefox");
}

}  // namespace

int main() {
    try {
        TestHitZones();
        TestDragScenarios();
        TestUngroupedRootAppReorder();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
