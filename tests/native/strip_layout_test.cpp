#include "layout/strip_layout.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace taskbar_group;

constexpr auto kRev = "11111111111111111111111111111111";
constexpr auto kAppA = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr auto kAppB = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
constexpr auto kAppC = "cccccccccccccccccccccccccccccccc";
constexpr auto kGroup1 = "11111111111111111111111111111111";
constexpr auto kGroup2 = "22222222222222222222222222222222";
constexpr auto kGroup3 = "33333333333333333333333333333333";

void Expect(bool condition, std::string_view name) {
    if (!condition) {
        throw std::runtime_error(std::string(name));
    }
}

void TestMultiGroupAndEmptyAndDormant() {
    SettingsSnapshot settings{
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
            {kGroup2, "Empty", {}, false, true, std::nullopt},
            {kGroup3, "Group 3", {kAppC}, false, true, std::nullopt},
        },
        .root_order = {kGroup1, kGroup3, kGroup2},
    };

    const std::vector<StripNativeItem> items{
        {"", {0, 4, 44, 40}, false, true},          // 0: Start
        {"App.A", {48, 4, 44, 40}, false, true},    // 1: App A (visible)
        {"App.Other", {92, 4, 44, 40}, false, true},// 2: ungrouped native
        {"App.C", {136, 4, 44, 40}, false, true},   // 3: App C (visible)
        {"", {500, 4, 32, 40}, true, true},         // 4: trailing fixed overflow button
        {"App.B", {}, false, false},                // 5: App B (dormant/closed)
    };

    // Collapsed: Start(0..44), Group1(48..92), Other(92..136), Group3(136..180), Group2(180..224), Fixed(500..532)
    const auto collapsed = PlanMultiGroupStrip(settings, items, {}, 600.0f, 48.0f);
    Expect(collapsed.has_value(), "collapsed multi-group plan succeeds");
    Expect(collapsed->groups.size() == 3, "three groups planned");
    Expect(collapsed->dormant_buttons.empty(), "no dormant buttons when collapsed");
    Expect(collapsed->groups[0].group_id == kGroup1 && collapsed->groups[0].bounds.x == 48.0f, "group 1 anchored at App A");
    Expect(collapsed->native_slots[2].bounds.x == 92.0f && !collapsed->native_slots[2].hide, "ungrouped native follows group 1");
    Expect(collapsed->groups[1].group_id == kGroup3 && collapsed->groups[1].bounds.x == 136.0f, "group 3 follows ungrouped");
    Expect(collapsed->groups[2].group_id == kGroup2 && collapsed->groups[2].bounds.x == 180.0f, "empty group placed before trailing fixed slot");
    Expect(collapsed->native_slots[1].hide && collapsed->native_slots[3].hide, "grouped native items hidden when collapsed");

    // Mixed expansion: Group 1 and Group 3 BOTH expanded (C08), with App B dormant in Group 1!
    // Expanded members use compact 38px width (round(44 * 0.86)), +4px divider gap, +4px tray end pad.
    // G1(48..92) +4(div) +AppA(96..134) +AppB(134..172) +4(pad) = 176
    // Other(176..220), G3(220..264) +4(div) +AppC(268..306) +4(pad) = 310, G2(310..354)
    const std::array<std::string_view, 2> both_expanded{kGroup1, kGroup3};
    const auto expanded = PlanMultiGroupStrip(settings, items, both_expanded, 600.0f, 48.0f);
    Expect(expanded.has_value(), "mixed expansion succeeds");
    Expect(expanded->groups[0].bounds.x == 48.0f, "group 1 stays anchored");
    Expect(!expanded->native_slots[1].hide && expanded->native_slots[1].in_expanded_group &&
        expanded->native_slots[1].bounds.x == 96.0f && expanded->native_slots[1].bounds.width == 38.0f,
        "App A expanded inline with compact 38px width");
    Expect(expanded->dormant_buttons.size() == 1 && expanded->dormant_buttons[0].app_key == "App.B" &&
        expanded->dormant_buttons[0].bounds.x == 134.0f && expanded->dormant_buttons[0].bounds.width == 38.0f,
        "dormant App B launch button inline after App A with compact 38px width");
    Expect(expanded->native_slots[2].bounds.x == 176.0f && !expanded->native_slots[2].in_expanded_group &&
        expanded->native_slots[2].bounds.width == 44.0f, "ungrouped native shifted right at full 44px width");
    Expect(expanded->groups[1].bounds.x == 220.0f, "group 3 shifted right");
    Expect(!expanded->native_slots[3].hide && expanded->native_slots[3].in_expanded_group &&
        expanded->native_slots[3].bounds.x == 268.0f && expanded->native_slots[3].bounds.width == 38.0f,
        "App C expanded inline with compact 38px width");
    Expect(expanded->groups[2].bounds.x == 310.0f, "empty group 2 shifted right");
    Expect(expanded->groups[0].member_bounds.size() == 2, "group 1 tracks both live and dormant member rects");

    // Overflow guard: if strip_width is too narrow to fit expanded groups before fixed slot, fail-safe returns nullopt.
    Expect(!PlanMultiGroupStrip(settings, items, both_expanded, 250.0f, 48.0f).has_value(),
        "overflow beyond strip width fails closed");
}

