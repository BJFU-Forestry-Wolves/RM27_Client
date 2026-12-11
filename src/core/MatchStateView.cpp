#include "MatchStateView.h"

#include <algorithm>
#include <limits>
#include <type_traits>

namespace RM {
namespace {
template <typename T>
QVariant value(const std::optional<T> &sample) {
    return sample ? QVariant::fromValue(*sample) : QVariant{};
}

QVariant tristate(TriState state) {
    return state == TriState::Unknown ? QVariant{} : QVariant(state == TriState::Yes);
}

QVariant grantStatus(GrantStatus status) {
    return status == GrantStatus::Unknown ? QVariant{} : QVariant(status == GrantStatus::Received);
}

std::optional<int> score(const std::optional<std::uint32_t> &sample) {
    if (sample && *sample <= 600)
        return static_cast<int>(*sample);
    return {};
}
}

MatchStateView::MatchStateView(QObject *parent) : QObject(parent) {
    m_expiryTimer.setInterval(250);
    connect(&m_expiryTimer, &QTimer::timeout, this, [this] {
        expire(std::chrono::steady_clock::now());
        emit changed();
    });
}

QString MatchStateView::rulesetId() const {
    const auto id = toString(m_ruleset);
    return QString::fromLatin1(id.data(), id.size());
}

int MatchStateView::matchDurationSec() const {
    return rulesetProfile(m_ruleset).durations.match;
}

QVariantMap MatchStateView::field() const {
    return {{QStringLiteral("width"), m_mapper.battlefieldWidth()},
            {QStringLiteral("height"), m_mapper.battlefieldHeight()}};
}

QVariantMap MatchStateView::controlScore() const {
    if (!isRmul3v3())
        return {};
    const bool valid = m_controlSample.valid && m_redControl && m_blueControl;
    ControlScoreState data;
    if (valid) {
        data.red = *m_redControl;
        data.blue = *m_blueControl;
    }
    QVariantMap result{
        {"red", value(m_redControl)}, {"blue", value(m_blueControl)},
        {"redLead", valid ? QVariant(data.redLead()) : QVariant{}},
        {"valid", valid}, {"estimated", valid && m_controlSample.estimated}, {"initial", 600}
    };
    for (const auto team : {Team::Red, Team::Blue}) {
        const auto rates = valid ? data.comebackRates(team) : std::nullopt;
        const auto &grants = team == Team::Red ? m_redGrants : m_blueGrants;
        result.insert(team == Team::Red ? "redComeback" : "blueComeback",
                      QVariantMap{
                          {"respawnReductionPercent", rates ? QVariant(rates->respawnReductionPercent) : QVariant{}},
                          {"supplyHealingPercentPerSecond", rates ? QVariant(rates->supplyHealingPercentPerSecond) : QVariant{}},
                          {"goldGrant200", grantStatus(grants.at200)}, {"goldGrant400", grantStatus(grants.at400)}
                      });
    }
    return result;
}

QVariantList MatchStateView::controlZones() const {
    if (!isRmul3v3())
        return {};
    const char *ids[] = {"RedHighland", "Center", "BlueHighland"};
    QVariantList result;
    for (size_t i = 0; i < m_zones.size(); ++i) {
        const auto &zone = m_zones[i];
        const bool valid = zone && zone->sample.valid;
        result.append(QVariantMap{
            {"id", QString::fromLatin1(ids[i])}, {"valid", valid},
            {"estimated", valid && zone->sample.estimated},
            {"owner", valid ? QVariant(static_cast<int>(zone->owner)) : QVariant{}},
            {"redProgress", valid ? QVariant(zone->redProgress) : QVariant{}},
            {"blueProgress", valid ? QVariant(zone->blueProgress) : QVariant{}}
        });
    }
    return result;
}

QVariantMap MatchStateView::heavyAssembly() const {
    if (!isRmul3v3())
        return {};
    const QString phases[] = {tr("未知"), tr("未装配"), tr("已装配，待裁判确认首发"), tr("已升级")};
    const int phase = static_cast<int>(m_heavy.phase);
    return {{"phase", phases[phase]}, {"phaseId", phase},
            {"moduleAuthorized", m_heavyModuleAuthorized},
            {"phaseEstimated", m_heavyModuleAuthorized.isValid() &&
                m_heavy.phase != AssemblyPhase::Upgraded},
            {"maxHp", m_heavyMaxHp.isValid() ? m_heavyMaxHp : value(m_heavy.maxHp())},
            {"canFire", tristate(m_heavy.canFire)}, {"shooterPowered", tristate(m_heavy.shooterPowered)},
            {"damageEffective", tristate(m_heavy.damageEffective)}, {"shieldRisks", QVariantList{}},
            {"shieldRisksKnown", false}};
}

QVariantMap MatchStateView::sentryStatus() const {
    if (!isRmul3v3())
        return {};
    auto result = m_sentry;
    const auto &role = *rulesetProfile(m_ruleset).role(LogicalRole::Sentry);
    result.insert("maxHp", role.chassis.front().hp);
    result.insert("initialAmmo", value(role.initialAmmo));
    result.insert("autonomous", true);
    result.insert("readOnly", !role.manualControl);
    return result;
}

QVariant MatchStateView::invincibilityRemainingSec() const {
    if (!m_respawnObserved)
        return {};
    return static_cast<int>((m_respawn.invincibilityRemaining(m_now).count() + 999) / 1000);
}

QVariant MatchStateView::weakened() const {
    return m_respawnObserved ? QVariant(m_respawn.weakened()) : QVariant{};
}

QVariantMap MatchStateView::duel() const {
    if (!isRmul1v1())
        return {};
    auto result = m_duel;
    const auto &role = *rulesetProfile(m_ruleset).role(LogicalRole::Infantry);
    result.insert("maxHp", role.chassis.front().hp);
    result.insert("initialAmmo", value(role.initialAmmo));
    result.insert("heatLimit", role.launcher.front().heatLimit);
    result.insert("coolingPerSecond", role.launcher.front().coolingPerSecond);
    result.insert("damageHealingPercent", role.damageHealingPercent);
    return result;
}

QVariantMap MatchStateView::infantryPerformance() const {
    if (!isRmul3v3() || m_role != LogicalRole::Infantry)
        return {};
    auto result = m_infantry;
    result.insert("editable", m_refereeConnected && m_stage == 1u && !m_paused);
    return result;
}

QVariantMap MatchStateView::presentationRestriction() const {
    if (!isRmul2027())
        return {};
    const auto secondsLeft = [this](std::optional<SampleTime> until) -> QVariant {
        return until ? QVariant(static_cast<int>(std::chrono::ceil<std::chrono::seconds>(
            *until - m_now).count())) : QVariant{};
    };
    switch (PresentationRestrictionPolicy::action(m_restriction)) {
    case PresentationAction::RecoverOrdinaryStream:
        return {{"action", "recoverOrdinaryStream"}, {"reason", tr("普通图传断流")}};
    case PresentationAction::LockForDeath:
        return {{"action", "lockForDeath"}, {"reason", tr("战亡锁定")},
                {"remainingSec", m_respawnStatus.value("remainingSec")}};
    case PresentationAction::BlockForHeat:
        return {{"action", "blockForHeat"}, {"reason", tr("热量超限")}, {"remainingSec", secondsLeft(m_heatUntil)}};
    case PresentationAction::ObscureYellowCard:
        return {{"action", "obscureYellowCard"}, {"reason", tr("黄牌遮挡")}, {"remainingSec", secondsLeft(m_yellowUntil)}};
    case PresentationAction::BlockRedCard:
        return {{"action", "blockRedCard"}, {"reason", tr("红牌遮挡")}};
    case PresentationAction::ShowLive:
        return {{"action", "showLive"}, {"reason", QString{}}};
    }
    return {};
}

QVariantMap MatchStateView::transactionStatus() const {
    const char *names[] = {"idle", "awaitingAuthority", "unresolved", "confirmed", "rejected"};
    return {{"state", QString::fromLatin1(names[static_cast<int>(m_transaction.status())])},
            {"balance", m_balance}, {"supplyZoneActive", bool(m_supplyUntil) && m_dead != true},
            {"connected", m_refereeConnected}, {"inMatch", m_stage == 4u && !m_paused},
            {"caliber", m_role == LogicalRole::Heavy ? 42 : m_role == LogicalRole::Infantry ? 17 : 0},
            {"ammoKnown", m_ammo.isValid()}};
}

bool MatchStateView::presentationBlocked() const {
    const auto action = PresentationRestrictionPolicy::action(m_restriction);
    return isRmul2027() && action != PresentationAction::ShowLive &&
           action != PresentationAction::RecoverOrdinaryStream;
}

bool MatchStateView::submitExchange(LogicalRole role, AmmoCaliber caliber, int rounds, SampleTime now) {
    expire(now);
    const auto id = m_exchangeId + 1;
    bool balanceKnown = false, ammoKnown = false;
    const int balance = m_balance.toInt(&balanceKnown);
    const int ammo = m_ammo.toInt(&ammoKnown);
    if (!balanceKnown || !ammoKnown || ammo < 0 || rounds <= 0 ||
        rounds > std::numeric_limits<int>::max() - ammo)
        return false;
    const auto cost = m_transaction.submit({id, caliber, rounds},
        {m_ruleset, role, m_refereeConnected, m_stage == 4u && !m_paused,
         bool(m_supplyUntil) && m_dead != true, balance});
    if (!cost)
        return false;
    m_exchangeId = id;
    m_exchangeRobotId = m_selfId;
    m_exchangeToPublish = AmmoExchangeRequest{id, caliber, rounds};
    m_exchangeBalance = balance - *cost;
    m_exchangeAmmo = ammo + rounds;
    m_exchangeDeadline = now + std::chrono::seconds(3);
    expire(now);
    emit changed();
    return true;
}

bool MatchStateView::takeExchangeForPublish(AmmoCaliber caliber, int rounds) {
    if (!m_refereeConnected || m_stage != 4u || m_paused || !m_supplyUntil || m_dead == true ||
        m_transaction.status() != TransactionStatus::AwaitingAuthority ||
        !m_exchangeToPublish || m_exchangeToPublish->caliber != caliber ||
        m_exchangeToPublish->rounds != rounds)
        return false;
    m_exchangeToPublish.reset();
    return true;
}

void MatchStateView::confirmExchange() {
    if (m_refereeConnected && !m_exchangeToPublish && m_exchangeRobotId == m_selfId &&
        m_balance.isValid() && m_ammo.isValid() &&
        m_balance.toLongLong() == m_exchangeBalance && m_ammo.toLongLong() >= m_exchangeAmmo &&
        m_transaction.resolveAuthoritatively(m_exchangeId, true))
        m_exchangeDeadline.reset();
}

void MatchStateView::setRefereeConnected(bool connected) {
    m_refereeConnected = connected;
    if (!connected) {
        m_stage.reset();
        m_remaining.clear();
        m_supplyUntil.reset();
        m_balance.clear();
        m_ammo.clear();
        m_transaction.disconnected();
        m_exchangeToPublish.reset();
        m_exchangeDeadline.reset();
    }
    emit changed();
}

void MatchStateView::applyRuleset(RulesetId id) {
    m_ruleset = id;
    m_role = LogicalRole::Unknown;
    m_mapper.applyRuleset(rulesetProfile(id));
    clearMatch();
    emit changed();
}

void MatchStateView::clearMatch() {
    m_round.reset();
    m_stage.reset();
    m_selfId.reset();
    m_paused = false;
    m_ammo.clear();
    m_supplyUntil.reset();
    m_exchangeDeadline.reset();
    m_exchangeToPublish.reset();
    m_dead.reset();
    m_redControl.reset();
    m_blueControl.reset();
    m_controlSample = {};
    m_redGrants = m_blueGrants = ComebackGrants{};
    m_zones = {};
    m_remaining = m_balance = m_defense = m_cooling = QVariant{};
    m_heavyMaxHp = m_heavyModuleAuthorized = QVariant{};
    m_infantry.clear();
    m_sentry.clear();
    m_duel.clear();
    m_position.clear();
    m_respawnStatus.clear();
    m_heavy = {};
    m_respawn = {};
    m_respawnObserved = false;
    m_restriction = {};
    m_yellowUntil.reset();
    m_heatUntil.reset();
    m_defenseUntil.reset();
    m_coolingUntil.reset();
    m_expiryTimer.stop();
    m_transaction = {};
}

void MatchStateView::observeControlScore(const ControlScoreState &sample) {
    if (!isRmul3v3() || !sample.sample.valid || sample.red < 0 || sample.red > 600 ||
        sample.blue < 0 || sample.blue > 600 ||
        m_controlSample.sampledAt > sample.sample.sampledAt)
        return;
    m_redControl = sample.red;
    m_blueControl = sample.blue;
    m_controlSample = sample.sample;
    m_redGrants = sample.redGrants;
    m_blueGrants = sample.blueGrants;
    emit changed();
}

void MatchStateView::observeControlZone(const ControlZoneState &zone) {
    const auto i = static_cast<size_t>(zone.id);
    if (!isRmul3v3() || i >= m_zones.size() ||
        zone.redProgress < 0 || zone.redProgress > 5 ||
        zone.blueProgress < 0 || zone.blueProgress > 5)
        return;
    if (m_zones[i] && m_zones[i]->sample.sampledAt > zone.sample.sampledAt)
        return;
    m_zones[i] = zone;
    emit changed();
}

void MatchStateView::setOrdinaryStreamLost(bool lost) {
    if (m_restriction.ordinaryStreamLost == lost)
        return;
    m_restriction.ordinaryStreamLost = lost;
    emit changed();
}

void MatchStateView::expire(SampleTime now) {
    m_now = now;
    const auto clearExpired = [now](std::optional<SampleTime> &until) {
        if (!until || now < *until)
            return false;
        until.reset();
        return true;
    };
    if (clearExpired(m_yellowUntil))
        m_restriction.yellowCard = false;
    if (clearExpired(m_heatUntil))
        m_restriction.heatStreamBlocked = false;
    if (clearExpired(m_defenseUntil))
        m_defense.clear();
    if (clearExpired(m_coolingUntil))
        m_cooling.clear();
    clearExpired(m_supplyUntil);
    if (clearExpired(m_exchangeDeadline)) {
        m_exchangeToPublish.reset();
        m_transaction.timeout(m_exchangeId);
    }
    const bool hasExpiry = m_supplyUntil || m_exchangeDeadline || m_yellowUntil || m_heatUntil || m_defenseUntil ||
                           m_coolingUntil || invincibilityRemainingSec().toInt() > 0;
    if (hasExpiry && !m_expiryTimer.isActive())
        m_expiryTimer.start();
    else if (!hasExpiry)
        m_expiryTimer.stop();
}

void MatchStateView::consumeDownlink(const ProtocolAdapter2027::Downlink &msg,
                                     Team ally, LogicalRole role, SampleTime now) {
    using namespace ProtocolAdapter2027;
    if (!isRmul2027())
        return;
    expire(now);
    m_role = role;
    const auto alive = [this, now](bool dead) {
        if (isRmul3v3() && m_dead == true && !dead) {
            m_respawn.confirmRespawn(now);
            m_respawnObserved = true;
        }
        if (dead)
            m_supplyUntil.reset();
        m_dead = dead;
        m_restriction.deathLocked = dead;
    };
    std::visit([&](const auto &data) {
        using T = std::decay_t<decltype(data)>;
        if constexpr (std::is_same_v<T, robomaster2027::GameStatus>) {
            if ((data.has_current_round() && m_round && *m_round != data.current_round()) ||
                (data.has_current_stage() && m_stage && *m_stage >= 4 && data.current_stage() < 3))
                clearMatch();
            if (data.has_is_paused())
                m_paused = data.is_paused();
            if (data.has_current_round())
                m_round = data.current_round();
            if (data.has_current_stage())
                m_stage = data.current_stage();
            if (data.has_stage_countdown_sec() && m_stage && (*m_stage == 3 || *m_stage == 4))
                m_remaining = std::max(0, data.stage_countdown_sec());
            else if (data.has_current_stage())
                m_remaining.clear();
            if (isRmul1v1() && m_stage == 5u) {
                if (data.has_game_result() && data.game_result() <= 2)
                    m_duel.insert("result", data.game_result());
                if (data.has_end_reason() && data.end_reason() >= 1 && data.end_reason() <= 7)
                    m_duel.insert("endReason", data.end_reason());
            }
        } else if constexpr (std::is_same_v<T, GlobalUnitStatus>) {
            if (isRmul3v3() && ally != Team::None) {
                const bool red = ally == Team::Red;
                m_redControl = score(red ? data.total_CP_ally : data.total_CP_enemy);
                m_blueControl = score(red ? data.total_CP_enemy : data.total_CP_ally);
                m_controlSample = {StateSource::Referee, now, bool(m_redControl && m_blueControl), false};
            }
            for (const auto &slot : data.robotHealth) {
                if (isRmul3v3() && slot.robotId == (ally == Team::Red ? 7 : 107) && ally != Team::None)
                    m_sentry.insert("hp", value(slot.health));
                if (isRmul1v1() && (slot.robotId == 3 || slot.robotId == 103))
                    m_duel.insert(slot.robotId == 3 ? "redHp" : "blueHp", value(slot.health));
            }
        } else if constexpr (std::is_same_v<T, robomaster2027::GlobalLogisticsStatus>) {
            m_balance = data.has_remaining_economy() ? QVariant(data.remaining_economy()) : QVariant{};
        } else if constexpr (std::is_same_v<T, robomaster2027::RobotStaticStatus>) {
            if (data.has_robot_id()) {
                if (m_selfId && *m_selfId != data.robot_id()) {
                    m_transaction.disconnected();
                    m_exchangeToPublish.reset();
                    m_supplyUntil.reset();
                    m_ammo.clear();
                }
                m_selfId = data.robot_id();
            }
            if (data.has_alive_state() && (data.alive_state() == 1 || data.alive_state() == 2))
                alive(data.alive_state() == 2);
            if (isRmul3v3() && role == LogicalRole::Heavy && data.has_max_health()) {
                m_heavyMaxHp = data.max_health();
                const auto &profile = *rulesetProfile(m_ruleset).role(role);
                if (data.max_health() == static_cast<unsigned>(profile.upgradedChassis->hp)) {
                    m_heavy.observeAssembly(TriState::Yes);
                    m_heavy.confirmRecognizedFirstShot();
                }
            }
        } else if constexpr (std::is_same_v<T, RobotRespawnStatus>) {
            if (isRmul3v3()) {
                QVariant remaining;
                if (data.is_pending_respawn == true && data.total_respawn_progress &&
                    data.current_respawn_progress)
                    remaining = *data.total_respawn_progress > *data.current_respawn_progress
                        ? *data.total_respawn_progress - *data.current_respawn_progress : 0u;
                m_respawnStatus = {
                    {"remainingSec", remaining},
                    {"pending", value(data.is_pending_respawn)},
                    {"totalProgress", value(data.total_respawn_progress)},
                    {"currentProgress", value(data.current_respawn_progress)},
                    {"freeEligible", value(data.can_free_respawn)},
                    {"goldCost", value(data.gold_cost_for_respawn)},
                    {"paidEligible", value(data.can_pay_for_respawn)}
                };
            }
        } else if constexpr (std::is_same_v<T, RobotDynamicStatus>) {
            m_ammo = value(data.remaining_ammo);
            if (data.current_health)
                alive(*data.current_health == 0);
            if (isRmul1v1()) {
                if (ally != Team::None && data.current_health)
                    m_duel.insert(ally == Team::Red ? "redHp" : "blueHp", value(data.current_health));
                m_duel.insert("remainingAmmo", value(data.remaining_ammo));
                m_duel.insert("heat", value(data.current_heat));
            }
        } else if constexpr (std::is_same_v<T, RobotModuleStatus>) {
            if (isRmul3v3() && role == LogicalRole::Heavy && data.modular42mmAuthorized) {
                m_heavyModuleAuthorized = *data.modular42mmAuthorized;
                m_heavy.observeAssembly(*data.modular42mmAuthorized ? TriState::Yes : TriState::No);
            }
        } else if constexpr (std::is_same_v<T, RobotPerformanceSelectionSync>) {
            if (isRmul3v3() && role == LogicalRole::Infantry) {
                if (data.chassis)
                    m_infantry.insert("chassis", value(data.chassis));
                if (data.shooter)
                    m_infantry.insert("shooter", value(data.shooter));
            }
        } else if constexpr (std::is_same_v<T, SentryStatusSync>) {
            if (isRmul3v3()) {
                m_sentry.insert("posture", value(data.posture_id));
                m_sentry.insert("weakened", value(data.is_weakened));
                m_sentry.insert("powered", value(data.is_powered));
            }
        } else if constexpr (std::is_same_v<T, Buff>) {
            if (!isRmul3v3() || !m_selfId || data.robot_id != m_selfId ||
                !data.buff_level || !data.buff_left_time)
                return;
            const auto until = now + std::chrono::seconds(*data.buff_left_time);
            if (data.buff_type == 6u) {
                if (*data.buff_level > 0 && *data.buff_left_time > 0 && m_dead != true) {
                    m_supplyUntil = until;
                    m_respawn.confirmOwnSupplyCard();
                } else {
                    m_supplyUntil.reset();
                }
            }
            if (data.buff_type == 2u) {
                m_defense = *data.buff_level;
                m_defenseUntil = until;
            }
            if (data.buff_type == 3u && role == LogicalRole::Infantry) {
                const int index = m_infantry.value("shooter").toInt();
                const auto &launcher = rulesetProfile(m_ruleset).role(role)->launcher;
                if (index == 1 || index == 2) {
                    m_cooling = 1.0 + static_cast<double>(*data.buff_level) / launcher[index - 1].coolingPerSecond;
                    m_coolingUntil = until;
                }
            }
        } else if constexpr (std::is_same_v<T, PenaltyInfo>) {
            const auto until = data.penalty_effect_sec
                ? std::optional(now + std::chrono::seconds(*data.penalty_effect_sec)) : std::nullopt;
            if (data.penalty_type == 1u || data.penalty_type == 2u) {
                m_restriction.yellowCard = true;
                m_yellowUntil = until;
            } else if (data.penalty_type == 3u) {
                m_restriction.redCard = true;
            } else if (data.penalty_type == 5u) {
                m_restriction.heatStreamBlocked = data.penalty_effect_sec != 0u;
                m_heatUntil = until;
            }
        } else if constexpr (std::is_same_v<T, robomaster2027::RobotPosition>) {
            m_position.clear();
            if (data.has_x() && data.has_y() &&
                (!data.has_robot_id() || data.robot_id() == m_selfId) &&
                data.x() >= 0 && data.x() <= m_mapper.battlefieldWidth() &&
                data.y() >= 0 && data.y() <= m_mapper.battlefieldHeight()) {
                const auto point = m_mapper.battlefieldToNormalized(data.x(), data.y());
                m_position = {{"x", point.x()}, {"y", point.y()}};
            }
        }
    }, msg);
    confirmExchange();
    expire(now);
    emit changed();
}

} // namespace RM
