#include "CompetitionActionFacade.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace RM {
namespace {

using Time = CompetitionActionFacade::Microseconds;

bool ready(std::optional<Time> previous, Time now, Time interval) {
    return !previous || (now >= *previous &&
        static_cast<std::uint64_t>(now) - static_cast<std::uint64_t>(*previous) >=
            static_cast<std::uint64_t>(interval));
}

bool take(std::optional<Time> &previous, Time now, Time interval) {
    if (!ready(previous, now, interval))
        return false;
    previous = now;
    return true;
}

std::int32_t addDelta(std::int32_t a, std::int32_t b) {
    return static_cast<std::int32_t>(std::clamp<std::int64_t>(
        static_cast<std::int64_t>(a) + b, std::numeric_limits<std::int32_t>::min(),
        std::numeric_limits<std::int32_t>::max()));
}

bool neutral(const KeyboardMouseInput &input) {
    return input.mouseX == 0 && input.mouseY == 0 && input.mouseZ == 0 &&
           !input.left && !input.right && !input.middle && input.keyboard == 0;
}

bool releases(const KeyboardMouseInput &previous, const KeyboardMouseInput &input) {
    return (previous.keyboard & ~input.keyboard) != 0 ||
           (previous.left && !input.left) || (previous.right && !input.right) ||
           (previous.middle && !input.middle);
}

} // namespace

const RoleProfile *CompetitionActionFacade::activeRole() const {
    if (!m_context.connected || !m_context.focused || m_context.stage != GameStage::BATTLE)
        return nullptr;
    return rulesetProfile(m_context.ruleset).role(m_context.role);
}

bool CompetitionActionFacade::manualControl() const {
    const auto *role = activeRole();
    return role && role->manualControl;
}

std::optional<KeyboardMouseInput> CompetitionActionFacade::setContext(CompetitionActionContext context) {
    const bool wasManual = manualControl();
    const bool release = context.ruleset != m_context.ruleset || context.role != m_context.role ||
                         (m_context.focused && !context.focused) ||
                         (m_context.connected && !context.connected);
    m_context = context;
    if (release || (wasManual && !manualControl()))
        return releaseInput();
    return std::nullopt;
}

KeyboardMouseInput CompetitionActionFacade::releaseInput() {
    m_pending.reset();
    m_keyboardAt.reset();
    m_customAt.reset();
    m_mapAt.reset();
    m_commandAt.reset();
    m_lastKeyboard = {};
    return {};
}

std::optional<KeyboardMouseInput> CompetitionActionFacade::submitKeyboard(
    KeyboardMouseInput input, Microseconds nowUs) {
    input.keyboard &= 0xFFFFu;
    if (neutral(input)) {
        m_pending.reset();
        m_lastKeyboard = {};
        m_keyboardAt = std::max(m_keyboardAt.value_or(nowUs), nowUs);
        return input;
    }
    if (!manualControl())
        return std::nullopt;

    if (m_pending) {
        input.mouseX = addDelta(m_pending->mouseX, input.mouseX);
        input.mouseY = addDelta(m_pending->mouseY, input.mouseY);
        input.mouseZ = addDelta(m_pending->mouseZ, input.mouseZ);
    }
    m_pending = input;
    if (releases(m_lastKeyboard, input))
        return sendPendingKeyboard(nowUs);
    return flushKeyboard(nowUs);
}

CompetitionActionFacade::Microseconds CompetitionActionFacade::keyboardDelayUs(Microseconds nowUs) const {
    if (!m_keyboardAt || ready(m_keyboardAt, nowUs, InputIntervalUs))
        return 0;
    if (nowUs <= *m_keyboardAt)
        return InputIntervalUs;
    return InputIntervalUs - (nowUs - *m_keyboardAt);
}

std::optional<KeyboardMouseInput> CompetitionActionFacade::flushKeyboard(Microseconds nowUs) {
    if (!m_pending || !manualControl() || !ready(m_keyboardAt, nowUs, InputIntervalUs))
        return std::nullopt;
    return sendPendingKeyboard(nowUs);
}

std::optional<KeyboardMouseInput> CompetitionActionFacade::sendPendingKeyboard(Microseconds nowUs) {
    m_lastKeyboard = *m_pending;
    m_keyboardAt = std::max(m_keyboardAt.value_or(nowUs), nowUs);
    return std::exchange(m_pending, std::nullopt);
}

bool CompetitionActionFacade::allowCustomControl(std::string_view data, Microseconds nowUs) {
    return manualControl() && data.size() <= 60 && take(m_customAt, nowUs, InputIntervalUs);
}

bool CompetitionActionFacade::allowMapClick(const MapClick &command,
                                            MapClickOperator source, Microseconds nowUs) {
    const Time interval = source == MapClickOperator::Gimbal ? 500000 : 3000000;
    return manualControl() && m_context.ruleset != RulesetId::Rmul2027_1v1 &&
           isValidMapClickCmd(command) && take(m_mapAt, nowUs, interval);
}

bool CompetitionActionFacade::allowCommonCommand(std::uint32_t type, Microseconds nowUs) {
    const auto *role = activeRole();
    if (!role || !role->manualControl)
        return false;
    const auto &profile = rulesetProfile(m_context.ruleset);
    bool allowed = false;
    switch (type) {
    case 1: allowed = profile.ammo17mm && (profile.id == RulesetId::Rmuc2026 || role->role == LogicalRole::Infantry); break;
    case 2: allowed = profile.ammo42mm && role->role == LogicalRole::Heavy; break;
    case 3:
    case 4: allowed = profile.features.respawn; break;
    case 5:
    case 6: allowed = profile.features.remoteExchange; break;
    }
    return allowed && take(m_commandAt, nowUs, 100000);
}

bool CompetitionActionFacade::allowPerformanceSelection(
    const PerformanceSelection &selection, Microseconds nowUs) {
    if (m_context.ruleset != RulesetId::Rmuc2026) {
        return m_context.ruleset == RulesetId::Rmul2027_3v3 && m_context.connected &&
               m_context.focused && m_context.stage == GameStage::PREPARATION &&
               m_context.role == LogicalRole::Infantry && !selection.sentry_control &&
               (selection.shooter || selection.chassis) &&
               (!selection.shooter || (*selection.shooter >= 1 && *selection.shooter <= 2)) &&
               (!selection.chassis || (*selection.chassis >= 1 && *selection.chassis <= 2)) &&
               take(m_commandAt, nowUs, 100000);
    }
    const auto *role = activeRole();
    if (!role || (!selection.shooter && !selection.chassis && !selection.sentry_control))
        return false;
    if (role->role == LogicalRole::Sentry) {
        if (selection.shooter || selection.chassis || !selection.sentry_control ||
            *selection.sentry_control > (role->manualControl ? 1u : 0u))
            return false;
    } else if ((role->role != LogicalRole::Heavy && role->role != LogicalRole::Infantry) ||
               selection.sentry_control) {
        return false;
    }
    return take(m_commandAt, nowUs, 100000);
}

bool CompetitionActionFacade::allowSentryCtrlCommand(std::uint32_t commandId, Microseconds nowUs) {
    const auto *role = activeRole();
    return role && role->role == LogicalRole::Sentry && role->manualControl &&
           commandId >= 1 && commandId <= 12 && commandId != 2 &&
           take(m_commandAt, nowUs, 100000);
}

} // namespace RM
