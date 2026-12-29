#pragma once

#include "settings/settings_snapshot.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace taskbar_group {

// Serializes a validated SettingsSnapshot to schemaVersion 1 UTF-8 JSON.
// Returns std::nullopt if the snapshot fails validation or exceeds max_settings_bytes.
[[nodiscard]] std::optional<std::string> SerializeSettings(const SettingsSnapshot& snapshot);

// Returns the parent group ID of item_id (std::nullopt inside the outer optional
// means taskbar root). Outer std::nullopt means item_id does not exist.
[[nodiscard]] std::optional<std::optional<std::string>> FindParent(
    const SettingsSnapshot& snapshot, std::string_view item_id);

// Pure transactional mutations matching src/shared/TaskbarGroup.Settings/GroupEditing.cs.
// Any violation (duplicate app, cycle, nested group with labs off, bad index/name/ID)
// returns std::nullopt and leaves the caller's snapshot unchanged.
[[nodiscard]] std::optional<SettingsSnapshot> AddApp(
    const SettingsSnapshot& snapshot, std::string id, std::string_view name, std::string_view app_user_model_id);

[[nodiscard]] std::optional<SettingsSnapshot> AddGroup(
    const SettingsSnapshot& snapshot, std::string id, std::string_view name);

[[nodiscard]] std::optional<SettingsSnapshot> RenameGroup(
    const SettingsSnapshot& snapshot, std::string_view group_id, std::string_view new_name);

[[nodiscard]] std::optional<SettingsSnapshot> SetGroupIcon(
    const SettingsSnapshot& snapshot, std::string_view group_id, GroupIcon icon);

[[nodiscard]] std::optional<SettingsSnapshot> SetGroupBulkLocks(
    const SettingsSnapshot& snapshot, std::string_view group_id,
    std::optional<bool> bulk_launch_locked, std::optional<bool> bulk_close_locked);

// Index is relative to the destination list after detaching item_id from its source.
[[nodiscard]] std::optional<SettingsSnapshot> MoveItem(
    const SettingsSnapshot& snapshot, std::string_view item_id,
    std::optional<std::string_view> destination_group_id, std::size_t destination_index);

// Creates a new group positioned at anchor_app_id's slot (in root or parent)
// containing [anchor_app_id, dragged_app_id] in a single transaction.
[[nodiscard]] std::optional<SettingsSnapshot> CreateGroupFromApps(
    const SettingsSnapshot& snapshot, std::string group_id, std::string_view group_name,
    std::string_view anchor_app_id, std::string_view dragged_app_id);

[[nodiscard]] std::optional<SettingsSnapshot> Ungroup(
    const SettingsSnapshot& snapshot, std::string_view group_id);

[[nodiscard]] std::optional<SettingsSnapshot> RemoveApp(
    const SettingsSnapshot& snapshot, std::string_view app_id);

#ifdef _WIN32
// Generates a lowercase 32-hex identifier using CoCreateGuid.
[[nodiscard]] std::optional<std::string> GenerateSettingsId();

// Atomically persists updated settings to %LOCALAPPDATA%\TaskbarGroupExtension\settings\settings.json
// using write.lock and revision-checked optimistic concurrency, preserving the prior file
// as recovery\last-known-good.json. Call off the Explorer UI thread.
[[nodiscard]] std::optional<SettingsSnapshot> WriteCurrentUserSettings(
    const SettingsSnapshot& updated, std::string_view expected_revision);
#endif

}  // namespace taskbar_group
