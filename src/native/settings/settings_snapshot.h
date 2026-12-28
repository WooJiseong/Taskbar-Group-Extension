#pragma once

#include "interaction/expansion_controller.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace taskbar_group {

inline constexpr std::size_t max_settings_bytes = 256 * 1024;

struct ConfiguredApp {
    std::string id;
    std::string name;
    std::string app_user_model_id;
};

enum class GroupIconMode {
    composite,
    solid,
    glyph,
    emoji,
    image,
};

struct GroupIcon {
    GroupIconMode mode{GroupIconMode::composite};
    std::string color;       // #RRGGBB when mode == solid or glyph
    std::string image_file;  // basename under %LOCALAPPDATA%\TaskbarGroupExtension\icons\ when mode == image
    std::string glyph;       // preset Fluent glyph key when mode == glyph (e.g. "work", "code", "folder")
    std::string emoji;       // UTF-8 Windows emoji sequence when mode == emoji (<= 32 bytes)
    bool operator==(const GroupIcon&) const = default;
};

struct ConfiguredGroup {
    std::string id;
    std::string name;
    std::vector<std::string> children;
    bool bulk_launch_locked;
    bool bulk_close_locked;
    std::optional<InteractionSettings> interaction_override;
    GroupIcon icon{};
};

struct SettingsSnapshot {
    std::string revision;
    bool enabled;
    InteractionSettings interaction;
    bool nested_groups;
    bool group_overrides;
    std::vector<ConfiguredApp> apps;
    std::vector<ConfiguredGroup> groups;
    std::vector<std::string> root_order;

    [[nodiscard]] InteractionSettings InteractionFor(const ConfiguredGroup& group) const;
};

// Call off the Explorer UI thread. No result means keep or revert to Native-only;
// do not replace an invalid document with an automatic backup.
[[nodiscard]] std::optional<SettingsSnapshot> ParseSettings(std::string_view utf8);

#ifdef _WIN32
// Resolves only the current user's LocalAppData settings file; read-only.
[[nodiscard]] std::optional<SettingsSnapshot> ReadCurrentUserSettings();
#endif

}  // namespace taskbar_group
