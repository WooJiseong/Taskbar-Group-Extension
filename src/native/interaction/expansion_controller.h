#pragma once

#include <chrono>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace taskbar_group {

using Clock = std::chrono::steady_clock;
using Milliseconds = std::chrono::milliseconds;

enum class ClickMode { timed, toggle };
enum class ExpansionState { collapsed, hover, locked };

struct InteractionSettings {
    ClickMode click_mode{ClickMode::timed};
    Milliseconds hover_open{200};
    Milliseconds hover_close{350};
    Milliseconds timed_lock{5000};
    Milliseconds animation{150};
};

struct GroupInteractionSettings {
    std::string group_id;
    InteractionSettings interaction;
};

// One instance per monitor. Driven by input and the next one-shot deadline
// on the owning UI thread. The caller combines preview/menu/drag protection.
class ExpansionController {
public:
    explicit ExpansionController(std::span<const GroupInteractionSettings> groups);
    ExpansionController(const ExpansionController&) = delete;
    ExpansionController& operator=(const ExpansionController&) = delete;

    void SetPointer(std::optional<std::string_view> target, Clock::time_point now);
    void SetProtected(std::string_view group, bool protected_region, Clock::time_point now);
    void Click(std::string_view group, Clock::time_point now);
    void Collapse(std::string_view group);
    void Advance(Clock::time_point now);

    [[nodiscard]] ExpansionState State(std::string_view group) const;
    [[nodiscard]] std::optional<Clock::time_point> NextDeadline() const;

private:
    struct Entry {
        InteractionSettings interaction;
        ExpansionState state{ExpansionState::collapsed};
        bool protected_region{};
        bool suppress_hover{};
        std::optional<Clock::time_point> deadline;
    };

    [[nodiscard]] bool HasProtectedHover() const;

    std::map<std::string, Entry, std::less<>> entries_;
    Entry* pointer_{};
};

}  // namespace taskbar_group
