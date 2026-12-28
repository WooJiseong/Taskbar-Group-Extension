#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace taskbar_group {

enum class RecoveryMarkerState : int {
    clean = 0,
    unconfirmed = 1,
    confirmed_healthy = 2,
};

struct RecoveryRecord {
    RecoveryMarkerState state{RecoveryMarkerState::clean};
    std::uint32_t owner_pid{};
    std::uint64_t owner_start_utc{};
    std::uint32_t auto_recoveries{};
    std::uint64_t last_recovery_utc{};
    bool operator==(const RecoveryRecord&) const = default;
};

struct RawRecoveryFields {
    std::string_view render_pending;
    std::string_view owner_pid;
    std::string_view owner_start_utc;
    std::string_view auto_recoveries;
    std::string_view last_recovery_utc;
};

struct RecoveryPolicy {
    // 100-nanosecond ticks (Windows FILETIME units). Default: 60 seconds.
    std::uint64_t recovery_window_ticks{60ULL * 10'000'000ULL};
    std::uint32_t max_auto_recoveries_in_window{1};
};

struct ProcessIdentity {
    std::uint32_t pid{};
    std::uint64_t start_utc{};
};

enum class RecoveryDecisionKind {
    allow_clean,
    allow_auto_recovery,
    reject_invalid_record,
    reject_unconfirmed_failure,
    reject_same_or_older_owner,
    reject_previous_owner_alive,
    reject_recovery_budget_exhausted,
};

struct RecoveryDecision {
    RecoveryDecisionKind kind{RecoveryDecisionKind::reject_invalid_record};
    std::optional<RecoveryRecord> next_armed_record;

    [[nodiscard]] bool Allowed() const noexcept {
        return kind == RecoveryDecisionKind::allow_clean ||
            kind == RecoveryDecisionKind::allow_auto_recovery;
    }
};

// Strict exact-string parser. Rejects partial integers, leading/trailing spaces,
// negative numbers, overflow, and missing required fields for active records.
[[nodiscard]] std::optional<RecoveryRecord> ParseRecoveryRecord(const RawRecoveryFields& raw);

// Evaluates whether a newly initializing shell Explorer may arm mutating hooks.
// Does not mutate external storage; callers must persist next_armed_record
// before installing/activating mutating taskbar hooks.
[[nodiscard]] RecoveryDecision EvaluateRecoveryStartup(
    const RawRecoveryFields& raw,
    ProcessIdentity current_explorer,
    std::uint64_t now_utc,
    bool previous_owner_still_alive,
    const RecoveryPolicy& policy = {});

// Builds the confirmed-healthy record for the currently running Explorer after
// layout attachment and the stability window succeed.
[[nodiscard]] RecoveryRecord ConfirmHealthyRecord(const RecoveryRecord& armed);

// Builds the clean record written only after confirmed restoration and unload.
[[nodiscard]] RecoveryRecord CleanRecoveryRecord();

}  // namespace taskbar_group
