#include "settings/settings_snapshot.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <set>

namespace taskbar_group {
namespace {

using Json = nlohmann::json;
constexpr std::size_t max_items = 256;
constexpr int max_group_depth = 32;

struct InvalidSettings {};

void Require(bool valid) {
    if (!valid) {
        throw InvalidSettings{};
    }
}

void CheckKeys(const Json& object, std::initializer_list<std::string_view> keys) {
    Require(object.is_object() && object.size() == keys.size());
    for (auto key : keys) {
        Require(object.contains(key));
    }
}

bool IsId(std::string_view id) {
    return id.size() == 32 && std::ranges::all_of(id, [](char c) {
        return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    });
}

bool IsName(std::string_view name) {
    return name.size() <= 128 &&
        std::ranges::none_of(name, [](unsigned char c) { return c < ' ' || c == 127; }) &&
        std::ranges::any_of(name, [](unsigned char c) { return c > ' '; });
}

bool IsAppIdentity(std::string_view key) {
    return !key.empty() && key.size() <= 128 &&
        std::ranges::all_of(key, [](char c) { return c >= '!' && c <= '~'; });
}

int GetInteger(const Json& node, int minimum, int maximum) {
    Require(node.is_number_integer());
    if (node.is_number_unsigned()) {
        Require(node.get<std::uint64_t>() <= static_cast<std::uint64_t>(maximum));
    }
    const auto value = node.get<std::int64_t>();
    Require(value >= minimum && value <= maximum);
    return static_cast<int>(value);
}

bool IsHexColor(std::string_view color) {
    return color.size() == 7 && color[0] == '#' &&
        std::ranges::all_of(color.substr(1), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        });
}

bool IsSafeImageBasename(std::string_view name) {
    return !name.empty() && name.size() <= 64 &&
        name.find("..") == std::string_view::npos &&
        name.front() != '.' &&
        std::ranges::all_of(name, [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                (c >= 'A' && c <= 'Z') || c == '.' || c == '_' || c == '-';
        });
}

bool IsSafeGlyphKey(std::string_view key) {
    return !key.empty() && key.size() <= 24 &&
        std::ranges::all_of(key, [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || c == '_' || c == '-';
        });
}

bool IsSafeEmoji(std::string_view emoji) {
    return !emoji.empty() && emoji.size() <= 32 &&
        std::ranges::none_of(emoji, [](unsigned char c) { return c < ' ' || c == 127; }) &&
        std::ranges::any_of(emoji, [](unsigned char c) { return c > ' '; });
}

GroupIcon ReadGroupIcon(const Json& node) {
    Require(node.is_object() && node.contains("mode"));
    for (auto it = node.begin(); it != node.end(); ++it) {
        Require(it.key() == "mode" || it.key() == "color" || it.key() == "glyph" ||
                it.key() == "emoji" || it.key() == "imageFile");
    }
    const auto mode_str = node.at("mode").get<std::string>();
    GroupIcon icon;
    if (mode_str == "composite") {
        icon.mode = GroupIconMode::composite;
        Require(!node.contains("color") || node.at("color").is_null());
        Require(!node.contains("glyph") || node.at("glyph").is_null());
        Require(!node.contains("emoji") || node.at("emoji").is_null());
        Require(!node.contains("imageFile") || node.at("imageFile").is_null());
    } else if (mode_str == "solid") {
        icon.mode = GroupIconMode::solid;
        Require(node.contains("color") && node.at("color").is_string());
        icon.color = node.at("color").get<std::string>();
        Require(IsHexColor(icon.color));
        Require(!node.contains("glyph") || node.at("glyph").is_null());
        Require(!node.contains("emoji") || node.at("emoji").is_null());
        Require(!node.contains("imageFile") || node.at("imageFile").is_null());
    } else if (mode_str == "glyph") {
        icon.mode = GroupIconMode::glyph;
        Require(node.contains("glyph") && node.at("glyph").is_string());
        Require(node.contains("color") && node.at("color").is_string());
        icon.glyph = node.at("glyph").get<std::string>();
        icon.color = node.at("color").get<std::string>();
        Require(IsSafeGlyphKey(icon.glyph) && IsHexColor(icon.color));
        Require(!node.contains("emoji") || node.at("emoji").is_null());
        Require(!node.contains("imageFile") || node.at("imageFile").is_null());
    } else if (mode_str == "emoji") {
        icon.mode = GroupIconMode::emoji;
        Require(node.contains("emoji") && node.at("emoji").is_string());
        icon.emoji = node.at("emoji").get<std::string>();
        Require(IsSafeEmoji(icon.emoji));
        Require(!node.contains("color") || node.at("color").is_null());
        Require(!node.contains("glyph") || node.at("glyph").is_null());
        Require(!node.contains("imageFile") || node.at("imageFile").is_null());
    } else if (mode_str == "image") {
        icon.mode = GroupIconMode::image;
        Require(node.contains("imageFile") && node.at("imageFile").is_string());
        icon.image_file = node.at("imageFile").get<std::string>();
        Require(IsSafeImageBasename(icon.image_file));
        Require(!node.contains("color") || node.at("color").is_null());
        Require(!node.contains("glyph") || node.at("glyph").is_null());
        Require(!node.contains("emoji") || node.at("emoji").is_null());
    } else {
        throw InvalidSettings{};
    }
    return icon;
}

InteractionSettings ReadInteraction(const Json& node) {
    CheckKeys(node, {"clickMode", "hoverOpenMs", "hoverCloseMs", "timedLockMs", "animationMs"});
    const auto mode = node.at("clickMode").get<std::string>();
    Require(mode == "timed" || mode == "toggle");
    return {
        mode == "timed" ? ClickMode::timed : ClickMode::toggle,
        Milliseconds{GetInteger(node.at("hoverOpenMs"), 0, 5000)},
        Milliseconds{GetInteger(node.at("hoverCloseMs"), 0, 5000)},
        Milliseconds{GetInteger(node.at("timedLockMs"), 0, 60000)},
        Milliseconds{GetInteger(node.at("animationMs"), 0, 2000)},
    };
}

std::vector<std::string> ReadIds(const Json& node) {
    Require(node.is_array() && node.size() <= max_items);
    return node.get<std::vector<std::string>>();
}

Json ReadJson(std::string_view utf8) {
    Require(utf8.size() <= max_settings_bytes && !utf8.starts_with("\xEF\xBB\xBF") &&
        utf8.find('\0') == std::string_view::npos);
    std::vector<std::set<std::string>> object_keys;
    return Json::parse(utf8, [&object_keys](int depth, Json::parse_event_t event, Json& value) {
        Require(depth < 12);
        switch (event) {
        case Json::parse_event_t::object_start:
            object_keys.emplace_back();
            break;
        case Json::parse_event_t::object_end:
            object_keys.pop_back();
            break;
        case Json::parse_event_t::key:
            Require(object_keys.back().insert(value.get<std::string>()).second);
            break;
        default:
            break;
        }
        return true;
    });
}

void ValidateTree(const SettingsSnapshot& snapshot) {
    std::set<std::string_view> ids;
    std::set<std::string_view> identities;
    std::map<std::string_view, const ConfiguredGroup*> groups;
    for (const auto& app : snapshot.apps) {
        Require(IsId(app.id) && ids.insert(app.id).second && IsName(app.name));
        Require(IsAppIdentity(app.app_user_model_id) && identities.insert(app.app_user_model_id).second);
    }
    for (const auto& group : snapshot.groups) {
        Require(IsId(group.id) && ids.insert(group.id).second && IsName(group.name));
        groups.emplace(group.id, &group);
    }

    std::set<std::string_view> placed;
    const auto visit = [&](auto&& self, const std::vector<std::string>& children, int depth) -> void {
        Require(depth <= max_group_depth && children.size() <= ids.size());
        for (const auto& id : children) {
            Require(ids.contains(id) && placed.insert(id).second);
            if (const auto group = groups.find(id); group != groups.end()) {
                Require(depth == 0 || snapshot.nested_groups);
                if (!group->second->children.empty()) {
                    self(self, group->second->children, depth + 1);
                }
            }
        }
    };
    visit(visit, snapshot.root_order, 0);
    Require(placed.size() == ids.size());
}

}  // namespace

