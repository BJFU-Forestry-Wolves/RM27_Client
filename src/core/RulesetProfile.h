#pragma once

#include <optional>
#include <string_view>
#include <vector>

/**
 * @enum GameStage
 * @brief 比赛阶段枚举
 * @details 按 2026 和 2027 协议的阶段编号定义。
 *          0: 未开始比赛
 *          1: 准备阶段
 *          2: 十五秒裁判系统自检阶段
 *          3: 五秒倒计时
 *          4: 比赛中
 *          5: 比赛结算中
 */
enum class GameStage {
  NOT_STARTED = 0, // 未开始比赛
  PREPARATION = 1, // 准备阶段
  SELF_CHECK = 2,  // 十五秒裁判系统自检阶段
  COUNTDOWN = 3,   // 五秒倒计时
  BATTLE = 4,      // 比赛中
  SETTLEMENT = 5   // 比赛结算中
};

namespace RM {

enum class RulesetId { Rmuc2026, Rmul2027_3v3, Rmul2027_1v1 };
enum class LogicalRole { Unknown, Heavy, Infantry, Sentry, Engineer, Aerial, Dart, Radar };

std::string_view toString(RulesetId id);
std::optional<RulesetId> rulesetIdFromString(std::string_view id);

struct StageDurations {
    int preparation;
    int selfCheck;
    int countdown;
    int match;
};

struct ChassisPerformance {
    int hp;
    int powerWatts;
};

struct LauncherPerformance {
    int heatLimit;
    int coolingPerSecond;
    std::optional<double> speedLimitMetersPerSecond;
};

struct RoleProfile {
    LogicalRole role;
    int maxPerTeam;
    bool manualControl;
    // 第一项为默认选择。缺失的性能由赛事引擎提供。
    std::vector<ChassisPerformance> chassis{};
    std::vector<LauncherPerformance> launcher{};
    std::optional<ChassisPerformance> upgradedChassis{};
    std::optional<LauncherPerformance> upgradedLauncher{};
    std::optional<int> initialAmmo{};
    bool supplyAmmoExchange = false;
    int damageHealingPercent = 0;
    std::optional<int> fixedTeamSlot{};
};

struct GoldGrant {
    int remainingSeconds;
    int coins;
};

struct AmmoPrice {
    int coins;
    int rounds;
};

struct RulesetFeatures {
    bool controlZones = false;
    bool controlScore = false;
    bool baseAndOutpostHealth = false;
    bool deployment = false;
    bool airSupport = false;
    bool dart = false;
    bool positioningModuleApplies = false;
    bool respawn = false;
    bool heavyAssembly = false;
    bool remoteExchange = false;
};

struct RulesetProfile {
    RulesetId id;
    std::string_view name;
    StageDurations durations;
    float battlefieldWidth;
    float battlefieldHeight;
    std::vector<RoleProfile> roster;
    RulesetFeatures features;
    std::vector<GoldGrant> goldGrants{};
    std::optional<AmmoPrice> ammo17mm{};
    std::optional<AmmoPrice> ammo42mm{};

    const RoleProfile *role(LogicalRole logicalRole) const;
};

const RulesetProfile &rulesetProfile(RulesetId id);

} // namespace RM
