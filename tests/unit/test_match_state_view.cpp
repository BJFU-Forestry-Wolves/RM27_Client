#include "core/MatchStateView.h"

#include <QtTest>

using namespace RM;
namespace Wire = RM::ProtocolAdapter2027;

class TestMatchStateView : public QObject {
    Q_OBJECT

private slots:
    void controlScoreAndZone() {
        MatchStateView view;
        view.applyRuleset(RulesetId::Rmul2027_3v3);
        QCOMPARE(view.matchDurationSec(), 300);
        QVERIFY(!view.controlScore().value("red").isValid());
        QVERIFY(!view.controlZones().at(1).toMap().value("owner").isValid());
        Wire::GlobalUnitStatus units;
        units.total_CP_ally = 190;
        units.total_CP_enemy = 600;
        view.consumeDownlink(units, Team::Blue, LogicalRole::Infantry, SampleTime{});
        const auto score = view.controlScore();
        QCOMPARE(score.value("redLead").toInt(), 410);
        QCOMPARE(score.value("blueComeback").toMap().value("respawnReductionPercent").toInt(), 50);
        QVERIFY(!score.value("blueComeback").toMap().value("goldGrant400").isValid());
        ControlZoneState center{ControlZoneId::Center, Team::Red, 5, 0};
        center.sample = {StateSource::LocalPrediction, SampleTime{}, true, true};
        view.observeControlZone(center);
        const auto zone = view.controlZones().at(1).toMap();
        QCOMPARE(zone.value("owner").toInt(), static_cast<int>(Team::Red));
        QCOMPARE(zone.value("redProgress").toInt(), 5);
        QVERIFY(zone.value("estimated").toBool());
    }

