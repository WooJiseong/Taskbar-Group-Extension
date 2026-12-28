#include "runtime/recovery_guard.h"

#include <limits>

namespace taskbar_group {
namespace {

template <class Unsigned>
std::optional<Unsigned> ParseStrictUnsigned(std::string_view text) {
    if (text.empty()) {
        return std::nullopt;
    }
    Unsigned value = 0;
    constexpr Unsigned max_value = std::numeric_limits<Unsigned>::max();
    for (char ch : text) {
        if (ch < '0' || ch > '9') {
            return std::nullopt;
        }
        const auto digit = static_cast<Unsigned>(ch - '0');
        if (value > (max_value - digit) / 10) {
            return std::nullopt;
        }
        value = static_cast<Unsigned>(value * 10 + digit);
    }
    return value;
}

bool IsEmptyOrZero(std::string_view text) {
    return text.empty() || text == "0";
}

}  // namespace

std::optional<RecoveryRecord> ParseRecoveryRecord(const RawRecoveryFields& raw) {
    if (raw.render_pending == "0") {
        if (!IsEmptyOrZero(raw.owner_pid) || !IsEmptyOrZero(raw.owner_start_utc) ||
            !IsEmptyOrZero(raw.auto_recoveries) || !IsEmptyOrZero(raw.last_recovery_utc)) {
            return std::nullopt;
        }
        return CleanRecoveryRecord();
    }

    if (raw.render_pending == "1") {
        RecoveryRecord record;
        record.state = RecoveryMarkerState::unconfirmed;
        if (!raw.owner_pid.empty()) {
            const auto parsed = ParseStrictUnsigned<std::uint32_t>(raw.owner_pid);
            if (!parsed) {
                return std::nullopt;
            }
            record.owner_pid = *parsed;
        }
        if (!raw.owner_start_utc.empty()) {
            const auto parsed = ParseStrictUnsigned<std::uint64_t>(raw.owner_start_utc);
            if (!parsed) {
                return std::nullopt;
            }
            record.owner_start_utc = *parsed;
        }
        if (!raw.auto_recoveries.empty()) {
            const auto parsed = ParseStrictUnsigned<std::uint32_t>(raw.auto_recoveries);
            if (!parsed) {
                return std::nullopt;
            }
            record.auto_recoveries = *parsed;
        }
        if (!raw.last_recovery_utc.empty()) {
            const auto parsed = ParseStrictUnsigned<std::uint64_t>(raw.last_recovery_utc);
            if (!parsed) {
                return std::nullopt;
            }
            record.last_recovery_utc = *parsed;
        }
        return record;
    }

    if (raw.render_pending == "2") {
        const auto pid = ParseStrictUnsigned<std::uint32_t>(raw.owner_pid);
        const auto start_utc = ParseStrictUnsigned<std::uint64_t>(raw.owner_start_utc);
        const auto auto_recoveries = ParseStrictUnsigned<std::uint32_t>(raw.auto_recoveries);
        const auto last_recovery_utc = ParseStrictUnsigned<std::uint64_t>(raw.last_recovery_utc);
        if (!pid || !start_utc || !auto_recoveries || !last_recovery_utc ||
            *pid == 0 || *start_utc == 0) {
            return std::nullopt;
        }
        if ((*auto_recoveries == 0 && *last_recovery_utc != 0) ||
            (*auto_recoveries > 0 && *last_recovery_utc == 0)) {
            return std::nullopt;
        }
        return RecoveryRecord{
            .state = RecoveryMarkerState::confirmed_healthy,
            .owner_pid = *pid,
            .owner_start_utc = *start_utc,
            .auto_recoveries = *auto_recoveries,
            .last_recovery_utc = *last_recovery_utc,
        };
    }

    return std::nullopt;
}

RecoveryDecision EvaluateRecoveryStartup(
    const RawRecoveryFields& raw,
    ProcessIdentity current_explorer,
    std::uint64_t now_utc,
    bool previous_owner_still_alive,
    const RecoveryPolicy& policy) {
    if (current_explorer.pid == 0 || current_explorer.start_utc == 0 || now_utc == 0) {
        return {RecoveryDecisionKind::reject_invalid_record, std::nullopt};
    }
    const auto parsed = ParseRecoveryRecord(raw);
    if (!parsed) {
        return {RecoveryDecisionKind::reject_invalid_record, std::nullopt};
    }
    if (parsed->state == RecoveryMarkerState::clean) {
        return {
            RecoveryDecisionKind::allow_clean,
            RecoveryRecord{
                .state = RecoveryMarkerState::unconfirmed,
                .owner_pid = current_explorer.pid,
                .owner_start_utc = current_explorer.start_utc,
                .auto_recoveries = 0,
                .last_recovery_utc = 0,
            },
        };
    }
    if (parsed->state == RecoveryMarkerState::unconfirmed) {
        return {RecoveryDecisionKind::reject_unconfirmed_failure, std::nullopt};
    }

    // Confirmed healthy previous Explorer: allow bounded automatic recovery
    // only after verifying the previous Explorer is gone and strictly older.
    if (current_explorer.start_utc <= parsed->owner_start_utc) {
        return {RecoveryDecisionKind::reject_same_or_older_owner, std::nullopt};
    }
    if (previous_owner_still_alive) {
        return {RecoveryDecisionKind::reject_previous_owner_alive, std::nullopt};
    }

    bool within_window = false;
    if (parsed->auto_recoveries > 0) {
        within_window = now_utc < parsed->last_recovery_utc ||
            (now_utc - parsed->last_recovery_utc) < policy.recovery_window_ticks;
    }
    if (within_window && parsed->auto_recoveries >= policy.max_auto_recoveries_in_window) {
        return {RecoveryDecisionKind::reject_recovery_budget_exhausted, std::nullopt};
    }
    if (policy.max_auto_recoveries_in_window == 0) {
        return {RecoveryDecisionKind::reject_recovery_budget_exhausted, std::nullopt};
    }

    const std::uint32_t next_recoveries = within_window ? (parsed->auto_recoveries + 1) : 1;
    return {
        RecoveryDecisionKind::allow_auto_recovery,
        RecoveryRecord{
            .state = RecoveryMarkerState::unconfirmed,
            .owner_pid = current_explorer.pid,
            .owner_start_utc = current_explorer.start_utc,
            .auto_recoveries = next_recoveries,
            .last_recovery_utc = now_utc,
        },
    };
}

RecoveryRecord ConfirmHealthyRecord(const RecoveryRecord& armed) {
    RecoveryRecord confirmed = armed;
    confirmed.state = RecoveryMarkerState::confirmed_healthy;
    return confirmed;
}

RecoveryRecord CleanRecoveryRecord() {
    return RecoveryRecord{
        .state = RecoveryMarkerState::clean,
        .owner_pid = 0,
        .owner_start_utc = 0,
        .auto_recoveries = 0,
        .last_recovery_utc = 0,
    };
}

}  // namespace taskbar_group
