#include "runtime/recovery_guard.h"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {

using namespace taskbar_group;

constexpr std::uint64_t kSecondTicks = 10'000'000ULL;
constexpr std::uint64_t kBaseTime = 134000000000000000ULL;

void Expect(bool condition, std::string_view name) {
    if (!condition) {
        throw std::runtime_error(std::string(name));
    }
}

void TestCleanAndLegacyStartup() {
    const auto legacy = EvaluateRecoveryStartup(
        {"0", "", "", "", ""}, {1000, kBaseTime}, kBaseTime + 10 * kSecondTicks, false);
    Expect(legacy.kind == RecoveryDecisionKind::allow_clean && legacy.Allowed(),
        "legacy clean renderPending=0 allows startup");
    Expect(legacy.next_armed_record == RecoveryRecord{
        RecoveryMarkerState::unconfirmed, 1000, kBaseTime, 0, 0},
        "clean startup arms unconfirmed state for current Explorer");

    const auto explicit_clean = EvaluateRecoveryStartup(
        {"0", "0", "0", "0", "0"}, {1000, kBaseTime}, kBaseTime + 10 * kSecondTicks, false);
    Expect(explicit_clean.kind == RecoveryDecisionKind::allow_clean,
        "explicit clean zeros allow startup");
}

void TestMalformedAndUnconfirmedRejections() {
    const ProcessIdentity explorer{2000, kBaseTime + 20 * kSecondTicks};
    const auto now = kBaseTime + 30 * kSecondTicks;

    Expect(EvaluateRecoveryStartup({"", "", "", "", ""}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_invalid_record, "missing marker fails closed");
    Expect(EvaluateRecoveryStartup({"0junk", "", "", "", ""}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_invalid_record, "trailing garbage on 0 fails closed");
    Expect(EvaluateRecoveryStartup({"0", "1000", "0", "0", "0"}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_invalid_record, "non-zero owner on clean marker fails closed");
    Expect(EvaluateRecoveryStartup({"3", "1000", "1", "0", "0"}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_invalid_record, "unknown state value fails closed");
    Expect(EvaluateRecoveryStartup({"1", "", "", "", ""}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_unconfirmed_failure, "legacy pending marker fails closed");
    Expect(EvaluateRecoveryStartup({"1", "1000", "134000000000000000", "0", "0"}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_unconfirmed_failure, "unconfirmed crash before stability fails closed");
    Expect(EvaluateRecoveryStartup({"2", "", "", "", ""}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_invalid_record, "confirmed healthy without owner fails closed");
    Expect(EvaluateRecoveryStartup({"2", "1000", "134000000000000000", "0", "99"}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_invalid_record, "inconsistent lastRecoveryUtc with zero count fails closed");
    Expect(EvaluateRecoveryStartup({"2", "1000", "134000000000000000", "1", "0"}, explorer, now, false).kind ==
        RecoveryDecisionKind::reject_invalid_record, "missing lastRecoveryUtc with nonzero count fails closed");
}

void TestActiveRestartAndCrashLoopBudget() {
    const std::string start1 = std::to_string(kBaseTime);
    const std::uint64_t t_restart1 = kBaseTime + 30 * kSecondTicks;
    const ProcessIdentity explorer2{2000, t_restart1};

    // Same or older Explorer cannot recover.
    Expect(EvaluateRecoveryStartup({"2", "1000", start1, "0", "0"}, {1000, kBaseTime}, t_restart1, false).kind ==
        RecoveryDecisionKind::reject_same_or_older_owner, "same Explorer start time rejected");
    // Previous Explorer still alive cannot recover.
    Expect(EvaluateRecoveryStartup({"2", "1000", start1, "0", "0"}, explorer2, t_restart1 + kSecondTicks, true).kind ==
        RecoveryDecisionKind::reject_previous_owner_alive, "still-running previous Explorer rejected");

    // Legitimate active Explorer restart (N11): allowed once.
    const auto rec1 = EvaluateRecoveryStartup(
        {"2", "1000", start1, "0", "0"}, explorer2, t_restart1 + 2 * kSecondTicks, false);
    Expect(rec1.kind == RecoveryDecisionKind::allow_auto_recovery && rec1.Allowed(),
        "confirmed healthy previous Explorer allows first automatic recovery");
    Expect(rec1.next_armed_record == RecoveryRecord{
        RecoveryMarkerState::unconfirmed, 2000, t_restart1, 1, t_restart1 + 2 * kSecondTicks},
        "automatic recovery transitions back to unconfirmed and increments budget");

    // If Explorer 2 crashes BEFORE confirming healthy -> fail closed!
    const std::string start2 = std::to_string(t_restart1);
    const std::string rec_ts1 = std::to_string(t_restart1 + 2 * kSecondTicks);
    const ProcessIdentity explorer3{3000, t_restart1 + 5 * kSecondTicks};
    Expect(EvaluateRecoveryStartup({"1", "2000", start2, "1", rec_ts1}, explorer3, t_restart1 + 6 * kSecondTicks, false).kind ==
        RecoveryDecisionKind::reject_unconfirmed_failure,
        "crash during auto-recovery before stability fails closed");

    // Even if Explorer 2 DOES confirm healthy, a 2nd restart within 60s fails closed (crash loop!).
    const auto confirmed2 = ConfirmHealthyRecord(*rec1.next_armed_record);
    Expect(confirmed2.state == RecoveryMarkerState::confirmed_healthy && confirmed2.auto_recoveries == 1,
        "confirm healthy preserves recovery budget");
    Expect(EvaluateRecoveryStartup({"2", "2000", start2, "1", rec_ts1}, explorer3, t_restart1 + 15 * kSecondTicks, false).kind ==
        RecoveryDecisionKind::reject_recovery_budget_exhausted,
        "second restart within 60s cooldown window fails closed");

    // Clock moving backwards during cooldown also fails closed.
    Expect(EvaluateRecoveryStartup({"2", "2000", start2, "1", rec_ts1}, explorer3, t_restart1 + kSecondTicks, false).kind ==
        RecoveryDecisionKind::reject_recovery_budget_exhausted,
        "backward clock during cooldown fails closed");

    // After the 60s window expires cleanly, another isolated restart is allowed again.
    const std::uint64_t t_later = t_restart1 + 70 * kSecondTicks;
    const ProcessIdentity explorer4{4000, t_later};
    const auto rec2 = EvaluateRecoveryStartup(
        {"2", "2000", start2, "1", rec_ts1}, explorer4, t_later + kSecondTicks, false);
    Expect(rec2.kind == RecoveryDecisionKind::allow_auto_recovery && rec2.next_armed_record->auto_recoveries == 1,
        "isolated restart after cooldown window resets budget to 1");
}

}  // namespace

int main() {
    try {
        TestCleanAndLegacyStartup();
        TestMalformedAndUnconfirmedRejections();
        TestActiveRestartAndCrashLoopBudget();
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
