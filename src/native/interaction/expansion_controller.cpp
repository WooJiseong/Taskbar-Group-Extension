#include "interaction/expansion_controller.h"

#include <algorithm>

namespace taskbar_group {

ExpansionController::ExpansionController(std::span<const GroupInteractionSettings> groups) {
    for (const auto& group : groups) {
        entries_.try_emplace(group.group_id, Entry{.interaction = group.interaction, .deadline = {}});
    }
}

void ExpansionController::SetPointer(std::optional<std::string_view> target, Clock::time_point now) {
    auto it = target ? entries_.find(*target) : entries_.end();
    auto* next = it != entries_.end() ? &it->second : nullptr;
    if (pointer_ && next != pointer_) {
        pointer_->suppress_hover = false;
        pointer_->deadline.reset();
    }
    pointer_ = next;
    Advance(now);
}

void ExpansionController::SetProtected(
    std::string_view group, bool protected_region, Clock::time_point now) {
    if (const auto it = entries_.find(group); it != entries_.end()) {
        it->second.protected_region = protected_region;
        Advance(now);
    }
}

void ExpansionController::Click(std::string_view group, Clock::time_point now) {
    const auto it = entries_.find(group);
    if (it == entries_.end()) {
        return;
    }
    auto& entry = it->second;
    if (entry.state == ExpansionState::locked && entry.interaction.click_mode == ClickMode::toggle) {
        entry.state = ExpansionState::collapsed;
        entry.suppress_hover = &entry == pointer_;
    } else {
        entry.state = ExpansionState::locked;
    }
    entry.deadline.reset();
    Advance(now);
}

void ExpansionController::Collapse(std::string_view group) {
    if (const auto it = entries_.find(group); it != entries_.end()) {
        it->second.state = ExpansionState::collapsed;
        it->second.protected_region = false;
        it->second.suppress_hover = true;
        it->second.deadline.reset();
    }
}

void ExpansionController::Advance(Clock::time_point now) {
    for (auto& [id, entry] : entries_) {
        if (entry.state == ExpansionState::collapsed) {
            if (&entry != pointer_ || entry.suppress_hover || entry.protected_region) {
                entry.deadline.reset();
            } else if (!entry.deadline) {
                entry.deadline = now + entry.interaction.hover_open;
            }
            continue;
        }

        if (&entry == pointer_ || entry.protected_region ||
            (entry.state == ExpansionState::locked && entry.interaction.click_mode == ClickMode::toggle)) {
            entry.deadline.reset();
            continue;
        }

        if (!entry.deadline) {
            const auto delay = entry.state == ExpansionState::locked
                ? entry.interaction.timed_lock : entry.interaction.hover_close;
            entry.deadline = now + delay;
        }
        if (*entry.deadline <= now) {
            entry.state = ExpansionState::collapsed;
            entry.deadline.reset();
        }
    }

    if (!pointer_ || pointer_->state != ExpansionState::collapsed ||
        !pointer_->deadline || *pointer_->deadline > now || HasProtectedHover()) {
        return;
    }
    for (auto& [id, entry] : entries_) {
        if (entry.state == ExpansionState::hover) {
            entry.state = ExpansionState::collapsed;
            entry.deadline.reset();
        }
    }
    pointer_->state = ExpansionState::hover;
    pointer_->deadline.reset();
}

ExpansionState ExpansionController::State(std::string_view group) const {
    const auto found = entries_.find(group);
    return found == entries_.end() ? ExpansionState::collapsed : found->second.state;
}

std::optional<Clock::time_point> ExpansionController::NextDeadline() const {
    const bool hover_blocked = HasProtectedHover();
    std::optional<Clock::time_point> next;
    for (const auto& [id, entry] : entries_) {
        if (entry.deadline && !(hover_blocked && entry.state == ExpansionState::collapsed) &&
            (!next || *entry.deadline < *next)) {
            next = entry.deadline;
        }
    }
    return next;
}

bool ExpansionController::HasProtectedHover() const {
    return std::ranges::any_of(entries_, [](const auto& item) {
        return item.second.state == ExpansionState::hover && item.second.protected_region;
    });
}

}  // namespace taskbar_group
