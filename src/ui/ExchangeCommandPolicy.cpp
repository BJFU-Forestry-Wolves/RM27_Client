#include "ExchangeCommandPolicy.h"

namespace RM::ExchangeCommandPolicy {

bool canOpenRemoteExchange(bool canRemoteHeal, bool canRemoteAmmo) {
  return canRemoteHeal || canRemoteAmmo;
}

bool isValidRequest(int commandType, int param) {
  switch (commandType) {
  case kExchange17mmCommand:
    return param > 0 && param % 100 == 0;
  case kExchange42mmCommand:
    return param > 0 && param % 10 == 0;
  case kRemoteHealCommand:
    return param > 0 && param <= 100;
  default:
    return false;
  }
}

bool isValidRequest(RulesetId ruleset, LogicalRole role, int commandType, int param,
                    bool supplyZoneActive, int balance) {
  if (ruleset == RulesetId::Rmuc2026)
    return isValidRequest(commandType, param);
  const auto &profile = rulesetProfile(ruleset);
  const auto *robot = profile.role(role);
  if (!robot || !robot->supplyAmmoExchange || !supplyZoneActive || balance < 0)
    return false;

  if ((commandType == kExchange17mmCommand && role != LogicalRole::Infantry) ||
      (commandType == kExchange42mmCommand && role != LogicalRole::Heavy))
    return false;
  const auto price = commandType == kExchange17mmCommand ? profile.ammo17mm :
                     commandType == kExchange42mmCommand ? profile.ammo42mm : std::nullopt;
  return price && param >= price->rounds && param % price->rounds == 0 &&
         param / price->rounds <= balance / price->coins;
}

} // namespace RM::ExchangeCommandPolicy