    void roleStatusAndReset() {
        MatchStateView view;
        view.applyRuleset(RulesetId::Rmul2027_3v3);
        const auto now = SampleTime{};
        Wire::RobotModuleStatus module;
        module.modular42mmAuthorized = true;
        view.consumeDownlink(module, Team::Red, LogicalRole::Heavy, now);
        QCOMPARE(view.heavyAssembly().value("phaseId").toInt(),
                 static_cast<int>(AssemblyPhase::AssembledPendingFirstHit));
        QVERIFY(!view.heavyAssembly().value("damageEffective").isValid());
        robomaster2027::RobotStaticStatus upgraded;
        upgraded.set_max_health(450);
        view.consumeDownlink(upgraded, Team::Red, LogicalRole::Heavy, now);
        QCOMPARE(view.heavyAssembly().value("phaseId").toInt(), static_cast<int>(AssemblyPhase::Upgraded));
        QCOMPARE(view.heavyAssembly().value("maxHp").toInt(), 450);

        Wire::RobotPerformanceSelectionSync selection;
        selection.chassis = 2;
        view.consumeDownlink(selection, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(view.infantryPerformance().value("chassis").toUInt(), 2u);
        QVERIFY(!view.infantryPerformance().value("shooter").isValid());
        QCOMPARE(view.sentryStatus().value("maxHp").toInt(), 400);
        QCOMPARE(view.sentryStatus().value("initialAmmo").toInt(), 750);
        QVERIFY(view.sentryStatus().value("readOnly").toBool());
        QVERIFY(!view.sentryStatus().value("powered").isValid());
        view.applyRuleset(RulesetId::Rmul2027_1v1);
        QVERIFY(view.heavyAssembly().isEmpty());
        QVERIFY(view.infantryPerformance().isEmpty());
        QVERIFY(view.sentryStatus().isEmpty());
        QCOMPARE(view.field().value("width").toInt(), 5);
    }

    void exchangesRequireAuthorityAndDoNotReplay() {
        MatchStateView view;
        view.applyRuleset(RulesetId::Rmul2027_3v3);
        const auto now = std::chrono::steady_clock::now();
        const auto feed = [&](const Wire::Downlink &data) {
            view.consumeDownlink(data, Team::Red, LogicalRole::Infantry, now);
        };
        const auto submit = [&] { return view.submitExchange(LogicalRole::Infantry, AmmoCaliber::Mm17, 10, now); };
        const auto state = [&] { return view.transactionStatus().value("state").toString(); };
        view.setRefereeConnected(true);
        robomaster2027::GameStatus game;
        game.set_current_stage(4);
        feed(game);
        robomaster2027::RobotStaticStatus identity;
        identity.set_robot_id(3);
        feed(identity);
        robomaster2027::GlobalLogisticsStatus funds;
        funds.set_remaining_economy(30);
        feed(funds);
        Wire::RobotDynamicStatus dynamic;
        dynamic.remaining_ammo = 0;
        dynamic.current_health = 350;
        feed(dynamic);
        QVERIFY(!submit());
        Wire::Buff buff;
        buff.robot_id = 3;
        buff.buff_type = 6;
        buff.buff_level = 1;
        buff.buff_left_time = 5;
        feed(buff);
        QVERIFY(submit());
        QVERIFY(!view.takeExchangeForPublish(AmmoCaliber::Mm42, 10));
        QVERIFY(view.takeExchangeForPublish(AmmoCaliber::Mm17, 10));
        QVERIFY(!view.takeExchangeForPublish(AmmoCaliber::Mm17, 10));
        QVERIFY(!submit());
        funds.set_remaining_economy(20);
        feed(funds);
        QCOMPARE(state(), QStringLiteral("awaitingAuthority"));
        dynamic.remaining_ammo = 10;
        feed(dynamic);
        QCOMPARE(state(), QStringLiteral("confirmed"));
        QVERIFY(submit());
        view.setRefereeConnected(false);
        QCOMPARE(state(), QStringLiteral("unresolved"));
        QVERIFY(!submit());
        view.setRefereeConnected(true);
        feed(buff);
        feed(funds);
        feed(dynamic);
        QCOMPARE(state(), QStringLiteral("unresolved"));
        QVERIFY(!submit());
    }

    void duelResultAndRestrictions() {
        MatchStateView view;
        view.applyRuleset(RulesetId::Rmul2027_1v1);
        QCOMPARE(view.matchDurationSec(), 120);
        QCOMPARE(view.duel().value("damageHealingPercent").toInt(), 50);
        QVERIFY(!view.duel().value("redHp").isValid());
        const auto now = SampleTime{};
        robomaster2027::GameStatus game;
        game.set_current_stage(4);
        game.set_stage_countdown_sec(120);
        game.set_game_result(1);
        view.consumeDownlink(game, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(view.remainingSec().toInt(), 120);
        QVERIFY(!view.duel().value("result").isValid());
        game.set_current_stage(5);
        game.set_end_reason(4);
        view.consumeDownlink(game, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(view.duel().value("result").toUInt(), 1u);
        QCOMPARE(view.duel().value("endReason").toUInt(), 4u);

        const auto action = [&view] { return view.presentationRestriction().value("action").toString(); };
        view.setOrdinaryStreamLost(true);
        QCOMPARE(action(), QStringLiteral("recoverOrdinaryStream"));
        Wire::PenaltyInfo penalty;
        penalty.penalty_type = 5;
        penalty.penalty_effect_sec = 2;
        view.consumeDownlink(penalty, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(action(), QStringLiteral("blockForHeat"));
        QVERIFY(view.presentationBlocked());
        QCOMPARE(view.presentationRestriction().value("remainingSec").toInt(), 2);
        view.setOrdinaryStreamLost(false);
        QCOMPARE(action(), QStringLiteral("blockForHeat"));
        penalty.penalty_type = 1;
        view.consumeDownlink(penalty, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(action(), QStringLiteral("obscureYellowCard"));
        penalty.penalty_type = 3;
        view.consumeDownlink(penalty, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(action(), QStringLiteral("blockRedCard"));
        view.setRefereeConnected(false);
        view.setOrdinaryStreamLost(true);
        view.setOrdinaryStreamLost(false);
        QVERIFY(view.presentationBlocked());
        QCOMPARE(action(), QStringLiteral("blockRedCard"));
        view.applyRuleset(RulesetId::Rmul2027_1v1);
        QVERIFY(!view.duel().value("result").isValid());
        QCOMPARE(action(), QStringLiteral("showLive"));
    }

    void respawnExpiryAndRoundReset() {
        MatchStateView view;
        view.applyRuleset(RulesetId::Rmul2027_3v3);
        const auto now = std::chrono::steady_clock::now();
        robomaster2027::GameStatus game;
        game.set_current_round(1);
        game.set_current_stage(4);
        view.consumeDownlink(game, Team::Red, LogicalRole::Infantry, now);

        Wire::RobotDynamicStatus robot;
        robot.current_health = 0;
        view.consumeDownlink(robot, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(view.presentationRestriction().value("action").toString(), QStringLiteral("lockForDeath"));
        robot.current_health = 70;
        view.consumeDownlink(robot, Team::Red, LogicalRole::Infantry, now);
        QCOMPARE(view.invincibilityRemainingSec().toInt(), 30);
        view.consumeDownlink(robot, Team::Red, LogicalRole::Infantry, now + std::chrono::seconds(31));
        QCOMPARE(view.invincibilityRemainingSec().toInt(), 0);
        QVERIFY(view.weakened().toBool());

        game.set_current_round(2);
        game.set_current_stage(1);
        view.consumeDownlink(game, Team::Red, LogicalRole::Infantry, now + std::chrono::seconds(32));
        QVERIFY(!view.invincibilityRemainingSec().isValid());
        QVERIFY(!view.weakened().isValid());
    }
};

QTEST_GUILESS_MAIN(TestMatchStateView)
#include "test_match_state_view.moc"
