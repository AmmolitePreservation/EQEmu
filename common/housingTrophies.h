#ifndef EQEMU_COMMON_HOUSING_TROPHIES_H
#define EQEMU_COMMON_HOUSING_TROPHIES_H

#include "housingLedger.h"

#include <algorithm>
#include <array>
#include <set>
#include <vector>

class Database;

namespace housing {
  constexpr size_t guildTrophySlots = 4;

  struct GuildTrophies {
    // An empty slot is benefit 0, as an empty slot of guild_tributes is; the client's word for it is -1.
    std::array<uint32, guildTrophySlots> benefitIds{};
    std::array<uint32, guildTrophySlots> tiers{};
    uint32 timeRemaining = 0;
    bool active = false;

    bool holdsAny() const {
      return std::any_of(benefitIds.begin(), benefitIds.end(), [](uint32 id) { return id != 0; });
    }
  };

  // The benefits of the trophies standing on the plots and in the houses and halls placed there. An expired plot offers none, as
  // the client leaves out an expired property (0x5b64c0).
  std::set<uint32> trophyBenefitsOn(Database &database, Database &content, const std::vector<PropertyRow> &plots);
  std::vector<PropertyRow> guildPlotsOf(Database &database, Database &content, uint32 guildId);

  GuildTrophies readGuildTrophies(Database &database, uint32 guildId);
  void writeGuildTrophies(Database &database, uint32 guildId, const GuildTrophies &trophies);
}

#endif
