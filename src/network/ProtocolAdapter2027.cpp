#include "ProtocolAdapter2027.h"

#include <algorithm>
#include <limits>
#include <type_traits>
#include <utility>

namespace RM::ProtocolAdapter2027 {
namespace {

template <typename Message, typename Getter>
auto readOptional(bool hasValue, const Message &message, Getter getter)
    -> std::optional<std::decay_t<decltype((message.*getter)())>> {
    if (hasValue)
        return (message.*getter)();
    return std::nullopt;
}

template <typename Message, typename Project>
std::optional<Downlink> parse(std::string_view payload, Project project) {
    Message message;
    if (!message.ParseFromArray(payload.data(), static_cast<int>(payload.size())))
        return std::nullopt;
    return project(std::move(message));
}

} // namespace

const TopicRoutes &topicsForRuleset(RulesetId id) {
    static const TopicRoutes current{
        {
            "GameStatus",
            "GlobalUnitStatus",
            "GlobalLogisticsStatus",
            "GlobalSpecialMechanism",
            "Event",
            "RobotInjuryStat",
            "RobotRespawnStatus",
            "RobotStaticStatus",
            "RobotDynamicStatus",
            "RobotModuleStatus",
            "RobotPosition",
            "Buff",
            "PenaltyInfo",
            "RobotPathPlanInfo",
            "MapClickInfo",
            "RadarInfoToClient",
            "CustomByteBlock",
            "TechCoreMotionStateSync",
            "RobotPerformanceSelectionSync",
            "RuneStatusSync",
            "SentryStatusSync",
            "DartSelectTargetStatusSync",
            "SentryCtrlResult",
        },
        {
            "KeyboardMouseControl",
            "CustomControl",
            "MapClickCmd",
            "AssemblyCommand",
            "RobotPerformanceSelectionCommand",
            "CommonCommand",
            "RuneActivateCommand",
            "DartCommand",
            "SentryCtrlCommand",
        },
    };
    static const TopicRoutes legacy{
        [] {
            auto topics = current.downlink;
            topics.erase(std::find(topics.begin(), topics.end(), "MapClickInfo"));
            topics.insert(topics.end(), {"DeployModeStatusSync", "CustomRobotData", "AirSupportStatusSync"});
            return topics;
        }(),
        [] {
            auto topics = current.uplink;
            *std::find(topics.begin(), topics.end(), "MapClickCmd") = "MapClickInfoNotify";
            topics.insert(topics.end(), {"HeroDeployModeEventCommand", "AirSupportCommand"});
            return topics;
        }(),
    };
    return id == RulesetId::Rmuc2026 ? legacy : current;
}

std::optional<bool> OutpostStatus::destroyed() const {
    if (health)
        return *health == 0;
    return std::nullopt;
}

GlobalUnitStatus decode(const robomaster2027::GlobalUnitStatus &message, Team ally) {
    using Wire = robomaster2027::GlobalUnitStatus;
    GlobalUnitStatus result;
    result.base_health = readOptional(message.has_base_health(), message, &Wire::base_health);
    result.base_status = readOptional(message.has_base_status(), message, &Wire::base_status);
    result.base_shield = readOptional(message.has_base_shield(), message, &Wire::base_shield);
    result.enemy_base_health = readOptional(message.has_enemy_base_health(), message, &Wire::enemy_base_health);
    result.enemy_base_status = readOptional(message.has_enemy_base_status(), message, &Wire::enemy_base_status);
    result.enemy_base_shield = readOptional(message.has_enemy_base_shield(), message, &Wire::enemy_base_shield);
    result.total_damage_ally = readOptional(message.has_total_damage_ally(), message, &Wire::total_damage_ally);
    result.total_damage_enemy = readOptional(message.has_total_damage_enemy(), message, &Wire::total_damage_enemy);
    result.total_CP_ally = readOptional(message.has_total_cp_ally(), message, &Wire::total_cp_ally);
    result.total_CP_enemy = readOptional(message.has_total_cp_enemy(), message, &Wire::total_cp_enemy);
    result.redOutpost = {
        readOptional(message.has_outpost_r_health(), message, &Wire::outpost_r_health),
        readOptional(message.has_outpost_r_status(), message, &Wire::outpost_r_status),
    };
    result.blueOutpost = {
        readOptional(message.has_outpost_b_health(), message, &Wire::outpost_b_health),
        readOptional(message.has_outpost_b_status(), message, &Wire::outpost_b_status),
    };

    if (ally != Team::None) {
        const bool blue = ally == Team::Blue;
        result.allyOutpost = blue ? result.blueOutpost : result.redOutpost;
        result.enemyOutpost = blue ? result.redOutpost : result.blueOutpost;
        constexpr int robotNumbers[] = {1, 3, 4, 7, 1, 3, 4, 7};
        for (int i = 0; i < 8; ++i) {
            const int id = robotNumbers[i] + ((blue != (i >= 4)) ? 100 : 0);
            RobotHealthSlot slot{id, std::nullopt};
            if (i < message.robot_health_size())
                slot.health = message.robot_health(i);
            result.robotHealth.push_back(slot);
        }
    }
    result.robotBullets.assign(message.robot_bullets().begin(), message.robot_bullets().end());
    return result;
}

std::optional<std::vector<MechanismState>> decode(const robomaster2027::GlobalSpecialMechanism &message) {
    if (message.mechanism_id_size() != message.mechanism_time_sec_size())
        return std::nullopt;
    std::vector<MechanismState> result;
    result.reserve(message.mechanism_id_size());
    for (int i = 0; i < message.mechanism_id_size(); ++i) {
        const auto id = message.mechanism_id(i);
        MechanismState state{id, std::nullopt, message.mechanism_time_sec(i)};
        if (id >= 1 && id <= 6)
            state.mechanism = static_cast<Mechanism>(id);
        result.push_back(state);
    }
    return result;
}

Event decode(const robomaster2027::Event &message) {
    Event result{
        readOptional(message.has_event_id(), message, &robomaster2027::Event::event_id),
        std::nullopt,
        readOptional(message.has_param(), message, &robomaster2027::Event::param),
    };
    if (result.id && *result.id >= 1 && *result.id <= 16)
        result.kind = static_cast<EventKind>(*result.id);
    return result;
}

RobotModuleStatus decode(const robomaster2027::RobotModuleStatus &message, LogicalRole role) {
    return {
        readOptional(message.has_power_manager(), message, &robomaster2027::RobotModuleStatus::power_manager),
        readOptional(message.has_rfid(), message, &robomaster2027::RobotModuleStatus::rfid),
        readOptional(message.has_light_strip(), message, &robomaster2027::RobotModuleStatus::light_strip),
        readOptional(message.has_small_shooter(), message, &robomaster2027::RobotModuleStatus::small_shooter),
        readOptional(message.has_big_shooter(), message, &robomaster2027::RobotModuleStatus::big_shooter),
        readOptional(message.has_uwb(), message, &robomaster2027::RobotModuleStatus::uwb),
        readOptional(message.has_armor(), message, &robomaster2027::RobotModuleStatus::armor),
        readOptional(message.has_video_transmission(), message, &robomaster2027::RobotModuleStatus::video_transmission),
        readOptional(message.has_capacitor(), message, &robomaster2027::RobotModuleStatus::capacitor),
        readOptional(message.has_main_controller(), message, &robomaster2027::RobotModuleStatus::main_controller),
        role == LogicalRole::Heavy && message.has_modular_42mm() && message.modular_42mm() <= 1
            ? std::optional<bool>(message.modular_42mm() == 1) : std::nullopt,
    };
}

RobotDynamicStatus decode(const robomaster2027::RobotDynamicStatus &message) {
    return {
        readOptional(message.has_current_health(), message, &robomaster2027::RobotDynamicStatus::current_health),
        readOptional(message.has_current_heat(), message, &robomaster2027::RobotDynamicStatus::current_heat),
        readOptional(message.has_last_projectile_fire_rate(), message, &robomaster2027::RobotDynamicStatus::last_projectile_fire_rate),
        readOptional(message.has_current_buffer_energy(), message, &robomaster2027::RobotDynamicStatus::current_buffer_energy),
        readOptional(message.has_current_experience(), message, &robomaster2027::RobotDynamicStatus::current_experience),
        readOptional(message.has_experience_for_upgrade(), message, &robomaster2027::RobotDynamicStatus::experience_for_upgrade),
        readOptional(message.has_total_projectiles_fired(), message, &robomaster2027::RobotDynamicStatus::total_projectiles_fired),
        readOptional(message.has_remaining_ammo(), message, &robomaster2027::RobotDynamicStatus::remaining_ammo),
        readOptional(message.has_is_out_of_combat(), message, &robomaster2027::RobotDynamicStatus::is_out_of_combat),
        readOptional(message.has_out_of_combat_countdown(), message, &robomaster2027::RobotDynamicStatus::out_of_combat_countdown),
        readOptional(message.has_can_remote_heal(), message, &robomaster2027::RobotDynamicStatus::can_remote_heal),
        readOptional(message.has_can_remote_ammo(), message, &robomaster2027::RobotDynamicStatus::can_remote_ammo),
    };
}

RobotRespawnStatus decode(const robomaster2027::RobotRespawnStatus &message) {
    return {
        readOptional(message.has_is_pending_respawn(), message, &robomaster2027::RobotRespawnStatus::is_pending_respawn),
        readOptional(message.has_total_respawn_progress(), message, &robomaster2027::RobotRespawnStatus::total_respawn_progress),
        readOptional(message.has_current_respawn_progress(), message, &robomaster2027::RobotRespawnStatus::current_respawn_progress),
        readOptional(message.has_can_free_respawn(), message, &robomaster2027::RobotRespawnStatus::can_free_respawn),
        readOptional(message.has_gold_cost_for_respawn(), message, &robomaster2027::RobotRespawnStatus::gold_cost_for_respawn),
        readOptional(message.has_can_pay_for_respawn(), message, &robomaster2027::RobotRespawnStatus::can_pay_for_respawn),
    };
}

Buff decode(const robomaster2027::Buff &message) {
    return {
        readOptional(message.has_robot_id(), message, &robomaster2027::Buff::robot_id),
        readOptional(message.has_buff_type(), message, &robomaster2027::Buff::buff_type),
        readOptional(message.has_buff_level(), message, &robomaster2027::Buff::buff_level),
        readOptional(message.has_buff_max_time(), message, &robomaster2027::Buff::buff_max_time),
        readOptional(message.has_buff_left_time(), message, &robomaster2027::Buff::buff_left_time),
    };
}

PenaltyInfo decode(const robomaster2027::PenaltyInfo &message) {
    return {
        readOptional(message.has_penalty_type(), message, &robomaster2027::PenaltyInfo::penalty_type),
        readOptional(message.has_penalty_effect_sec(), message, &robomaster2027::PenaltyInfo::penalty_effect_sec),
        readOptional(message.has_total_penalty_num(), message, &robomaster2027::PenaltyInfo::total_penalty_num),
    };
}

SentryStatusSync decode(const robomaster2027::SentryStatusSync &message) {
    return {
        readOptional(message.has_posture_id(), message, &robomaster2027::SentryStatusSync::posture_id),
        readOptional(message.has_is_weakened(), message, &robomaster2027::SentryStatusSync::is_weakened),
        readOptional(message.has_is_powered(), message, &robomaster2027::SentryStatusSync::is_powered),
    };
}

SentryCtrlResult decode(const robomaster2027::SentryCtrlResult &message) {
    return {
        readOptional(message.has_command_id(), message, &robomaster2027::SentryCtrlResult::command_id),
        readOptional(message.has_result_code(), message, &robomaster2027::SentryCtrlResult::result_code),
    };
}

RobotPerformanceSelectionSync decode(const robomaster2027::RobotPerformanceSelectionSync &message) {
    return {
        readOptional(message.has_shooter(), message, &robomaster2027::RobotPerformanceSelectionSync::shooter),
        readOptional(message.has_chassis(), message, &robomaster2027::RobotPerformanceSelectionSync::chassis),
        readOptional(message.has_sentry_control(), message, &robomaster2027::RobotPerformanceSelectionSync::sentry_control),
    };
}


MapClick decode(const robomaster2027::MapClickInfo &message, MapClickFieldLayout layout) {
    using Wire = robomaster2027::MapClickInfo;
    MapClick result{
        readOptional(message.has_is_send_all(), message, &Wire::is_send_all),
        readOptional(message.has_robot_id(), message, &Wire::robot_id),
        readOptional(message.has_mode(), message, &Wire::mode),
        readOptional(message.has_enemy_id(), message, &Wire::enemy_id),
        readOptional(message.has_ascii(), message, &Wire::ascii),
        readOptional(message.has_type(), message, &Wire::type),
        readOptional(message.has_map_x(), message, &Wire::map_x),
        readOptional(message.has_map_y(), message, &Wire::map_y),
    };
    if (layout == MapClickFieldLayout::TableDefinition)
        std::swap(result.mode, result.type);
    return result;
}

std::optional<CustomByteBlock> decode(const robomaster2027::CustomByteBlock &message,
                                     CustomByteBlockChannel channel) {
    if (channel == CustomByteBlockChannel::Official && message.has_data() && message.data().size() > 300)
        return std::nullopt;
    return CustomByteBlock{
        readOptional(message.has_data(), message, &robomaster2027::CustomByteBlock::data), channel,
    };
}

std::optional<std::string> encodeMapClickCmd(const MapClick &command, MapClickFieldLayout layout) {
    if (!isValidMapClickCmd(command))
        return std::nullopt;

    robomaster2027::MapClickCmd message;
    message.set_is_send_all(*command.is_send_all);
    auto ids = command.robot_id.value_or(std::string{});
    ids.resize(7, '\0');
    message.set_robot_id(std::move(ids));
    const bool table = layout == MapClickFieldLayout::TableDefinition;
    message.set_mode(table ? *command.type : *command.mode);
    message.set_type(table ? *command.mode : *command.type);
    if (command.enemy_id)
        message.set_enemy_id(*command.enemy_id);
    if (command.ascii)
        message.set_ascii(*command.ascii);
    if (command.map_x)
        message.set_map_x(*command.map_x);
    if (command.map_y)
        message.set_map_y(*command.map_y);
    return message.SerializeAsString();
}

std::string encodePerformanceSelection(const RobotPerformanceSelectionSync &selection) {
    robomaster2027::RobotPerformanceSelectionCommand message;
    if (selection.shooter)
        message.set_shooter(*selection.shooter);
    if (selection.chassis)
        message.set_chassis(*selection.chassis);
    if (selection.sentry_control)
        message.set_sentry_control(*selection.sentry_control);
    return message.SerializeAsString();
}

std::optional<std::string> encodeCustomControl(std::string_view data) {
    if (data.size() > 60)
        return std::nullopt;
    robomaster2027::CustomControl message;
    message.set_data(std::string(data));
    return message.SerializeAsString();
}

std::string encodeCommonCommand(std::uint32_t type, std::uint32_t param) {
    robomaster2027::CommonCommand message;
    message.set_cmd_type(type);
    message.set_param(param);
    return message.SerializeAsString();
}

std::string encodeSentryCtrlCommand(std::uint32_t commandId) {
    robomaster2027::SentryCtrlCommand message;
    message.set_command_id(commandId);
    return message.SerializeAsString();
}

std::optional<Downlink> decodeDownlink(std::string_view topic, std::string_view payload,
                                      Team ally, LogicalRole role, MapClickFieldLayout layout) {
    if (payload.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
        return std::nullopt;

    if (topic == "GameStatus")
        return parse<robomaster2027::GameStatus>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "GlobalUnitStatus")
        return parse<robomaster2027::GlobalUnitStatus>(payload, [ally](auto message) -> std::optional<Downlink> {
            return decode(message, ally);
        });
    if (topic == "GlobalLogisticsStatus")
        return parse<robomaster2027::GlobalLogisticsStatus>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "GlobalSpecialMechanism")
        return parse<robomaster2027::GlobalSpecialMechanism>(payload, [](auto message) -> std::optional<Downlink> {
            auto value = decode(message);
            return value ? std::optional<Downlink>(std::move(*value)) : std::nullopt;
        });
    if (topic == "Event")
        return parse<robomaster2027::Event>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    if (topic == "RobotInjuryStat")
        return parse<robomaster2027::RobotInjuryStat>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "RobotRespawnStatus")
        return parse<robomaster2027::RobotRespawnStatus>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    if (topic == "RobotStaticStatus")
        return parse<robomaster2027::RobotStaticStatus>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "RobotDynamicStatus")
        return parse<robomaster2027::RobotDynamicStatus>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    if (topic == "RobotModuleStatus")
        return parse<robomaster2027::RobotModuleStatus>(payload, [role](auto message) -> std::optional<Downlink> {
            return decode(message, role);
        });
    if (topic == "RobotPosition")
        return parse<robomaster2027::RobotPosition>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "Buff")
        return parse<robomaster2027::Buff>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    if (topic == "PenaltyInfo")
        return parse<robomaster2027::PenaltyInfo>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    if (topic == "RobotPathPlanInfo")
        return parse<robomaster2027::RobotPathPlanInfo>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "MapClickInfo")
        return parse<robomaster2027::MapClickInfo>(payload, [layout](auto message) -> std::optional<Downlink> {
            return decode(message, layout);
        });
    if (topic == "RadarInfoToClient")
        return parse<robomaster2027::RadarInfoToClient>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "CustomByteBlock")
        return parse<robomaster2027::CustomByteBlock>(payload, [](auto message) -> std::optional<Downlink> {
            auto value = decode(message);
            return value ? std::optional<Downlink>(std::move(*value)) : std::nullopt;
        });
    if (topic == "TechCoreMotionStateSync")
        return parse<robomaster2027::TechCoreMotionStateSync>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "RobotPerformanceSelectionSync")
        return parse<robomaster2027::RobotPerformanceSelectionSync>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    if (topic == "RuneStatusSync")
        return parse<robomaster2027::RuneStatusSync>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "SentryStatusSync")
        return parse<robomaster2027::SentryStatusSync>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    if (topic == "DartSelectTargetStatusSync")
        return parse<robomaster2027::DartSelectTargetStatusSync>(payload, [](auto message) -> std::optional<Downlink> {
            return std::move(message);
        });
    if (topic == "SentryCtrlResult")
        return parse<robomaster2027::SentryCtrlResult>(payload, [](auto message) -> std::optional<Downlink> {
            return decode(message);
        });
    return std::nullopt;
}

} // namespace RM::ProtocolAdapter2027