InteractionSettings SettingsSnapshot::InteractionFor(const ConfiguredGroup& group) const {
    return group_overrides ? group.interaction_override.value_or(interaction) : interaction;
}

std::optional<SettingsSnapshot> ParseSettings(std::string_view utf8) {
    try {
        const auto json = ReadJson(utf8);
        CheckKeys(json, {"schemaVersion", "revision", "enabled", "interaction", "labs", "apps", "groups", "rootOrder"});
        GetInteger(json.at("schemaVersion"), 1, 1);
        const auto& labs = json.at("labs");
        CheckKeys(labs, {"nestedGroups", "groupOverrides"});
        const auto& apps = json.at("apps");
        const auto& groups = json.at("groups");
        Require(apps.is_array() && groups.is_array() && apps.size() + groups.size() <= max_items);

        SettingsSnapshot snapshot{
            .revision = json.at("revision").get<std::string>(),
            .enabled = json.at("enabled").get<bool>(),
            .interaction = ReadInteraction(json.at("interaction")),
            .nested_groups = labs.at("nestedGroups").get<bool>(),
            .group_overrides = labs.at("groupOverrides").get<bool>(),
            .apps = {},
            .groups = {},
            .root_order = ReadIds(json.at("rootOrder")),
        };
        Require(IsId(snapshot.revision));
        for (const auto& app : apps) {
            CheckKeys(app, {"id", "name", "appUserModelId"});
            snapshot.apps.push_back({
                app.at("id").get<std::string>(),
                app.at("name").get<std::string>(),
                app.at("appUserModelId").get<std::string>(),
            });
        }
        for (const auto& group : groups) {
            Require(group.is_object());
            const bool has_icon = group.contains("icon");
            Require(group.size() == (has_icon ? 7u : 6u));
            for (auto key : {"id", "name", "children", "bulkLaunchLocked", "bulkCloseLocked", "interactionOverride"}) {
                Require(group.contains(key));
            }
            const auto& interaction = group.at("interactionOverride");
            GroupIcon icon{};
            if (has_icon && !group.at("icon").is_null()) {
                icon = ReadGroupIcon(group.at("icon"));
            }
            snapshot.groups.push_back({
                group.at("id").get<std::string>(),
                group.at("name").get<std::string>(),
                ReadIds(group.at("children")),
                group.at("bulkLaunchLocked").get<bool>(),
                group.at("bulkCloseLocked").get<bool>(),
                interaction.is_null() ? std::nullopt : std::optional{ReadInteraction(interaction)},
                std::move(icon),
            });
        }
        ValidateTree(snapshot);
        return snapshot;
    } catch (const InvalidSettings&) {
        return std::nullopt;
    } catch (const Json::exception&) {
        return std::nullopt;
    }
}

}  // namespace taskbar_group
