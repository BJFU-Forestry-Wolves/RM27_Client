#pragma once

#include "MapCoordinateMapper.h"
#include "network/ProtocolAdapter2027.h"

#include <QTimer>
#include <QVariantMap>

namespace RM {

class MatchStateView : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString rulesetId READ rulesetId NOTIFY changed)
    Q_PROPERTY(bool isRmul2027 READ isRmul2027 NOTIFY changed)
    Q_PROPERTY(bool isRmul3v3 READ isRmul3v3 NOTIFY changed)
    Q_PROPERTY(bool isRmul1v1 READ isRmul1v1 NOTIFY changed)
    Q_PROPERTY(int matchDurationSec READ matchDurationSec NOTIFY changed)
    Q_PROPERTY(QVariant remainingSec READ remainingSec NOTIFY changed)
    Q_PROPERTY(QVariantMap controlScore READ controlScore NOTIFY changed)
    Q_PROPERTY(QVariantList controlZones READ controlZones NOTIFY changed)
    Q_PROPERTY(QVariantMap heavyAssembly READ heavyAssembly NOTIFY changed)
    Q_PROPERTY(QVariantMap infantryPerformance READ infantryPerformance NOTIFY changed)
    Q_PROPERTY(QVariantMap sentryStatus READ sentryStatus NOTIFY changed)
    Q_PROPERTY(QVariantMap respawnStatus READ respawnStatus NOTIFY changed)
    Q_PROPERTY(QVariant invincibilityRemainingSec READ invincibilityRemainingSec NOTIFY changed)
    Q_PROPERTY(QVariant weakened READ weakened NOTIFY changed)
    Q_PROPERTY(QVariant defenseBonusPercent READ defenseBonusPercent NOTIFY changed)
    Q_PROPERTY(QVariant coolingMultiplier READ coolingMultiplier NOTIFY changed)
    Q_PROPERTY(QVariantMap duel READ duel NOTIFY changed)
    Q_PROPERTY(QVariantMap presentationRestriction READ presentationRestriction NOTIFY changed)
    Q_PROPERTY(QVariantMap transactionStatus READ transactionStatus NOTIFY changed)
    Q_PROPERTY(QVariantMap field READ field NOTIFY changed)
    Q_PROPERTY(QVariantMap position READ position NOTIFY changed)

public:
    explicit MatchStateView(QObject *parent = nullptr);
    RulesetId ruleset() const { return m_ruleset; }
    QString rulesetId() const;
    bool isRmul2027() const { return m_ruleset != RulesetId::Rmuc2026; }
    bool isRmul3v3() const { return m_ruleset == RulesetId::Rmul2027_3v3; }
    bool isRmul1v1() const { return m_ruleset == RulesetId::Rmul2027_1v1; }
    int matchDurationSec() const;
    QVariant remainingSec() const { return m_remaining; }
    QVariantMap controlScore() const;
    QVariantList controlZones() const;
    QVariantMap heavyAssembly() const;
    QVariantMap infantryPerformance() const;
    QVariantMap sentryStatus() const;
    QVariantMap respawnStatus() const { return m_respawnStatus; }
    QVariant invincibilityRemainingSec() const;
    QVariant weakened() const;
    QVariant defenseBonusPercent() const { return m_defense; }
    QVariant coolingMultiplier() const { return m_cooling; }
    QVariantMap duel() const;
    QVariantMap presentationRestriction() const;
    QVariantMap transactionStatus() const;
    QVariantMap field() const;
    QVariantMap position() const { return m_position; }

    void applyRuleset(RulesetId id);
    void consumeDownlink(const ProtocolAdapter2027::Downlink &msg, Team allyTeam,
                         LogicalRole selfRole, SampleTime now);
    void observeControlScore(const ControlScoreState &score);
    void observeControlZone(const ControlZoneState &zone);
    bool presentationBlocked() const;
    bool submitExchange(LogicalRole role, AmmoCaliber caliber, int rounds, SampleTime now);
    bool takeExchangeForPublish(AmmoCaliber caliber, int rounds);
    void setRefereeConnected(bool connected);
    void setOrdinaryStreamLost(bool lost);

signals:
    void changed();

private:
    void clearMatch();
    void expire(SampleTime now);
    RulesetId m_ruleset = RulesetId::Rmuc2026;
    MapCoordinateMapper m_mapper;
    std::array<std::optional<ControlZoneState>, 3> m_zones{};
    std::optional<int> m_redControl, m_blueControl;
    StateSample m_controlSample;
    ComebackGrants m_redGrants, m_blueGrants;
    std::optional<unsigned> m_round, m_stage, m_selfId;
    std::optional<bool> m_dead;
    QVariant m_remaining, m_balance, m_defense, m_cooling;
    QVariantMap m_infantry, m_sentry, m_duel, m_position, m_respawnStatus;
    HeavyAssemblyState m_heavy;
    QVariant m_heavyMaxHp, m_heavyModuleAuthorized;
    RespawnAndBuffState m_respawn;
    bool m_respawnObserved = false;
    PresentationRestrictionState m_restriction;
    std::optional<SampleTime> m_yellowUntil, m_heatUntil, m_defenseUntil, m_coolingUntil;
    SampleTime m_now{};
    QTimer m_expiryTimer;
    RmulTransactionTracker m_transaction;
    bool m_paused = false;
    bool m_refereeConnected = false;
    LogicalRole m_role = LogicalRole::Unknown;
    QVariant m_ammo;
    std::optional<SampleTime> m_supplyUntil, m_exchangeDeadline;
    std::uint64_t m_exchangeId = 0;
    std::optional<unsigned> m_exchangeRobotId;
    std::optional<AmmoExchangeRequest> m_exchangeToPublish;
    int m_exchangeBalance = 0, m_exchangeAmmo = 0;
    void confirmExchange();
};

} // namespace RM
