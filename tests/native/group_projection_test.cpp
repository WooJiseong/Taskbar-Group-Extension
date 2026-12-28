#include "layout/group_projection.h"
#include "settings/settings_snapshot.h"

#include <array>
#include <iostream>
#include <optional>
#include <string_view>

namespace {

using namespace std::string_view_literals;
using taskbar_group::BuildConfiguredProjection;
using taskbar_group::ConfiguredApp;
using taskbar_group::ConfiguredGroup;
using taskbar_group::GroupMarker;
using taskbar_group::NativeItemRef;
using taskbar_group::Projection;
using taskbar_group::ResolvedNativeItem;
using taskbar_group::SettingsSnapshot;

bool CheckEqual(
    std::string_view description,
    const std::optional<Projection>& actual,
    const std::optional<Projection>& expected) {
    if (actual != expected) {
        std::cerr << "Unexpected projection: " << description << '\n';
        return false;
    }
    return true;
}

SettingsSnapshot MakeTwoAppGroup() {
    SettingsSnapshot s;
    s.enabled = true;
    s.apps.push_back(ConfiguredApp{"a1", "App A", "synthetic-a"});
    s.apps.push_back(ConfiguredApp{"a2", "App B", "synthetic-b"});
    ConfiguredGroup g;
    g.id = "g1";
    g.name = "Group 1";
    g.children = {"a1", "a2"};
    s.groups.push_back(std::move(g));
    s.root_order = {"g1"};
    return s;
}

}  // namespace

int main() {
    const auto settings = MakeTwoAppGroup();
    // The Native order is B, A. Projected expanded children must follow group order (A, B).
    constexpr std::array strip{
        ResolvedNativeItem{"leading"},
        ResolvedNativeItem{"synthetic-b"},
        ResolvedNativeItem{""},
        ResolvedNativeItem{"synthetic-a"},
        ResolvedNativeItem{"trailing"},
    };
    constexpr std::array missing{
        ResolvedNativeItem{"leading"},
        ResolvedNativeItem{"synthetic-a"},
    };
    constexpr std::array duplicate{
        ResolvedNativeItem{"synthetic-a"},
        ResolvedNativeItem{"synthetic-b"},
        ResolvedNativeItem{"synthetic-a"},
    };
    constexpr std::array adjacent{
        ResolvedNativeItem{"synthetic-a"},
        ResolvedNativeItem{"synthetic-b"},
    };
    constexpr std::array unrelated_duplicates{
        ResolvedNativeItem{"other"},
        ResolvedNativeItem{"synthetic-a"},
        ResolvedNativeItem{"synthetic-b"},
        ResolvedNativeItem{"other"},
    };

    const std::array expanded{"g1"sv};
    bool passed = true;
    passed &= CheckEqual(
        "collapsed: hide both members and preserve other Native references",
        BuildConfiguredProjection(settings, strip, {}),
        Projection{NativeItemRef{0}, GroupMarker{"g1"}, NativeItemRef{2}, NativeItemRef{4}});
    passed &= CheckEqual(
        "expanded: preserve anchor and insert members in group order",
        BuildConfiguredProjection(settings, strip, expanded),
        Projection{
            NativeItemRef{0}, GroupMarker{"g1"}, NativeItemRef{3}, NativeItemRef{1},
            NativeItemRef{2}, NativeItemRef{4},
        });
    passed &= CheckEqual(
        "adjacent members at the ends of the input",
        BuildConfiguredProjection(settings, adjacent, expanded),
        Projection{GroupMarker{"g1"}, NativeItemRef{0}, NativeItemRef{1}});
    passed &= CheckEqual(
        "duplicate non-members pass through in Native order",
        BuildConfiguredProjection(settings, unrelated_duplicates, {}),
        Projection{NativeItemRef{0}, GroupMarker{"g1"}, NativeItemRef{3}});
    passed &= CheckEqual(
        "unresolved member leaves the Native strip unchanged",
        BuildConfiguredProjection(settings, missing, expanded),
        std::nullopt);
    passed &= CheckEqual(
        "an empty snapshot has no viable anchor for configured members",
        BuildConfiguredProjection(settings, {}, {}),
        std::nullopt);
    passed &= CheckEqual(
        "ambiguous member leaves the Native strip unchanged",
        BuildConfiguredProjection(settings, duplicate, {}),
        std::nullopt);

    auto disabled = settings;
    disabled.enabled = false;
    passed &= CheckEqual(
        "disabled snapshot falls back",
        BuildConfiguredProjection(disabled, strip, expanded),
        std::nullopt);

    return passed ? 0 : 1;
}
