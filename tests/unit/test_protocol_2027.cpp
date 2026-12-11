#include "network/ProtocolAdapter2027.h"

#include <google/protobuf/descriptor.h>

#include <iostream>
#include <stdexcept>
#include <unordered_set>

using namespace RM;
namespace Adapter = RM::ProtocolAdapter2027;
namespace Wire = robomaster2027;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

namespace {

void descriptorAndRouting() {
    const auto *file = Wire::GameStatus::descriptor()->file();
    CHECK(file->package() == "robomaster2027");
    CHECK(file->message_type_count() == 33);
    int fieldCount = 0;
    for (int i = 0; i < file->message_type_count(); ++i) {
        const auto *message = file->message_type(i);
        fieldCount += message->field_count();
        for (int j = 0; j < message->field_count(); ++j) {
            const auto *field = message->field(j);
            if (!field->is_repeated())
                CHECK(field->has_presence());
        }
    }
    CHECK(fieldCount == 169);
    CHECK(Wire::Buff::descriptor()->IsReservedNumber(6));
    CHECK(Wire::Buff::descriptor()->IsReservedName("msg_params"));
    CHECK(Wire::RobotPathPlanInfo::descriptor()->FindFieldByNumber(4)->is_packed());
    CHECK(Wire::RobotPathPlanInfo::descriptor()->FindFieldByNumber(5)->is_packed());

    for (const auto id : {RulesetId::Rmul2027_3v3, RulesetId::Rmul2027_1v1}) {
        const auto &routes = Adapter::topicsForRuleset(id);
        CHECK(routes.downlink.size() == 23);
        CHECK(routes.uplink.size() == 9);
        std::unordered_set<std::string_view> unique;
        for (const auto topic : routes.downlink) {
            CHECK(unique.insert(topic).second);
            CHECK(file->FindMessageTypeByName(std::string(topic)));
            CHECK(Adapter::decodeDownlink(topic, "", Team::Red, LogicalRole::Infantry));
        }
        for (const auto topic : routes.uplink) {
            CHECK(unique.insert(topic).second);
            CHECK(file->FindMessageTypeByName(std::string(topic)));
            CHECK(!Adapter::decodeDownlink(topic, "", Team::Red, LogicalRole::Infantry));
        }
        CHECK(!unique.count("CustomRobotData"));
        CHECK(!unique.count("DeployModeStatusSync"));
        CHECK(!unique.count("AirSupportCommand"));
    }
}

void presenceAndRoles() {
    Adapter::RobotPerformanceSelectionSync selection;
    CHECK(Adapter::encodePerformanceSelection(selection).empty());
    selection.sentry_control = 0;
    CHECK(Adapter::encodePerformanceSelection(selection) == std::string("\x18\x00", 2));
    CHECK(Adapter::encodeCustomControl("") == std::string("\x0a\x00", 2));
    CHECK(Adapter::encodeCommonCommand(3, 0) == std::string("\x08\x03\x10\x00", 4));
    CHECK(Adapter::encodeSentryCtrlCommand(0) == std::string("\x08\x00", 2));

    Wire::RobotModuleStatus module;
    CHECK(module.GetDescriptor()->FindFieldByNumber(11)->name() == "modular_42mm");
    CHECK(!Adapter::decode(module, LogicalRole::Heavy).modular42mmAuthorized);
    module.set_modular_42mm(1);
    CHECK(Adapter::decode(module, LogicalRole::Heavy).modular42mmAuthorized == true);
    CHECK(!Adapter::decode(module, LogicalRole::Infantry).modular42mmAuthorized);
    module.set_modular_42mm(0);
    CHECK(Adapter::decode(module, LogicalRole::Heavy).modular42mmAuthorized == false);
    module.set_modular_42mm(9);
    CHECK(!Adapter::decode(module, LogicalRole::Heavy).modular42mmAuthorized);

    Wire::RobotDynamicStatus dynamic;
    CHECK(dynamic.GetDescriptor()->FindFieldByNumber(4)->name() == "reserved");
    dynamic.set_reserved(42);
    CHECK(!Adapter::decode(dynamic).current_health);
    dynamic.set_current_health(0);
    CHECK(Adapter::decode(dynamic).current_health == 0);

    Wire::RobotRespawnStatus respawn;
    CHECK(!Adapter::decode(respawn).is_pending_respawn);
    respawn.set_is_pending_respawn(false);
    CHECK(Adapter::decode(respawn).is_pending_respawn == false);
    Wire::SentryCtrlResult result;
    CHECK(!Adapter::decode(result).result_code);
    result.set_result_code(0);
    CHECK(Adapter::decode(result).result_code == 0);
}

void globalStateAndEvents() {
    Wire::GlobalUnitStatus units;
    units.set_outpost_r_health(0);
    units.set_outpost_b_health(60);
    units.set_outpost_b_status(3);
    units.set_total_cp_ally(0);
    units.set_total_cp_enemy(120);
    units.add_robot_bullets(-1);
    for (int i = 0; i < 8; ++i)
        units.add_robot_health(i * 10);

    const auto red = Adapter::decode(units, Team::Red);
    const auto blue = Adapter::decode(units, Team::Blue);
    CHECK(red.allyOutpost->destroyed() == true);
    CHECK(!red.allyOutpost->status);
    CHECK(blue.allyOutpost->status == 3);
    CHECK(blue.allyOutpost->destroyed() == false);
    CHECK(blue.enemyOutpost->destroyed() == true);
    CHECK(blue.total_CP_ally == 0 && blue.total_CP_enemy == 120);
    CHECK(blue.robotBullets.size() == 1 && blue.robotBullets.front() == -1);

    const int redIds[] = {1, 3, 4, 7, 101, 103, 104, 107};
    const int blueIds[] = {101, 103, 104, 107, 1, 3, 4, 7};
    CHECK(red.robotHealth.size() == 8 && blue.robotHealth.size() == 8);
    for (int i = 0; i < 8; ++i) {
        CHECK(red.robotHealth[i].robotId == redIds[i]);
        CHECK(blue.robotHealth[i].robotId == blueIds[i]);
        CHECK(blue.robotHealth[i].health == i * 10);
    }
    const auto empty = Adapter::decode(Wire::GlobalUnitStatus{}, Team::Blue);
    CHECK(!empty.allyOutpost->destroyed() && !empty.total_CP_ally);
    CHECK(!empty.robotHealth.front().health);

    Wire::GlobalSpecialMechanism mechanism;
    mechanism.add_mechanism_id(6);
    CHECK(!Adapter::decode(mechanism));
    mechanism.add_mechanism_time_sec(-5);
    CHECK(Adapter::decode(mechanism)->front().mechanism == Adapter::Mechanism::BlueBase);
    CHECK(Adapter::decode(mechanism)->front().timeSec == -5);

    Wire::Event event;
    CHECK(!Adapter::decode(event).id);
    for (int i = 1; i <= 16; ++i) {
        event.set_event_id(i);
        CHECK(Adapter::decode(event).kind == static_cast<Adapter::EventKind>(i));
    }
    event.set_event_id(17);
    CHECK(!Adapter::decode(event).kind && Adapter::decode(event).id == 17);
}

void mapAndTransparentData() {
    Adapter::MapClick command{2, std::string("\x03\x04", 2), 1, {}, 'Q', 4, 0.0f, 2.0f};
    for (const auto layout : {Adapter::MapClickFieldLayout::CodeExample,
                             Adapter::MapClickFieldLayout::TableDefinition}) {
        const auto payload = Adapter::encodeMapClickCmd(command, layout);
        CHECK(payload);
        Wire::MapClickCmd wire;
        CHECK(wire.ParseFromString(*payload));
        const bool table = layout == Adapter::MapClickFieldLayout::TableDefinition;
        CHECK(wire.mode() == (table ? 4 : 1) && wire.type() == (table ? 1 : 4));
        CHECK(wire.robot_id() == std::string("\x03\x04\0\0\0\0\0", 7));
        CHECK(wire.has_map_x() && wire.map_x() == 0.0f);
        Wire::MapClickInfo info;
        CHECK(info.ParseFromString(*payload));
        auto decoded = Adapter::decode(info, layout);
        CHECK(decoded.type == 4 && decoded.mode == 1);
        info.clear_type();
        decoded = Adapter::decode(info, layout);
        CHECK(table ? !decoded.mode : !decoded.type);
    }
    command.is_send_all = 3;
    CHECK(!Adapter::encodeMapClickCmd(command));

    Wire::CustomByteBlock block;
    CHECK(!Adapter::decode(block)->data);
    block.set_data("");
    CHECK(Adapter::decode(block)->data == "");
    const auto prefix = std::string("\x0a\xac\x02", 3);
    block.set_data(prefix + std::string(297, 'v'));
    CHECK(block.SerializeAsString().size() == 303);
    CHECK(Adapter::decode(block)->data == block.data());
    for (const auto size : {301, 303}) {
        block.set_data(prefix + std::string(size - 3, 'v'));
        CHECK(!Adapter::decode(block));
        const auto isolated = Adapter::decode(block, Adapter::CustomByteBlockChannel::PrivateAuxiliaryVideo);
        CHECK(isolated && isolated->channel == Adapter::CustomByteBlockChannel::PrivateAuxiliaryVideo);
        CHECK(isolated->data == block.data());
    }
}

} // namespace

int main() {
    try {
        descriptorAndRouting();
        presenceAndRoles();
        globalStateAndEvents();
        mapAndTransparentData();
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