void TestReorderedGroupsNoFloatingGapAndRootAppReorder() {
    // Regression for floating-gap bug: G1 owns earlier apps (x=160, 204),
    // G2 owns later apps (x=248, 292), and rootOrder puts G2 BEFORE G1!
    constexpr auto kAppD = "dddddddddddddddddddddddddddddddd";
    SettingsSnapshot s{
        .revision = kRev,
        .enabled = true,
        .interaction = {},
        .nested_groups = false,
        .group_overrides = false,
        .apps = {
            {kAppA, "A", "App.A"},
            {kAppB, "B", "App.B"},
            {kAppC, "C", "App.C"},
            {kAppD, "D", "App.D"},
        },
        .groups = {
            {kGroup1, "Group 1", {kAppA, kAppB}, false, true, std::nullopt},
            {kGroup2, "Group 2", {kAppC, kAppD}, false, true, std::nullopt},
        },
        .root_order = {kGroup2, kGroup1},
    };
    const std::vector<StripNativeItem> items{
        {"", {0, 4, 44, 40}, false, true},        // Start
        {"", {44, 4, 44, 40}, false, true},       // TaskView
        {"App.A", {88, 4, 44, 40}, false, true},  // in G1
        {"App.B", {132, 4, 44, 40}, false, true}, // in G1
        {"App.C", {176, 4, 44, 40}, false, true}, // in G2
        {"App.D", {220, 4, 44, 40}, false, true}, // in G2
    };
    const auto plan = PlanMultiGroupStrip(s, items, {}, 600.0f, 48.0f);
    Expect(plan.has_value() && plan->groups.size() == 2, "reordered groups planned");
    Expect(plan->groups[0].group_id == kGroup2 && plan->groups[0].bounds.x == 88.0f,
        "G2 anchors immediately after TaskView at x=88 with zero floating gap");
    Expect(plan->groups[1].group_id == kGroup1 && plan->groups[1].bounds.x == 132.0f,
        "G1 immediately follows G2 at x=132");

    // Ungrouped App <-> App reordering: swap App.B before App.A in root_order.
    SettingsSnapshot app_swap{
        .revision = kRev,
        .enabled = true,
        .interaction = {},
        .nested_groups = false,
        .group_overrides = false,
        .apps = {
            {kAppA, "A", "App.A"},
            {kAppB, "B", "App.B"},
        },
        .groups = {},
        .root_order = {kAppB, kAppA},
    };
    const std::vector<StripNativeItem> app_items{
        {"", {0, 4, 44, 40}, false, true},
        {"App.A", {44, 4, 44, 40}, false, true},
        {"App.B", {88, 4, 44, 40}, false, true},
        {"App.C", {132, 4, 44, 40}, false, true},
    };
    const auto swapped = PlanMultiGroupStrip(app_swap, app_items, {}, 600.0f, 48.0f);
    Expect(swapped.has_value(), "ungrouped app reorder planned");
    Expect(swapped->native_slots[2].bounds.x == 44.0f && swapped->native_slots[1].bounds.x == 88.0f &&
        swapped->native_slots[3].bounds.x == 132.0f,
        "App.B slides into x=44 and App.A slides into x=88");
}

