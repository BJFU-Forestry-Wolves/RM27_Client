#include "ui/ExchangeCommandPolicy.h"

#include <QtTest>

class TestExchangeCommandPolicy : public QObject {
  Q_OBJECT

private slots:
  void testRulesetExchangePolicy() {
    using RM::LogicalRole;
    using RM::RulesetId;
    using RM::ExchangeCommandPolicy::isValidRequest;
    const auto three = RulesetId::Rmul2027_3v3;
    QVERIFY(isValidRequest(three, LogicalRole::Infantry, 1, 10, true, 10));
    QVERIFY(isValidRequest(three, LogicalRole::Heavy, 2, 1, true, 10));
    QVERIFY(!isValidRequest(three, LogicalRole::Infantry, 1, 11, true, 100));
    QVERIFY(!isValidRequest(three, LogicalRole::Heavy, 1, 10, true, 100));
    QVERIFY(!isValidRequest(three, LogicalRole::Infantry, 2, 1, true, 100));
    QVERIFY(!isValidRequest(three, LogicalRole::Heavy, 2, 2, true, 19));
    QVERIFY(!isValidRequest(three, LogicalRole::Heavy, 2, 1, false, 10));
    QVERIFY(!isValidRequest(three, LogicalRole::Heavy, 6, 60, true, 1000));
    QVERIFY(!isValidRequest(three, LogicalRole::Sentry, 1, 10, true, 1000));
    QVERIFY(!isValidRequest(RulesetId::Rmul2027_1v1, LogicalRole::Infantry, 1, 10, true, 1000));
    QVERIFY(isValidRequest(RulesetId::Rmuc2026, LogicalRole::Unknown, 1, 100, false, 0));
  }

  void testProtocolFlagsAloneControlPanelAvailability() {
    QVERIFY(RM::ExchangeCommandPolicy::canOpenRemoteExchange(true, false));
    QVERIFY(RM::ExchangeCommandPolicy::canOpenRemoteExchange(false, true));
    QVERIFY(RM::ExchangeCommandPolicy::canOpenRemoteExchange(true, true));
    QVERIFY(!RM::ExchangeCommandPolicy::canOpenRemoteExchange(false, false));
  }

  void testRemoteAmmoPermissionDoesNotRequireOutOfCombatState() {
    // RobotDynamicStatus.can_remote_ammo 是协议给出的权威值。即使独立的
    // is_out_of_combat 字段为 false，操作页入口仍应保持可用。
    const bool canRemoteHeal = false;
    const bool canRemoteAmmo = true;
    QVERIFY(RM::ExchangeCommandPolicy::canOpenRemoteExchange(canRemoteHeal,
                                                              canRemoteAmmo));
  }

  void testAmmoRequestsRequireProtocolBatchSizes() {
    QVERIFY(RM::ExchangeCommandPolicy::isValidRequest(1, 100));
    QVERIFY(RM::ExchangeCommandPolicy::isValidRequest(1, 200));
    QVERIFY(RM::ExchangeCommandPolicy::isValidRequest(2, 10));
    QVERIFY(RM::ExchangeCommandPolicy::isValidRequest(2, 20));
    QVERIFY(!RM::ExchangeCommandPolicy::isValidRequest(1, 0));
    QVERIFY(!RM::ExchangeCommandPolicy::isValidRequest(1, 10));
    QVERIFY(!RM::ExchangeCommandPolicy::isValidRequest(1, 110));
    QVERIFY(!RM::ExchangeCommandPolicy::isValidRequest(2, 5));
  }

  void testRejectsUnknownOrInvalidExchangeRequests() {
    QVERIFY(RM::ExchangeCommandPolicy::isValidRequest(6, 60));
    QVERIFY(!RM::ExchangeCommandPolicy::isValidRequest(6, 101));
    QVERIFY(!RM::ExchangeCommandPolicy::isValidRequest(99, 10));
  }
};

QTEST_MAIN(TestExchangeCommandPolicy)
#include "test_exchange_command_policy.moc"
