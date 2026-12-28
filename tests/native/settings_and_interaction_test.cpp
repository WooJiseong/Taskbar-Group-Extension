#include "adapter/explorer_build.h"
#include "interaction/expansion_controller.h"
#include "layout/group_projection.h"
#include "runtime/group_runtime.h"
#include "settings/settings_snapshot.h"

#include <array>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {

using namespace taskbar_group;
using namespace std::literals;

void Expect(bool condition, std::string_view case_name) {
    if (!condition) {
        throw std::runtime_error(std::string(case_name));
    }
}

void TestSettings(std::string input) {
    const auto parsed = ParseSettings(input);
    Expect(parsed && parsed->groups.size() == 2 && parsed->apps.size() == 2, "read shared fixture");
    const auto& settings = *parsed;
    Expect(!settings.groups.front().bulk_launch_locked && settings.groups.front().bulk_close_locked,
        "asymmetric bulk defaults");

    constexpr std::array native{
        ResolvedNativeItem{"unrelated"}, ResolvedNativeItem{"Synthetic.A"},
        ResolvedNativeItem{"another"}, ResolvedNativeItem{"Synthetic.B", false},
    };
    const auto& group = settings.groups.front().id;
    const auto& empty_group = settings.groups.back().id;
    Expect(BuildConfiguredProjection(settings, native, {}) ==
        Projection{NativeItemRef{0}, GroupMarker{group}, NativeItemRef{2}, GroupMarker{empty_group}},
        "collapsed projection preserves unrelated Native items and the empty group");
    const std::array expanded{std::string_view(group)};
    Expect(BuildConfiguredProjection(settings, native, expanded) ==
        Projection{NativeItemRef{0}, GroupMarker{group}, NativeItemRef{1}, NativeItemRef{3},
            NativeItemRef{2}, GroupMarker{empty_group}},
        "expanded projection reuses the retained closed app reference");
    Expect(!BuildConfiguredProjection(settings, std::span(native).first(3), expanded),
        "unresolved Native identity falls back");
    auto disabled = settings;
    disabled.enabled = false;
    Expect(!BuildConfiguredProjection(disabled, native, expanded), "disabled snapshot falls back");
    const std::array app_states{
        AppRuntimeState{settings.apps[0].id, true, true, false, true},
        AppRuntimeState{settings.apps[1].id, false, false, true, false},
    };
    const auto& configured_group = settings.groups.front();
    Expect(SummarizeGroup(settings, configured_group, app_states) ==
        GroupPresentation{Activity::active, true, true}, "aggregate Native activity, attention, and badge separately");
    Expect(PlanBulkAction(settings, configured_group, app_states, BulkAction::launch) ==
        std::vector{settings.apps[1].id}, "unlocked launch only targets a known non-running app");
    Expect(PlanBulkAction(settings, configured_group, app_states, BulkAction::close).empty(),
        "bulk close is locked by default");
    auto unlocked = configured_group;
    unlocked.bulk_close_locked = false;
    Expect(PlanBulkAction(settings, unlocked, app_states, BulkAction::close) ==
        std::vector{settings.apps[0].id}, "unlocked close only plans a graceful close for running apps");
    Expect(PlanBulkAction(settings, configured_group, std::span(app_states).first(1), BulkAction::launch).empty(),
        "missing runtime state is not treated as closed");

    constexpr ExplorerBuild target{
        26300, 10251, {{{0x3514BE30, 0x338000}, {0x8718CD74, 0x321000},
                       {0x6ADFFBF3, 0x99B000}, {0xA08D75B8, 0x584000}}},
    };
    Expect(MatchesExplorerTarget(target), "target 26300.10251 Explorer build matches");
    auto changed_build = target;
    ++changed_build.revision;
    Expect(!MatchesExplorerTarget(changed_build), "an unrecognized OS revision is rejected");
    auto changed_image = target;
    ++changed_image.images[2].timestamp;
    Expect(!MatchesExplorerTarget(changed_image), "a different Taskbar.View image is rejected");

    auto broken = input;
    broken.replace(input.find("\"schemaVersion\": 1"), "\"schemaVersion\": 1"sv.size(), "\"schemaVersion\": 2");
    Expect(!ParseSettings(broken), "unknown schema falls back");
    broken = input;
    broken.replace(input.find("Synthetic.B"), "Synthetic.B"sv.size(), "Synthetic.A");
    Expect(!ParseSettings(broken), "duplicate AUMID falls back");
    broken = input;
    broken.replace(input.find("\"enabled\":"), "\"enabled\":"sv.size(), "\"enabled\": false, \"enabled\":");
    Expect(!ParseSettings(broken), "duplicate JSON property falls back");
    input.push_back('\0');
    Expect(!ParseSettings(input), "NUL-terminated prefix falls back");
}

void TestInteraction() {
    const std::array groups{
        GroupInteractionSettings{"A", {}},
        GroupInteractionSettings{"B", {.click_mode = ClickMode::toggle}},
    };
    const Clock::time_point start{};
    ExpansionController monitor(groups);
    ExpansionController secondary_monitor(groups);
    monitor.SetPointer("A", start);
    Expect(monitor.NextDeadline() == start + 200ms, "one-shot open deadline");
    monitor.Advance(start + 199ms);
    Expect(monitor.State("A") == ExpansionState::collapsed, "no early open");
    monitor.Advance(start + 200ms);
    Expect(monitor.State("A") == ExpansionState::hover, "hover opened");
    Expect(secondary_monitor.State("A") == ExpansionState::collapsed, "monitor state is independent");
    monitor.SetProtected("A", true, start + 210ms);
    monitor.SetPointer("B", start + 220ms);
    monitor.Advance(start + 450ms);
    Expect(monitor.State("A") == ExpansionState::hover && monitor.State("B") == ExpansionState::collapsed &&
        !monitor.NextDeadline(), "protected hover is retained without a polling deadline");
    monitor.SetProtected("A", false, start + 460ms);
    Expect(monitor.State("A") == ExpansionState::collapsed && monitor.State("B") == ExpansionState::hover,
        "only one group is hover-expanded");
    monitor.Click("B", start + 470ms);
    Expect(monitor.State("B") == ExpansionState::locked, "toggle lock");
    monitor.Click("B", start + 480ms);
    monitor.Advance(start + 800ms);
    Expect(monitor.State("B") == ExpansionState::collapsed, "toggle off suppresses immediate reopening");
    monitor.SetPointer("A", start + 810ms);
    monitor.Click("A", start + 820ms);
    monitor.SetPointer("B", start + 830ms);
    monitor.Advance(start + 1030ms);
    Expect(monitor.State("A") == ExpansionState::locked && monitor.State("B") == ExpansionState::hover,
        "hover and timed lock can coexist");
    monitor.SetPointer("A", start + 3000ms);
    monitor.SetPointer(std::nullopt, start + 4000ms);
    monitor.Advance(start + 8999ms);
    Expect(monitor.State("A") == ExpansionState::locked, "re-entry resets the timed lock deadline");
    monitor.Advance(start + 9000ms);
    Expect(monitor.State("A") == ExpansionState::collapsed, "timed lock expires after departure");
}

}  // namespace

int main(int argc, char** argv) {
    try {
        Expect(argc == 2, "expected shared fixture path");
        std::ifstream fixture(argv[1], std::ios::binary);
        Expect(fixture.good(), "open shared fixture");
        TestSettings({std::istreambuf_iterator<char>{fixture}, {}});
        TestInteraction();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
