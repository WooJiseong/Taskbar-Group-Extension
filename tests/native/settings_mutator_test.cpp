#include "layout/group_projection.h"
#include "settings/settings_mutator.h"

#include <array>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace taskbar_group;

constexpr auto kRev = "00000000000000000000000000000000";
constexpr auto kAppA = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
constexpr auto kAppB = "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
constexpr auto kAppC = "cccccccccccccccccccccccccccccccc";
constexpr auto kGroup1 = "11111111111111111111111111111111";
constexpr auto kGroup2 = "22222222222222222222222222222222";

void Expect(bool condition, std::string_view name) {
    if (!condition) {
        throw std::runtime_error(std::string(name));
    }
}

SettingsSnapshot EmptySnapshot() {
    return SettingsSnapshot{
        .revision = kRev,
        .enabled = true,
        .interaction = {},
        .nested_groups = false,
        .group_overrides = false,
        .apps = {},
        .groups = {},
        .root_order = {},
    };
}

void TestMutationsAndRoundtrip() {
    auto s = EmptySnapshot();
    const auto s1 = AddApp(s, kAppA, "App A", "Synthetic.A");
    Expect(s1.has_value() && s1->apps.size() == 1 && s1->root_order == std::vector<std::string>{kAppA}, "add app A");

    const auto s2 = AddApp(*s1, kAppB, "App B", "Synthetic.B");
    Expect(s2.has_value() && s2->apps.size() == 2, "add app B");

    // Duplicate AUMID rejected (C03).
    Expect(!AddApp(*s2, kAppC, "Dup", "Synthetic.A").has_value(), "duplicate AUMID rejected");

    // Create empty group (C04).
    const auto s3 = AddGroup(*s2, kGroup1, "Empty Group");
    Expect(s3.has_value() && s3->groups.size() == 1 && s3->groups[0].children.empty(), "empty group created");

    // Move App A and App B into Group 1 (C02).
    const auto s4 = MoveItem(*s3, kAppA, kGroup1, 0);
    Expect(s4.has_value() && s4->groups[0].children == std::vector<std::string>{kAppA}, "move A into group 1");
    const auto s5 = MoveItem(*s4, kAppB, kGroup1, 1);
    Expect(s5.has_value() && s5->groups[0].children == (std::vector<std::string>{kAppA, kAppB}), "move B into group 1");

    // Reorder inside group (C02).
    const auto s6 = MoveItem(*s5, kAppB, kGroup1, 0);
    Expect(s6.has_value() && s6->groups[0].children == (std::vector<std::string>{kAppB, kAppA}), "reorder within group");

    // Create Group 2 and test nested rejection when labs.nestedGroups == false (C03).
    const auto s7 = AddGroup(*s6, kGroup2, "Group 2");
    Expect(s7.has_value(), "add group 2");
    Expect(!MoveItem(*s7, kGroup2, kGroup1, 0).has_value(), "nested group rejected when labs off");
    Expect(!MoveItem(*s7, kGroup1, kGroup1, 0).has_value(), "self-cycle rejected");

    // Move B from Group 1 to Group 2, then out to root (C02).
    const auto s8 = MoveItem(*s7, kAppB, kGroup2, 0);
    Expect(s8.has_value() && s8->groups[0].children == std::vector<std::string>{kAppA} &&
        s8->groups[1].children == std::vector<std::string>{kAppB}, "move between groups");

    // Reorder Group 2 before Group 1 in root (C02).
    const auto s9 = MoveItem(*s8, kGroup2, std::nullopt, 0);
    Expect(s9.has_value() && s9->root_order == (std::vector<std::string>{kGroup2, kGroup1}), "reorder group at root");

    // Move B out of Group 2 to root -> Group 2 stays as empty group (C04).
    const auto s10 = MoveItem(*s9, kAppB, std::nullopt, 2);
    Expect(s10.has_value() && s10->groups[1].children.empty() &&
        s10->root_order == (std::vector<std::string>{kGroup2, kGroup1, kAppB}), "move out keeps empty group");

    // Ungroup Group 1 -> restores App A to Group 1's slot without removing App A (C04).
    const auto s11 = Ungroup(*s10, kGroup1);
    Expect(s11.has_value() && s11->groups.size() == 1 && s11->apps.size() == 2 &&
        s11->root_order == (std::vector<std::string>{kGroup2, kAppA, kAppB}), "ungroup restores children to root");

    // CreateGroupFromApps (C01: App B dropped onto App A).
    const auto s12 = CreateGroupFromApps(*s11, kGroup1, "Combined", kAppA, kAppB);
    Expect(s12.has_value() && s12->groups.size() == 2 &&
        s12->root_order == (std::vector<std::string>{kGroup2, kGroup1}) &&
        s12->groups[1].children == (std::vector<std::string>{kAppA, kAppB}), "create group from two apps");

    // Rename group + invalid empty name rejected.
    const auto s13 = RenameGroup(*s12, kGroup1, "Renamed");
    Expect(s13.has_value() && s13->groups[1].name == "Renamed", "rename group");
    Expect(!RenameGroup(*s12, kGroup1, "   ").has_value(), "blank group name rejected");

    // SetGroupIcon: emoji + glyph + custom image + composite reset + invalid inputs rejected (F01).
    const auto s_emoji = SetGroupIcon(*s13, kGroup1, {GroupIconMode::emoji, "", "", "", "\xF0\x9F\x9A\x80"});
    Expect(s_emoji.has_value() && s_emoji->groups[1].icon.mode == GroupIconMode::emoji &&
        s_emoji->groups[1].icon.emoji == "\xF0\x9F\x9A\x80", "set emoji group icon");
    Expect(!SetGroupIcon(*s13, kGroup1, {GroupIconMode::emoji, "", "", "", "   "}).has_value(),
        "blank emoji rejected");
    const auto s_glyph = SetGroupIcon(*s_emoji, kGroup1, {GroupIconMode::glyph, "#0078D4", "", "code", ""});
    Expect(s_glyph.has_value() && s_glyph->groups[1].icon.mode == GroupIconMode::glyph &&
        s_glyph->groups[1].icon.glyph == "code" && s_glyph->groups[1].icon.color == "#0078D4",
        "set glyph group icon");
    const auto s_img = SetGroupIcon(*s_glyph, kGroup2, {GroupIconMode::image, "", "custom_icon_1.png", "", ""});
    Expect(s_img.has_value() && s_img->groups[0].icon.mode == GroupIconMode::image &&
        s_img->groups[0].icon.image_file == "custom_icon_1.png", "set custom image icon");
    Expect(!SetGroupIcon(*s13, kGroup1, {GroupIconMode::glyph, "#0078D4", "", "BAD KEY!", ""}).has_value(),
        "invalid glyph key rejected");
    Expect(!SetGroupIcon(*s13, kGroup1, {GroupIconMode::solid, "blue", "", "", ""}).has_value(),
        "invalid hex color rejected");
    Expect(!SetGroupIcon(*s13, kGroup1, {GroupIconMode::image, "", "../escape.png", "", ""}).has_value(),
        "path traversal image filename rejected");
    const auto s_reset = SetGroupIcon(*s_img, kGroup1, {GroupIconMode::composite, "", "", "", ""});
    Expect(s_reset.has_value() && s_reset->groups[1].icon.mode == GroupIconMode::composite,
        "reset icon back to composite");

    // SetGroupBulkLocks persistence (F03): defaults are launch unlocked (false), close locked (true).
    Expect(!s_emoji->groups[1].bulk_launch_locked && s_emoji->groups[1].bulk_close_locked,
        "bulk lock defaults match F03");
    const auto s_locks = SetGroupBulkLocks(*s_emoji, kGroup1, true, false);
    Expect(s_locks.has_value() && s_locks->groups[1].bulk_launch_locked && !s_locks->groups[1].bulk_close_locked,
        "toggle both bulk locks");
    Expect(!SetGroupBulkLocks(*s_emoji, "00000000000000000000000000000000", true, std::nullopt).has_value(),
        "unknown group bulk lock rejected");

    // Serialize -> Parse roundtrip (C10 / F01 / F03).
    const auto json = SerializeSettings(*s_locks);
    Expect(json.has_value(), "serialize settings");
    const auto reparsed = ParseSettings(*json);
    Expect(reparsed.has_value() && reparsed->groups.size() == 2 && reparsed->apps.size() == 2 &&
        reparsed->root_order == s_locks->root_order &&
        reparsed->groups[1].bulk_launch_locked && !reparsed->groups[1].bulk_close_locked &&
        reparsed->groups[1].icon == (GroupIcon{GroupIconMode::emoji, "", "", "", "\xF0\x9F\x9A\x80"}),
        "roundtrip parse matches including emoji icon and bulk locks");

    // Root-order monotonicity: empty Group 2 before Group 1 projects Group 2 first (C02/C04).
    constexpr std::array strip{
        ResolvedNativeItem{"unrelated"},
        ResolvedNativeItem{"Synthetic.A"},
        ResolvedNativeItem{"Synthetic.B", false},
    };
    const auto projected = BuildConfiguredProjection(*reparsed, strip, {});
    Expect(projected.has_value() && *projected == (Projection{
        NativeItemRef{0}, GroupMarker{kGroup2}, GroupMarker{kGroup1}}),
        "reordered empty group stays ahead of following group");
}

}  // namespace

int main() {
    try {
        TestMutationsAndRoundtrip();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
