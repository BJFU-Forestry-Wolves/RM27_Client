#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>

#include "core/Rmul2027Models.h"

using namespace RM;
using namespace std::chrono_literals;

namespace {
void controlZones() {
    const SampleTime start{};
    ControlZoneState zone{ControlZoneId::Center};
    zone.redActive = true;
    for (int second = 1; second <= 5; ++second) {
        const auto time = start + second * 1s;
        const auto predicted = zone.estimateNextSecond(time);
        assert(predicted && predicted->redProgress == second && predicted->blueProgress == 0);
        assert(predicted->owner == (second == 5 ? Team::Red : Team::None));
        assert(predicted->sample.estimated && predicted->sample.sampledAt == time);
        assert(!predicted->estimateNextSecond(time + 1s));
        zone = *predicted;
        zone.sample = {StateSource::Referee, time, true, false};
    }

    const auto next = start + 6s;
    zone.blueActive = true;
    assert(zone.estimateNextSecond(next)->redProgress == 5);
    zone.redActive = false;
    const auto contested = zone.estimateNextSecond(next);
    assert(contested->owner == Team::Red && contested->redProgress == 4 && contested->blueProgress == 0);
    zone.redProgress = 1;
    const auto neutral = zone.estimateNextSecond(next);
    assert(neutral->owner == Team::None && neutral->blueProgress == 0);
    zone.blueActive = false;
    assert(zone.estimateNextSecond(next)->owner == Team::None);
    zone.owner = Team::None;
    assert(!zone.estimateNextSecond(next));
    zone.redProgress = 0;
    assert(zone.estimateNextSecond(next)->owner == Team::None);
}

void controlScores() {
    ControlScoreState score;
    assert(score.red == 600 && score.blue == 600);
    score.blueGrants.at200 = GrantStatus::Received;
    for (const auto [lead, reduction, healing] :
         std::array{std::array{199, 0, 25}, std::array{200, 33, 33},
                    std::array{399, 33, 33}, std::array{400, 50, 50},
                    std::array{199, 0, 25}}) {
        score.blue = 600 - lead;
        assert(score.redLead() == lead);
        const auto rates = score.comebackRates(Team::Blue);
        assert(rates && rates->respawnReductionPercent == reduction);
        assert(rates->supplyHealingPercentPerSecond == healing);
        assert(score.comebackRates(Team::Red)->respawnReductionPercent == 0);
        assert(score.blueGrants.at200 == GrantStatus::Received);
    }
    score.red = 200;
    score.blue = 600;
    assert(score.comebackRates(Team::Red)->respawnReductionPercent == 50);

    const auto next = SampleTime{} + 1s;
    const std::array before{ControlZoneState{ControlZoneId::RedHighland, Team::Red, 5},
                            ControlZoneState{ControlZoneId::Center, Team::Red, 5},
                            ControlZoneState{ControlZoneId::BlueHighland, Team::Blue, 0, 5}};
    auto after = before;
    for (auto &zone : after) {
        zone = *zone.estimateNextSecond(next);
    }
    const auto predicted = score.estimateNextSecond(before, after, next, 1, 0);
    assert(predicted && predicted->red == 189 && predicted->blue == 598 && predicted->sample.estimated);
    assert(score.red == 200 && score.blue == 600);
    after[0].owner = Team::None;
    assert(!score.estimateNextSecond(before, after, next));
}

void heavyAssembly() {
    HeavyAssemblyState heavy;
    assert(!heavy.maxHp());
    heavy.observeAssembly(TriState::No);
    heavy.confirmRecognizedFirstShot();
    assert(heavy.phase == AssemblyPhase::Unassembled && heavy.maxHp() == 100);
    heavy.observeAssembly(TriState::Yes);
    assert(heavy.phase == AssemblyPhase::AssembledPendingFirstHit && heavy.maxHp() == 100);
    heavy.shooterPowered = TriState::Yes;
    heavy.canFire = TriState::No;
    heavy.confirmRecognizedFirstShot();
    heavy.confirmRecognizedFirstShot();
    heavy.observeAssembly(TriState::Yes);
    assert(heavy.phase == AssemblyPhase::Upgraded && heavy.maxHp() == 450);
    assert(heavy.shooterPowered == TriState::Yes && heavy.canFire == TriState::No);
    assert(heavy.damageEffective == TriState::Unknown);
    assert(HeavyAssemblyState::damageShieldRisks({3999ms, 2999ms, 2999ms, false, 2, 4.99}).empty());
    assert(HeavyAssemblyState::damageShieldRisks({4s, 3s, 3s, true, 3, 5.0}).size() == 6);
}

void transactions() {
    RmulTransactionTracker tracker;
    AmmoExchangeContext context{RulesetId::Rmul2027_3v3, LogicalRole::Infantry, true, true, false, 20};
    const AmmoExchangeRequest request{1, AmmoCaliber::Mm17, 20};
    assert(!tracker.submit(request, context));
    context.ownSupplyZoneActive = true;
    context.inMatch = false;
    assert(!tracker.submit(request, context));
    context.inMatch = true;
    context.ruleset = RulesetId::Rmul2027_1v1;
    assert(!tracker.submit(request, context));
    context.ruleset = RulesetId::Rmul2027_3v3;
    context.role = LogicalRole::Sentry;
    assert(!tracker.submit(request, context));
    context.role = LogicalRole::Infantry;
    assert(!tracker.submit({1, AmmoCaliber::Mm17, 21}, context));
    assert(!tracker.submit({1, AmmoCaliber::Mm17, 30}, context));
    assert(tracker.submit(request, context) == 20 && context.authoritativeBalance == 20);
    assert(tracker.status() == TransactionStatus::AwaitingAuthority);
    assert(!tracker.submit(request, context) && !tracker.resolveAuthoritatively(2, true));
    tracker.disconnected();
    assert(tracker.status() == TransactionStatus::Unresolved);
    assert(!tracker.submit(request, context) && !tracker.submit({2, AmmoCaliber::Mm17, 10}, context));
    assert(tracker.resolveAuthoritatively(1, true));
    assert(!tracker.resolveAuthoritatively(1, true) && !tracker.submit(request, context));
    context.role = LogicalRole::Heavy;
    assert(!tracker.submit({2, AmmoCaliber::Mm17, 10}, context));
    assert(tracker.submit({2, AmmoCaliber::Mm42, 1}, context) == 10);
    tracker.timeout(2);
    assert(tracker.status() == TransactionStatus::Unresolved);
    assert(tracker.resolveAuthoritatively(2, false));
    assert(tracker.status() == TransactionStatus::Rejected);
}

void respawnAndBuffs() {
    const SampleTime start{};
    RespawnAndBuffState state;
    state.confirmRespawn(start);
    assert(state.weakened() && state.invincibilityRemaining(start + 29s) == 1s);
    assert(state.weakened() && state.invincibilityRemaining(start + 30s) == 0s);
    state.confirmOwnSupplyCard();
    assert(!state.weakened());
    state.confirmRespawn(start + 31s);
    state.confirmOwnSupplyCard();
    assert(!state.weakened() && state.invincibilityRemaining(start + 32s) == 0s);
    state.observeBuffCard(BuffCard::Highland, start + 33s);
    assert(state.estimatedDefensePercent(start + 34999ms) == 25);
    assert(state.estimatedDefensePercent(start + 35s) == 0);
    state.observeBuffCard(BuffCard::TunnelA, start + 36s);
    state.observeBuffCard(BuffCard::Other, start + 37s);
    state.observeBuffCard(BuffCard::TunnelB, start + 38s);
    assert(state.estimatedCoolingMultiplier(start + 38s) == 1.0);
    state.observeBuffCard(BuffCard::TunnelA, start + 42s);
    assert(state.estimatedCoolingMultiplier(start + 42s) == 1.0);
    state.observeBuffCard(BuffCard::TunnelB, start + 45s);
    assert(state.estimatedCoolingMultiplier(start + 104s) == 1.5);
    assert(state.estimatedCoolingMultiplier(start + 105s) == 1.0);
}

void presentation() {
    PresentationRestrictionState state;
    assert(PresentationRestrictionPolicy::action(state) == PresentationAction::ShowLive);
    state.ordinaryStreamLost = true;
    assert(PresentationRestrictionPolicy::action(state) == PresentationAction::RecoverOrdinaryStream);
    state.deathLocked = true;
    assert(PresentationRestrictionPolicy::action(state) == PresentationAction::LockForDeath);
    state.heatStreamBlocked = true;
    assert(PresentationRestrictionPolicy::action(state) == PresentationAction::BlockForHeat);
    state.yellowCard = true;
    assert(PresentationRestrictionPolicy::action(state) == PresentationAction::ObscureYellowCard);
    state.redCard = true;
    assert(PresentationRestrictionPolicy::action(state) == PresentationAction::BlockRedCard);
}
}

int main() {
    controlZones();
    controlScores();
    heavyAssembly();
    transactions();
    respawnAndBuffs();
    presentation();
}
