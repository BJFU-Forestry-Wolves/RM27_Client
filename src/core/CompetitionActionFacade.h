#pragma once

#include "CompetitionActionTypes.h"
#include "RulesetProfile.h"

#include <cstdint>
#include <optional>
#include <string_view>

namespace RM {

enum class MapClickOperator { Gimbal, SemiAutomatic };

struct KeyboardMouseInput {
    std::int32_t mouseX = 0, mouseY = 0, mouseZ = 0;
    bool left = false, right = false, middle = false;
    std::uint32_t keyboard = 0;
};

struct CompetitionActionContext {
    RulesetId ruleset = RulesetId::Rmuc2026;
    LogicalRole role = LogicalRole::Unknown;
    GameStage stage = GameStage::NOT_STARTED;
    bool connected = false;
    bool focused = true;
};

class CompetitionActionFacade {
public:
    using Microseconds = std::int64_t;
    static constexpr Microseconds InputIntervalUs = 1000000 / 75;

    // Apply context changes before processing input and publish any returned release.
    std::optional<KeyboardMouseInput> setContext(CompetitionActionContext context);
    KeyboardMouseInput releaseInput();

    std::optional<KeyboardMouseInput> submitKeyboard(KeyboardMouseInput input, Microseconds nowUs);
    std::optional<KeyboardMouseInput> flushKeyboard(Microseconds nowUs);
    Microseconds keyboardDelayUs(Microseconds nowUs) const;
    bool hasPendingKeyboard() const { return m_pending.has_value(); }
    bool allowCustomControl(std::string_view data, Microseconds nowUs);
    bool allowMapClick(const MapClick &command,
                       MapClickOperator source, Microseconds nowUs);
    bool allowCommonCommand(std::uint32_t type, Microseconds nowUs);
    bool allowPerformanceSelection(const PerformanceSelection &selection,
                                   Microseconds nowUs);
    bool allowSentryCtrlCommand(std::uint32_t commandId, Microseconds nowUs);

private:
    const RoleProfile *activeRole() const;
    bool manualControl() const;
    std::optional<KeyboardMouseInput> sendPendingKeyboard(Microseconds nowUs);

    CompetitionActionContext m_context;
    KeyboardMouseInput m_lastKeyboard;
    std::optional<KeyboardMouseInput> m_pending;
    std::optional<Microseconds> m_keyboardAt, m_customAt, m_mapAt, m_commandAt;
};

} // namespace RM
