#pragma once

#include "core/CompetitionActionTypes.h"
#include "core/Rmul2027Models.h"
#include "robomaster_2027.pb.h"

#include <string>
#include <variant>

namespace RM::ProtocolAdapter2027 {

struct TopicRoutes {
    std::vector<std::string_view> downlink;
    std::vector<std::string_view> uplink;
};

const TopicRoutes &topicsForRuleset(RulesetId id);

using RM::MapClick;
using RobotPerformanceSelectionSync = PerformanceSelection;

enum class MapClickFieldLayout { CodeExample, TableDefinition };
enum class CustomByteBlockChannel { Official, PrivateAuxiliaryVideo };

struct OutpostStatus {
    std::optional<std::uint32_t> health;
    std::optional<std::uint32_t> status;
    std::optional<bool> destroyed() const;
};

struct RobotHealthSlot {
    int robotId;
    std::optional<std::uint32_t> health;
};

struct GlobalUnitStatus {
    std::optional<std::uint32_t> base_health, base_status, base_shield;
    std::optional<std::uint32_t> enemy_base_health, enemy_base_status, enemy_base_shield;
    OutpostStatus redOutpost, blueOutpost;
    std::optional<OutpostStatus> allyOutpost, enemyOutpost;
    std::vector<RobotHealthSlot> robotHealth;
    std::vector<std::int32_t> robotBullets;
    std::optional<std::uint32_t> total_damage_ally, total_damage_enemy;
    std::optional<std::uint32_t> total_CP_ally, total_CP_enemy;
};

enum class Mechanism : std::uint32_t {
    AllyFortActivatedByEnemy = 1, EnemyFortActivatedByAlly,
    RedOutpost, BlueOutpost, RedBase, BlueBase
};

struct MechanismState {
    std::uint32_t id;
    std::optional<Mechanism> mechanism;
    std::int32_t timeSec;
};

enum class EventKind : std::int32_t {
    Kill = 1, OutpostDestroyed, LargeRuneResult, RuneActivated,
    RedOutpostControl, BlueOutpostControl, RedBaseControl, BlueBaseControl,
    DartHit, EnemyGateOpened, BaseHit, EnemyOutpostStopped, EnemyBaseArmorOpened,
    HeavyDeathBuffer, AssemblyResult, Modular42mmInstalled
};

struct Event {
    std::optional<std::int32_t> id;
    std::optional<EventKind> kind;
    std::optional<std::string> param;
};

struct RobotModuleStatus {
    std::optional<std::uint32_t> power_manager;
    std::optional<std::uint32_t> rfid;
    std::optional<std::uint32_t> light_strip;
    std::optional<std::uint32_t> small_shooter;
    std::optional<std::uint32_t> big_shooter;
    std::optional<std::uint32_t> uwb;
    std::optional<std::uint32_t> armor;
    std::optional<std::uint32_t> video_transmission;
    std::optional<std::uint32_t> capacitor;
    std::optional<std::uint32_t> main_controller;
    std::optional<bool> modular42mmAuthorized;
};

struct RobotDynamicStatus {
    std::optional<std::uint32_t> current_health;
    std::optional<float> current_heat;
    std::optional<float> last_projectile_fire_rate;
    std::optional<std::uint32_t> current_buffer_energy;
    std::optional<std::uint32_t> current_experience;
    std::optional<std::uint32_t> experience_for_upgrade;
    std::optional<std::uint32_t> total_projectiles_fired;
    std::optional<std::uint32_t> remaining_ammo;
    std::optional<bool> is_out_of_combat;
    std::optional<std::uint32_t> out_of_combat_countdown;
    std::optional<bool> can_remote_heal;
    std::optional<bool> can_remote_ammo;
};

struct RobotRespawnStatus {
    std::optional<bool> is_pending_respawn;
    std::optional<std::uint32_t> total_respawn_progress;
    std::optional<std::uint32_t> current_respawn_progress;
    std::optional<bool> can_free_respawn;
    std::optional<std::uint32_t> gold_cost_for_respawn;
    std::optional<bool> can_pay_for_respawn;
};

struct Buff {
    std::optional<std::uint32_t> robot_id;
    std::optional<std::uint32_t> buff_type;
    std::optional<std::int32_t> buff_level;
    std::optional<std::uint32_t> buff_max_time;
    std::optional<std::uint32_t> buff_left_time;
};

struct PenaltyInfo {
    std::optional<std::uint32_t> penalty_type;
    std::optional<std::uint32_t> penalty_effect_sec;
    std::optional<std::uint32_t> total_penalty_num;
};

struct SentryStatusSync {
    std::optional<std::uint32_t> posture_id;
    std::optional<bool> is_weakened;
    std::optional<bool> is_powered;
};

struct SentryCtrlResult {
    std::optional<std::uint32_t> command_id;
    std::optional<std::uint32_t> result_code;
};

struct CustomByteBlock {
    std::optional<std::string> data;
    CustomByteBlockChannel channel;
};

GlobalUnitStatus decode(const robomaster2027::GlobalUnitStatus &message, Team ally);
std::optional<std::vector<MechanismState>> decode(const robomaster2027::GlobalSpecialMechanism &message);
Event decode(const robomaster2027::Event &message);
RobotModuleStatus decode(const robomaster2027::RobotModuleStatus &message, LogicalRole role);
RobotDynamicStatus decode(const robomaster2027::RobotDynamicStatus &message);
RobotRespawnStatus decode(const robomaster2027::RobotRespawnStatus &message);
Buff decode(const robomaster2027::Buff &message);
PenaltyInfo decode(const robomaster2027::PenaltyInfo &message);
SentryStatusSync decode(const robomaster2027::SentryStatusSync &message);
SentryCtrlResult decode(const robomaster2027::SentryCtrlResult &message);
RobotPerformanceSelectionSync decode(const robomaster2027::RobotPerformanceSelectionSync &message);

MapClick decode(const robomaster2027::MapClickInfo &message,
                MapClickFieldLayout layout = MapClickFieldLayout::CodeExample);
std::optional<CustomByteBlock> decode(
    const robomaster2027::CustomByteBlock &message,
    CustomByteBlockChannel channel = CustomByteBlockChannel::Official);

std::optional<std::string> encodeMapClickCmd(
    const MapClick &command, MapClickFieldLayout layout = MapClickFieldLayout::CodeExample);
std::string encodePerformanceSelection(const RobotPerformanceSelectionSync &selection);
std::optional<std::string> encodeCustomControl(std::string_view data);
std::string encodeCommonCommand(std::uint32_t type, std::uint32_t param);
std::string encodeSentryCtrlCommand(std::uint32_t commandId);

using Downlink = std::variant<
    robomaster2027::GameStatus,
    GlobalUnitStatus,
    robomaster2027::GlobalLogisticsStatus,
    std::vector<MechanismState>,
    Event,
    robomaster2027::RobotInjuryStat,
    RobotRespawnStatus,
    robomaster2027::RobotStaticStatus,
    RobotDynamicStatus,
    RobotModuleStatus,
    robomaster2027::RobotPosition,
    Buff,
    PenaltyInfo,
    robomaster2027::RobotPathPlanInfo,
    MapClick,
    robomaster2027::RadarInfoToClient,
    CustomByteBlock,
    robomaster2027::TechCoreMotionStateSync,
    RobotPerformanceSelectionSync,
    robomaster2027::RuneStatusSync,
    SentryStatusSync,
    robomaster2027::DartSelectTargetStatusSync,
    SentryCtrlResult>;

std::optional<Downlink> decodeDownlink(
    std::string_view topic, std::string_view payload, Team ally, LogicalRole role,
    MapClickFieldLayout layout = MapClickFieldLayout::CodeExample);

} // namespace RM::ProtocolAdapter2027