void TestOverflowGroupInternalScroll() {
    constexpr auto kAppD = "dddddddddddddddddddddddddddddddd";
    constexpr auto kAppE = "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee";
    SettingsSnapshot s{
        .revision = kRev,
        .enabled = true,
        .interaction = {},
        .nested_groups = false,
        .group_overrides = false,
        .apps = {
            {kAppA, "A", "App.A"},
            {kAppB, "B", "App.B"},
            {kAppC, "C", "App.C"},
            {kAppD, "D", "App.D"},
            {kAppE, "E", "App.E"},
        },
        .groups = {
            {kGroup1, "BigGroup", {kAppA, kAppB, kAppC, kAppD, kAppE}, false, true, std::nullopt},
        },
        .root_order = {kGroup1},
    };
    // Strip width 320, trailing fixed slot at x=288..320.
    // Prefix Start(0..44) + G1(44..88) + Other(44px) = 132px; remaining for expanded members+scroll = 156px!
    // 5 members * 38px = 190px > 156px -> activates F05 group-internal scroll!
    const std::vector<StripNativeItem> items{
        {"", {0, 4, 44, 40}, false, true},          // 0: Start
        {"App.A", {44, 4, 44, 40}, false, true},    // 1
        {"App.B", {88, 4, 44, 40}, false, true},    // 2
        {"App.C", {132, 4, 44, 40}, false, true},   // 3
        {"App.D", {176, 4, 44, 40}, false, true},   // 4
        {"App.E", {220, 4, 44, 40}, false, true},   // 5
        {"App.Other", {244, 4, 44, 40}, false, true}, // 6: trailing ungrouped
        {"", {288, 4, 32, 40}, true, true},         // 7: trailing fixed protected slot
    };
    const std::array<std::string_view, 1> exp{kGroup1};
    const auto p0 = PlanMultiGroupStrip(s, items, exp, 320.0f, 48.0f);
    Expect(p0.has_value() && p0->groups.size() == 1, "F05 overflow scroll plan succeeds");
    const auto& g0 = p0->groups[0];
    Expect(g0.overflowed && g0.total_members == 5 && g0.visible_members == 2 && g0.scroll_offset == 0,
        "F05 fits 2 of 5 members with scroll buttons without intruding trailing fixed slot");
    Expect(g0.scroll_left_bounds.width == kExpandedScrollButtonWidth &&
        g0.scroll_right_bounds.width == kExpandedScrollButtonWidth,
        "F05 scroll buttons allocated");
    Expect(!p0->native_slots[1].hide && !p0->native_slots[2].hide &&
        p0->native_slots[3].hide && p0->native_slots[4].hide && p0->native_slots[5].hide,
        "F05 offset=0 shows A,B and hides C,D,E");
    Expect(!p0->native_slots[6].hide && p0->native_slots[6].bounds.x + p0->native_slots[6].bounds.width <= 288.0f,
        "F05 trailing ungrouped app stays visible before fixed slot");

    // Scroll to offset=2 -> shows C,D and hides A,B,E.
    const std::map<std::string_view, std::size_t> off2{{kGroup1, 2}};
    const auto p2 = PlanMultiGroupStrip(s, items, exp, 320.0f, 48.0f, off2);
    Expect(p2.has_value() && p2->groups[0].scroll_offset == 2 &&
        p2->native_slots[1].hide && p2->native_slots[2].hide &&
        !p2->native_slots[3].hide && !p2->native_slots[4].hide && p2->native_slots[5].hide,
        "F05 offset=2 shifts window to C,D");

    // Out-of-bounds offset=99 clamps to total - visible = 3 (D,E).
    const std::map<std::string_view, std::size_t> off99{{kGroup1, 99}};
    const auto p99 = PlanMultiGroupStrip(s, items, exp, 320.0f, 48.0f, off99);
    Expect(p99.has_value() && p99->groups[0].scroll_offset == 3 &&
        !p99->native_slots[4].hide && !p99->native_slots[5].hide,
        "F05 excessive offset clamps cleanly to tail");
}

}  // namespace

int main() {
    try {
        TestMultiGroupAndEmptyAndDormant();
        TestReorderedGroupsNoFloatingGapAndRootAppReorder();
        TestOverflowGroupInternalScroll();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
