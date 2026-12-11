#include "RulesetProfile.h"

#include <algorithm>
#include <array>

namespace RM {
namespace {
constexpr std::array ids{RulesetId::Rmuc2026, RulesetId::Rmul2027_3v3, RulesetId::Rmul2027_1v1};
}

std::string_view toString(RulesetId id) {
    switch (id) {
    case RulesetId::Rmuc2026: return "rmuc_2026";
    case RulesetId::Rmul2027_3v3: return "rmul_2027_3v3";
    case RulesetId::Rmul2027_1v1: return "rmul_2027_1v1";
    }
    return {};
}

std::optional<RulesetId> rulesetIdFromString(std::string_view id) {
    for (const auto candidate : ids) {
        if (toString(candidate) == id) {
            return candidate;
        }
    }
    return std::nullopt;
}

const RoleProfile *RulesetProfile::role(LogicalRole logicalRole) const {
    const auto found = std::find_if(roster.begin(), roster.end(), [logicalRole](const auto &entry) {
        return entry.role == logicalRole;
    });
    return found == roster.end() ? nullptr : &*found;
}

const RulesetProfile &rulesetProfile(RulesetId id) {
    static const RulesetProfile rmuc{
        RulesetId::Rmuc2026, "RMUC 2026", {30, 15, 5, 420}, 28, 15,
        {{LogicalRole::Heavy, 1, true}, {LogicalRole::Engineer, 1, true},
         {LogicalRole::Infantry, 3, true}, {LogicalRole::Sentry, 1, true},
         {LogicalRole::Aerial, 1, true}, {LogicalRole::Dart, 1, true},
         {LogicalRole::Radar, 1, false}},
        [] {
            RulesetFeatures features;
            features.baseAndOutpostHealth = true;
            features.deployment = true;
            features.airSupport = true;
            features.dart = true;
            features.positioningModuleApplies = true;
            features.respawn = true;
            features.remoteExchange = true;
            return features;
        }(),
        {}, AmmoPrice{150, 100}, AmmoPrice{150, 10}
    };
    static const RulesetProfile rmul3v3{
        RulesetId::Rmul2027_3v3, "RMUL 2027 3V3", {180, 15, 5, 300}, 12, 8,
        {{LogicalRole::Heavy, 1, true, {{100, 50}}, {},
          ChassisPerformance{450, 50}, LauncherPerformance{250, 66, 16.5}, 0, true},
         {LogicalRole::Infantry, 1, true, {{350, 75}, {300, 90}},
          {{88, 24, {}}, {230, 14, {}}}, {}, {}, {}, true},
         {LogicalRole::Sentry, 1, false, {{400, 100}}, {{260, 30, {}}}, {}, {}, 750}},
        [] {
            RulesetFeatures features;
            features.controlZones = true;
            features.controlScore = true;
            features.respawn = true;
            features.heavyAssembly = true;
            return features;
        }(),
        {{299, 200}, {239, 200}, {179, 200}, {119, 300}, {59, 300}},
        AmmoPrice{10, 10}, AmmoPrice{10, 1}
    };
    static const RulesetProfile rmul1v1{
        RulesetId::Rmul2027_1v1, "RMUL 2027 1V1", {120, 15, 5, 120}, 5, 5,
        {{LogicalRole::Infantry, 1, true, {{200, 120}}, {{80, 12, 25.0}}, {}, {}, 200, false, 50, 3}},
        {}
    };
    switch (id) {
    case RulesetId::Rmul2027_3v3: return rmul3v3;
    case RulesetId::Rmul2027_1v1: return rmul1v1;
    case RulesetId::Rmuc2026: return rmuc;
    }
    return rmuc;
}

} // namespace RM
