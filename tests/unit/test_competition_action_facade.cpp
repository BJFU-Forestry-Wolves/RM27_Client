#include "core/CompetitionActionFacade.h"

#include <iostream>
#include <stdexcept>

using namespace RM;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

namespace {

CompetitionActionContext context(GameStage stage = GameStage::BATTLE,
                                 LogicalRole role = LogicalRole::Infantry,
                                 RulesetId id = RulesetId::Rmul2027_3v3) {
    return {id, role, stage, true, true};
}

void keyboardGateAndSchedule() {
    CompetitionActionFacade facade;
    const KeyboardMouseInput pressed{1, 2, 3, true, false, true, 0x80010012u};
    for (const auto stage : {GameStage::NOT_STARTED, GameStage::PREPARATION,
                             GameStage::SELF_CHECK, GameStage::COUNTDOWN, GameStage::SETTLEMENT}) {
        facade.setContext(context(stage));
        CHECK(!facade.submitKeyboard(pressed, 0));
        CHECK(!facade.allowCustomControl("input", 0));
        CHECK(!facade.allowCommonCommand(3, 0));
        CHECK(facade.submitKeyboard({}, 0));
    }

    facade.setContext(context());
    facade.releaseInput();
    CHECK(facade.submitKeyboard(pressed, 0)->keyboard == 0x12);
    CHECK(!facade.submitKeyboard({2, -3, 5, true, true, true, 0x1000012u}, 1000));
    CHECK(!facade.submitKeyboard({4, 1, -1, true, false, true, 0x1000032u}, 13332));
    CHECK(facade.keyboardDelayUs(13000) == 333);
    CHECK(!facade.flushKeyboard(-1));
    CHECK(!facade.flushKeyboard(13332));
    const auto combined = facade.flushKeyboard(13333);
    CHECK(combined && combined->mouseX == 6 && combined->mouseY == -2 && combined->mouseZ == 4);
    CHECK(combined->left && !combined->right && combined->middle && combined->keyboard == 0x32);
    CHECK(facade.submitKeyboard({0, 0, 0, false, false, true, 0x12}, 13334));
    CHECK(!facade.submitKeyboard({9, 0, 0, false, false, true, 0x12}, 13335));
    const auto released = facade.submitKeyboard({}, 13336);
    CHECK(released && released->keyboard == 0 && !released->middle && released->mouseX == 0);
    CHECK(!facade.flushKeyboard(30000));
}

void lifecycle() {
    CompetitionActionFacade facade;
    auto state = context();
    facade.setContext(state);
    CHECK(facade.submitKeyboard({1, 0, 0, false, false, false, 1}, 0));
    CHECK(!facade.submitKeyboard({8, 0, 0, false, false, false, 1}, 1));
    state.focused = false;
    const auto released = facade.setContext(state);
    CHECK(released && released->keyboard == 0);
    CHECK(!facade.hasPendingKeyboard() && !facade.flushKeyboard(15000));
    CHECK(!facade.submitKeyboard({1, 0, 0, false, false, false, 1}, 15001));
    state.focused = true;
    facade.setContext(state);
    CHECK(facade.submitKeyboard({2, 0, 0, false, false, false, 1}, 15002)->mouseX == 2);
    state.connected = false;
    CHECK(facade.setContext(state));
    CHECK(!facade.allowCustomControl("data", 15003));
    state.connected = true;
    state.role = LogicalRole::Heavy;
    CHECK(facade.setContext(state));
    state.ruleset = RulesetId::Rmul2027_1v1;
    CHECK(facade.setContext(state));
    CHECK(!facade.submitKeyboard({1, 0, 0, false, false, false, 1}, 15004));
}

void commandsAndLimits() {
    CompetitionActionFacade facade;
    facade.setContext(context());
    CHECK(!facade.allowCustomControl(std::string(61, 'x'), 0));
    CHECK(facade.allowCustomControl(std::string(60, 'x'), 0));
    CHECK(!facade.allowCustomControl("x", 13332));
    CHECK(facade.allowCustomControl("x", 13333));

    MapClick map{0, std::string(1, '\x03'), 1, {}, 'P', 4, 1.0f, 2.0f};
    CHECK(!facade.allowMapClick(map, MapClickOperator::Gimbal, 0));
    map.ascii = 'q';
    CHECK(!facade.allowMapClick(map, MapClickOperator::Gimbal, 0));
    map.ascii = 'Q';
    CHECK(facade.allowMapClick(map, MapClickOperator::Gimbal, 0));
    CHECK(!facade.allowMapClick(map, MapClickOperator::Gimbal, 499999));
    CHECK(facade.allowMapClick(map, MapClickOperator::Gimbal, 500000));
    CHECK(!facade.allowMapClick(map, MapClickOperator::SemiAutomatic, 3499999));
    CHECK(facade.allowMapClick(map, MapClickOperator::SemiAutomatic, 3500000));
    map.type = 1;
    CHECK(!facade.allowMapClick(map, MapClickOperator::Gimbal, 4500000));

    PerformanceSelection selection;
    selection.shooter = 1;
    CHECK(facade.allowCommonCommand(1, 0));
    CHECK(!facade.allowPerformanceSelection(selection, 99999));
    CHECK(!facade.allowPerformanceSelection(selection, 100000));
    facade.setContext(context(GameStage::PREPARATION));
    CHECK(facade.allowPerformanceSelection(selection, 100000));
    CHECK(!facade.allowPerformanceSelection(selection, 199999));
    selection.shooter = 3;
    CHECK(!facade.allowPerformanceSelection(selection, 200000));
    facade.setContext(context());
    CHECK(facade.allowCommonCommand(3, 200000));

    facade.setContext(context(GameStage::BATTLE, LogicalRole::Sentry));
    CHECK(!facade.submitKeyboard({1, 1, 1, true, true, true, 1}, 0));
    CHECK(!facade.allowCustomControl("data", 0));
    CHECK(!facade.allowCommonCommand(1, 0));
    CHECK(!facade.allowSentryCtrlCommand(7, 0));
    selection = {};
    selection.sentry_control = 1;
    CHECK(!facade.allowPerformanceSelection(selection, 0));
    selection.sentry_control = 0;
    CHECK(!facade.allowPerformanceSelection(selection, 0));

    facade.setContext(context(GameStage::BATTLE, LogicalRole::Infantry, RulesetId::Rmul2027_1v1));
    for (std::uint32_t cmd = 1; cmd <= 6; ++cmd)
        CHECK(!facade.allowCommonCommand(cmd, 0));
    CHECK(!facade.allowSentryCtrlCommand(1, 0));
    CHECK(!facade.allowPerformanceSelection(selection, 0));
    CHECK(facade.submitKeyboard({1, 0, 0, false, false, false, 1}, 0));
}

} // namespace

int main() {
    try {
        keyboardGateAndSchedule();
        lifecycle();
        commandsAndLimits();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
