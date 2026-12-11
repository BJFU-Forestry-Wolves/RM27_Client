#pragma once

#include "RulesetProfile.h"

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace RM {

using SampleTime = std::chrono::steady_clock::time_point;
enum class StateSource { Unknown, RulesDefault, Referee, LocalPrediction };
enum class Team { None, Red, Blue };
enum class ControlZoneId { RedHighland, Center, BlueHighland };

struct StateSample {
    StateSource source = StateSource::Unknown;
    std::optional<SampleTime> sampledAt;
    bool valid = false;
    bool estimated = false;
};

struct ControlZoneState {
    ControlZoneId id;
    Team owner = Team::None;
    int redProgress = 0;
    int blueProgress = 0;
    bool redActive = false;
    bool blueActive = false;
    StateSample sample{StateSource::RulesDefault, {}, true, false};

    // 无人激活且存在中立残余进度时，等待权威同步。
    std::optional<ControlZoneState> estimateNextSecond(SampleTime time) const;
};

enum class GrantStatus { Unknown, NotReceived, Received };

struct ComebackGrants {
    GrantStatus at200 = GrantStatus::Unknown;
    GrantStatus at400 = GrantStatus::Unknown;
};

struct ComebackRates {
    int respawnReductionPercent = 0;
    int supplyHealingPercentPerSecond = 25;
};

struct ControlScoreState {
    int red = 600;
    int blue = 600;
    ComebackGrants redGrants;
    ComebackGrants blueGrants;
    StateSample sample{StateSource::RulesDefault, {}, true, false};

    int redLead() const;
    std::optional<ComebackRates> comebackRates(Team team) const;

    // 仅在三个区域归属均稳定且双方均未归零时估算。战亡数由调用方按结算周期去重。
    std::optional<ControlScoreState> estimateNextSecond(
        const std::array<ControlZoneState, 3> &before,
        const std::array<ControlZoneState, 3> &after, SampleTime time,
        int redDeaths = 0, int blueDeaths = 0) const;
};

enum class AssemblyPhase { Unknown, Unassembled, AssembledPendingFirstHit, Upgraded };
enum class TriState { Unknown, No, Yes };
enum class DamageShieldRisk {
    NoRecentShot, DeadForThreeSeconds, OfflineForThreeSeconds,
    AllowanceExceeded, ThirdShotAfterDeath, HighPacketLoss
};

struct HeavyDamageObservations {
    std::chrono::milliseconds timeSinceShot{0};
    std::chrono::milliseconds deadFor{0};
    std::chrono::milliseconds offlineFor{0};
    bool allowanceExceeded = false;
    unsigned shotsAfterDeath = 0;
    std::optional<double> packetLossPercent;
};

struct HeavyAssemblyState {
    AssemblyPhase phase = AssemblyPhase::Unknown;
    TriState canFire = TriState::Unknown;
    TriState shooterPowered = TriState::Unknown;
    TriState damageEffective = TriState::Unknown;

    void observeAssembly(TriState assembled);
    void confirmRecognizedFirstShot();
    std::optional<int> maxHp() const;
    static std::vector<DamageShieldRisk> damageShieldRisks(const HeavyDamageObservations &data);
};

enum class PresentationAction {
    ShowLive, RecoverOrdinaryStream, LockForDeath, BlockForHeat, ObscureYellowCard, BlockRedCard
};

struct PresentationRestrictionState {
    bool ordinaryStreamLost = false;
    bool heatStreamBlocked = false;
    bool yellowCard = false;
    bool redCard = false;
    bool deathLocked = false;
};

struct PresentationRestrictionPolicy {
    static PresentationAction action(const PresentationRestrictionState &state);
};

enum class AmmoCaliber { Mm17, Mm42 };
enum class TransactionStatus { Idle, AwaitingAuthority, Unresolved, Confirmed, Rejected };

struct AmmoExchangeContext {
    RulesetId ruleset;
    LogicalRole role;
    bool connected;
    bool inMatch;
    bool ownSupplyZoneActive;
    int authoritativeBalance;
};

struct AmmoExchangeRequest {
    // 本地意图 ID 在 tracker 生命周期内单调递增。
    std::uint64_t id;
    AmmoCaliber caliber;
    int rounds;
};

class RmulTransactionTracker {
public:
    std::optional<int> submit(const AmmoExchangeRequest &request, const AmmoExchangeContext &context);
    // 调用方必须已将权威结果与此意图关联。传输 ACK 和余额变化均不能确认。
    bool resolveAuthoritatively(std::uint64_t id, bool accepted);
    void timeout(std::uint64_t id);
    void disconnected();
    TransactionStatus status() const { return m_status; }

private:
    std::uint64_t m_lastSubmittedId = 0;
    TransactionStatus m_status = TransactionStatus::Idle;
};

enum class BuffCard { Highland, TunnelA, TunnelB, Other };

class RespawnAndBuffState {
public:
    // 每次确认复活事件调用一次。每个实例只跟踪同一机器人。
    void confirmRespawn(SampleTime time);
    void confirmOwnSupplyCard();
    bool weakened() const { return m_weakened; }
    std::chrono::milliseconds invincibilityRemaining(SampleTime time) const;

    // 用裁判卡片检测事件估算增益。高地最后一次检测后保持 2 秒。
    void observeBuffCard(BuffCard card, SampleTime time);
    int estimatedDefensePercent(SampleTime time) const;
    double estimatedCoolingMultiplier(SampleTime time) const;

private:
    bool m_weakened = false;
    std::optional<SampleTime> m_respawnAt;
    std::optional<SampleTime> m_highlandAt;
    std::optional<SampleTime> m_tunnelActivatedAt;
    std::optional<SampleTime> m_lastCardAt;
    BuffCard m_lastCard = BuffCard::Other;
};

} // namespace RM
