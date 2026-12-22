#ifndef EQEMU_WORLD_HOUSING_GUILD_TROPHIES_H
#define EQEMU_WORLD_HOUSING_GUILD_TROPHIES_H

#include "../common/housingEventTypes.h"
#include "../common/types.h"

#include <vector>

namespace housing {
  // World holds every guild's active trophies: the clock and the charge, and the lock of the one member who edits them. The lock is
  // not stored, so a restart frees it.
  void startGuildTrophies();
  void processGuildTrophies();
  void onGuildTrophyRequest(const GuildTrophyRequestPayload &request);
  void onTrophyItemsChanged(const std::vector<ItemListChangedRecord> &records);
  void onGuildPlotChanged(uint32 guildId);
  uint32 guildTrophyTime(uint32 guildId);
}

#endif
