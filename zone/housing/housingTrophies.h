#ifndef EQEMU_ZONE_HOUSING_HOUSING_TROPHIES_H
#define EQEMU_ZONE_HOUSING_HOUSING_TROPHIES_H

#include "housingWire.h"

#include "../../common/housingEventTypes.h"

#include <set>

class Client;

namespace housing {
  void sendTrophies(Client *client);
  // The character's trophies and the guild's, as the client enters or opens the window.
  void showTrophies(Client *client);
  void handleTrophySlot(Client *client, WireReader &reader);
  // Ends the active benefits of trophies that left the plots or houses named, or whose plot changed hands or expired.
  void recheckTrophies(const std::set<uint32> &propertyIds);
  void processTrophies();
  void forgetTrophies(Client *client);
  void handleGuildTrophyLock(Client *client, WireReader &reader);
  void handleGuildTrophySave(Client *client, WireReader &reader);
  void handleGuildTrophyOptIn(Client *client, WireReader &reader);
  void onGuildTrophiesChanged(const GuildTrophiesChangedPayload &changed);
  void onGuildTrophyLock(const GuildTrophyLockPayload &lock);
  void onGuildTrophyOptIn(const GuildTrophyOptInPayload &choice);
}

#endif
