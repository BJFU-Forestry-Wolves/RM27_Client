#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

#include "core/RulesetProfile.h"

using namespace RM;

namespace {
void checkProfile(RulesetId id, std::string_view name, int preparation, int match,
                  float width, float height) {
    assert(toString(id) == name);
    assert(rulesetIdFromString(name) == id);
    const auto &profile = rulesetProfile(id);
    assert(profile.id == id);
    assert(profile.durations.preparation == preparation);
    assert(profile.durations.selfCheck == 15);
    assert(profile.durations.countdown == 5);
    assert(profile.durations.match == match);
    assert(profile.battlefieldWidth == width && profile.battlefieldHeight == height);
}
}

int main() {
    checkProfile(RulesetId::Rmuc2026, "rmuc_2026", 30, 420, 28, 15);
    checkProfile(RulesetId::Rmul2027_3v3, "rmul_2027_3v3", 180, 300, 12, 8);
    checkProfile(RulesetId::Rmul2027_1v1, "rmul_2027_1v1", 120, 120, 5, 5);
    assert(!rulesetIdFromString("unknown"));

    const auto &legacy = rulesetProfile(RulesetId::Rmuc2026);
    assert(legacy.role(LogicalRole::Engineer) && legacy.role(LogicalRole::Dart));
    assert(legacy.features.baseAndOutpostHealth && legacy.features.airSupport);

    const auto &three = rulesetProfile(RulesetId::Rmul2027_3v3);
    assert(three.roster.size() == 3 && !three.role(LogicalRole::Engineer));
    assert(three.features.controlZones && three.features.controlScore && three.features.heavyAssembly);
    assert(!three.features.baseAndOutpostHealth && !three.features.positioningModuleApplies);
    const auto *heavy = three.role(LogicalRole::Heavy);
    assert(heavy && heavy->initialAmmo == 0);
    assert(heavy->chassis.front().hp == 100 && heavy->chassis.front().powerWatts == 50);
    assert(heavy->upgradedChassis->hp == 450 && heavy->upgradedChassis->powerWatts == 50);
    assert(heavy->upgradedLauncher->heatLimit == 250 && heavy->upgradedLauncher->coolingPerSecond == 66);
    assert(heavy->upgradedLauncher->speedLimitMetersPerSecond == 16.5);
    const auto *infantry = three.role(LogicalRole::Infantry);
    assert(infantry && infantry->chassis.size() == 2 && infantry->launcher.size() == 2);
    assert(infantry->chassis[0].hp == 350 && infantry->chassis[0].powerWatts == 75);
    assert(infantry->chassis[1].hp == 300 && infantry->chassis[1].powerWatts == 90);
    assert(infantry->launcher[0].heatLimit == 88 && infantry->launcher[0].coolingPerSecond == 24);
    assert(infantry->launcher[1].heatLimit == 230 && infantry->launcher[1].coolingPerSecond == 14);
    const auto *sentry = three.role(LogicalRole::Sentry);
    assert(sentry && !sentry->manualControl && !sentry->supplyAmmoExchange && sentry->initialAmmo == 750);
    assert(sentry->chassis.front().hp == 400 && sentry->chassis.front().powerWatts == 100);
    assert(sentry->launcher.front().heatLimit == 260 && sentry->launcher.front().coolingPerSecond == 30);
    assert(three.goldGrants.size() == 5);
    for (std::size_t i = 0; i < three.goldGrants.size(); ++i) {
        assert(three.goldGrants[i].remainingSeconds == 299 - 60 * static_cast<int>(i));
        assert(three.goldGrants[i].coins == (i < 3 ? 200 : 300));
    }
    assert(three.ammo17mm->coins == 10 && three.ammo17mm->rounds == 10);
    assert(three.ammo42mm->coins == 10 && three.ammo42mm->rounds == 1);

    const auto &one = rulesetProfile(RulesetId::Rmul2027_1v1);
    assert(one.roster.size() == 1 && !one.role(LogicalRole::Heavy));
    assert(!one.features.controlZones && !one.features.respawn && !one.ammo17mm);
    infantry = one.role(LogicalRole::Infantry);
    assert(infantry && infantry->fixedTeamSlot == 3 && !infantry->supplyAmmoExchange);
    assert(infantry->initialAmmo == 200 && infantry->damageHealingPercent == 50);
    assert(infantry->chassis.front().hp == 200 && infantry->chassis.front().powerWatts == 120);
    assert(infantry->launcher.front().heatLimit == 80 && infantry->launcher.front().coolingPerSecond == 12);
    assert(infantry->launcher.front().speedLimitMetersPerSecond == 25.0);
}
