#include "Rmul2027Models.h"

#include <algorithm>

namespace RM {
namespace {
using namespace std::chrono_literals;

StateSample prediction(SampleTime time) {
    return {StateSource::LocalPrediction, time, true, true};
}

bool canEstimate(const StateSample &sample, SampleTime time) {
    // 估算只推进一个采样周期，等待后续权威数据重新建立基准。
    return sample.valid && !sample.estimated &&
           (sample.sampledAt ? time - *sample.sampledAt == 1s
                             : sample.source == StateSource::RulesDefault);
}

bool validScore(int score) {
    return score >= 0 && score <= 600;
}

bool inWindow(std::optional<SampleTime> start, SampleTime time, std::chrono::seconds duration) {
    return start && time >= *start && time - *start < duration;
}
} // namespace

std::optional<ControlZoneState> ControlZoneState::estimateNextSecond(SampleTime time) const {
    if (!canEstimate(sample, time) || redProgress < 0 || redProgress > 5 ||
        blueProgress < 0 || blueProgress > 5 ||
        (owner == Team::Red && redProgress == 0) ||
        (owner == Team::Blue && blueProgress == 0)) {
        return std::nullopt;
    }
    ControlZoneState next = *this;
    next.sample = prediction(time);
    if (redActive != blueActive) {
        int &own = redActive ? next.redProgress : next.blueProgress;
        int &opponent = redActive ? next.blueProgress : next.redProgress;
        if (opponent > 0) {
            --opponent;
        } else {
            own = std::min(5, own + 1);
            if (own == 5) {
                next.owner = redActive ? Team::Red : Team::Blue;
            }
        }
    } else if (!redActive) {
        if (owner == Team::None && (redProgress > 0 || blueProgress > 0)) {
            return std::nullopt;
        }
        next.redProgress = std::max(0, redProgress - 1);
        next.blueProgress = std::max(0, blueProgress - 1);
    }
    if ((next.owner == Team::Red && next.redProgress == 0) ||
        (next.owner == Team::Blue && next.blueProgress == 0)) {
        next.owner = Team::None;
    }
    return next;
}

int ControlScoreState::redLead() const {
    return std::clamp(red, 0, 600) - std::clamp(blue, 0, 600);
}

std::optional<ComebackRates> ControlScoreState::comebackRates(Team team) const {
    if (!sample.valid || !validScore(red) || !validScore(blue) || team == Team::None) {
        return std::nullopt;
    }
    const int deficit = team == Team::Red ? -redLead() : redLead();
    if (deficit >= 400) {
        return ComebackRates{50, 50};
    }
    if (deficit >= 200) {
        return ComebackRates{33, 33};
    }
    return ComebackRates{};
}

std::optional<ControlScoreState> ControlScoreState::estimateNextSecond(
    const std::array<ControlZoneState, 3> &before,
    const std::array<ControlZoneState, 3> &after, SampleTime time,
    int redDeaths, int blueDeaths) const {
    if (!canEstimate(sample, time) || !validScore(red) || !validScore(blue) ||
        redDeaths < 0 || blueDeaths < 0 || redDeaths > red / 10 || blueDeaths > blue / 10) {
        return std::nullopt;
    }
    ControlScoreState next = *this;
    next.red -= 10 * redDeaths;
    next.blue -= 10 * blueDeaths;
    for (std::size_t i = 0; i < before.size(); ++i) {
        if (before[i].id != static_cast<ControlZoneId>(i) || before[i].id != after[i].id ||
            !canEstimate(before[i].sample, time) || !after[i].sample.valid ||
            after[i].sample.sampledAt != time || before[i].owner != after[i].owner) {
            return std::nullopt;
        }
        next.red -= after[i].owner == Team::Blue ? 1 : 0;
        next.blue -= after[i].owner == Team::Red ? 1 : 0;
    }
    if (next.red <= 0 || next.blue <= 0) {
        return std::nullopt;
    }
    next.sample = prediction(time);
    return next;
}

void HeavyAssemblyState::observeAssembly(TriState assembled) {
    if (assembled == TriState::Unknown) {
        phase = AssemblyPhase::Unknown;
    } else if (assembled == TriState::No) {
        phase = AssemblyPhase::Unassembled;
    } else if (phase != AssemblyPhase::Upgraded) {
        phase = AssemblyPhase::AssembledPendingFirstHit;
    }
}

void HeavyAssemblyState::confirmRecognizedFirstShot() {
    if (phase == AssemblyPhase::AssembledPendingFirstHit) {
        phase = AssemblyPhase::Upgraded;
    }
}

std::optional<int> HeavyAssemblyState::maxHp() const {
    const auto *heavy = rulesetProfile(RulesetId::Rmul2027_3v3).role(LogicalRole::Heavy);
    switch (phase) {
    case AssemblyPhase::Unassembled:
    case AssemblyPhase::AssembledPendingFirstHit:
        return heavy->chassis.front().hp;
    case AssemblyPhase::Upgraded:
        return heavy->upgradedChassis->hp;
    case AssemblyPhase::Unknown:
        return std::nullopt;
    }
    return std::nullopt;
}

std::vector<DamageShieldRisk> HeavyAssemblyState::damageShieldRisks(const HeavyDamageObservations &data) {
    std::vector<DamageShieldRisk> risks;
    if (data.timeSinceShot >= 4s) {
        risks.push_back(DamageShieldRisk::NoRecentShot);
    }
    if (data.deadFor >= 3s) {
        risks.push_back(DamageShieldRisk::DeadForThreeSeconds);
    }
    if (data.offlineFor >= 3s) {
        risks.push_back(DamageShieldRisk::OfflineForThreeSeconds);
    }
    if (data.allowanceExceeded) {
        risks.push_back(DamageShieldRisk::AllowanceExceeded);
    }
    if (data.shotsAfterDeath >= 3) {
        risks.push_back(DamageShieldRisk::ThirdShotAfterDeath);
    }
    if (data.packetLossPercent && *data.packetLossPercent >= 5.0) {
        risks.push_back(DamageShieldRisk::HighPacketLoss);
    }
    return risks;
}

PresentationAction PresentationRestrictionPolicy::action(const PresentationRestrictionState &state) {
    if (state.redCard) return PresentationAction::BlockRedCard;
    if (state.yellowCard) return PresentationAction::ObscureYellowCard;
    if (state.heatStreamBlocked) return PresentationAction::BlockForHeat;
    if (state.deathLocked) return PresentationAction::LockForDeath;
    if (state.ordinaryStreamLost) return PresentationAction::RecoverOrdinaryStream;
    return PresentationAction::ShowLive;
}

std::optional<int> RmulTransactionTracker::submit(const AmmoExchangeRequest &request,
                                                  const AmmoExchangeContext &context) {
    if (request.id <= m_lastSubmittedId || m_status == TransactionStatus::AwaitingAuthority ||
        m_status == TransactionStatus::Unresolved || context.ruleset != RulesetId::Rmul2027_3v3 ||
        !context.connected || !context.inMatch || !context.ownSupplyZoneActive) {
        return std::nullopt;
    }
    const auto &profile = rulesetProfile(context.ruleset);
    const auto *role = profile.role(context.role);
    if (!role || !role->supplyAmmoExchange ||
        (context.role == LogicalRole::Heavy && request.caliber != AmmoCaliber::Mm42) ||
        (context.role == LogicalRole::Infantry && request.caliber != AmmoCaliber::Mm17)) {
        return std::nullopt;
    }
    const auto &price = request.caliber == AmmoCaliber::Mm17 ? *profile.ammo17mm : *profile.ammo42mm;
    if (request.rounds <= 0 || request.rounds % price.rounds != 0 ||
        request.rounds / price.rounds > context.authoritativeBalance / price.coins) {
        return std::nullopt;
    }
    m_lastSubmittedId = request.id;
    m_status = TransactionStatus::AwaitingAuthority;
    return request.rounds / price.rounds * price.coins;
}

bool RmulTransactionTracker::resolveAuthoritatively(std::uint64_t id, bool accepted) {
    if (id != m_lastSubmittedId ||
        (m_status != TransactionStatus::AwaitingAuthority && m_status != TransactionStatus::Unresolved)) {
        return false;
    }
    m_status = accepted ? TransactionStatus::Confirmed : TransactionStatus::Rejected;
    return true;
}

void RmulTransactionTracker::timeout(std::uint64_t id) {
    if (id == m_lastSubmittedId && m_status == TransactionStatus::AwaitingAuthority) {
        m_status = TransactionStatus::Unresolved;
    }
}

void RmulTransactionTracker::disconnected() {
    timeout(m_lastSubmittedId);
}

void RespawnAndBuffState::confirmRespawn(SampleTime time) {
    m_respawnAt = time;
    m_weakened = true;
}

void RespawnAndBuffState::confirmOwnSupplyCard() {
    m_respawnAt.reset();
    m_weakened = false;
}

std::chrono::milliseconds RespawnAndBuffState::invincibilityRemaining(SampleTime time) const {
    if (!inWindow(m_respawnAt, time, 30s)) {
        return 0ms;
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(30s - (time - *m_respawnAt));
}

void RespawnAndBuffState::observeBuffCard(BuffCard card, SampleTime time) {
    if (m_lastCardAt && time <= *m_lastCardAt) {
        return;
    }
    if (card == BuffCard::Highland) {
        m_highlandAt = time;
    }
    const bool tunnelPair = (card == BuffCard::TunnelA && m_lastCard == BuffCard::TunnelB) ||
                            (card == BuffCard::TunnelB && m_lastCard == BuffCard::TunnelA);
    if (tunnelPair && m_lastCardAt && time - *m_lastCardAt <= 3s) {
        m_tunnelActivatedAt = time;
        m_lastCard = BuffCard::Other;
    } else {
        m_lastCard = card;
    }
    m_lastCardAt = time;
}

int RespawnAndBuffState::estimatedDefensePercent(SampleTime time) const {
    return inWindow(m_highlandAt, time, 2s) ? 25 : 0;
}

double RespawnAndBuffState::estimatedCoolingMultiplier(SampleTime time) const {
    return inWindow(m_tunnelActivatedAt, time, 60s) ? 1.5 : 1.0;
}

} // namespace RM
