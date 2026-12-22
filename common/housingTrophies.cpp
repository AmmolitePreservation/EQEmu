#include "housingTrophies.h"

#include "database.h"
#include "itemHousingTail.h"
#include "repositories/guild_tributes_repository.h"

#include <stdexcept>

namespace housing {
  std::set<uint32> trophyBenefitsOn(Database &database, Database &content, const std::vector<PropertyRow> &plots) {
    std::set<uint32> benefits;
    for (const auto &plot : plots) {
      if (plot.upkeep_expired_time) {
        continue;
      }
      for (const auto &row : placedUnder(database, content, plot).placedItems) {
        const EQ::ItemHousingTail *tail = EQ::placeableTail(row.item_id);
        if (tail && tail->trophyBenefitId >= 0) {
          benefits.insert(static_cast<uint32>(tail->trophyBenefitId));
        }
      }
    }
    return benefits;
  }

  std::vector<PropertyRow> guildPlotsOf(Database &database, Database &content, uint32 guildId) {
    std::vector<PropertyRow> plots;
    for (const auto &property : RealEstatePropertiesRepository::GetWhere(database, fmt::format("guild_id = {}", guildId))) {
      if (definitionTypes(content, {property.definition_id}).at(property.definition_id) == guildPlotType) {
        plots.push_back(property);
      }
    }
    return plots;
  }

  GuildTrophies readGuildTrophies(Database &database, uint32 guildId) {
    const auto row = GuildTributesRepository::FindOne(database, static_cast<int>(guildId));
    GuildTrophies trophies;
    if (row.guild_id != guildId) {
      return trophies;
    }
    trophies.benefitIds = {row.trophy_id_1, row.trophy_id_2, row.trophy_id_3, row.trophy_id_4};
    trophies.tiers = {row.trophy_id_1_tier, row.trophy_id_2_tier, row.trophy_id_3_tier, row.trophy_id_4_tier};
    trophies.timeRemaining = row.trophy_time_remaining;
    trophies.active = row.trophy_enabled != 0;
    return trophies;
  }

  // Only the trophy columns: the guild's ordinary tribute shares the row and has its own writers.
  void writeGuildTrophies(Database &database, uint32 guildId, const GuildTrophies &trophies) {
    std::string columns;
    std::string values;
    std::string updates;
    const auto set = [&](const std::string &column, uint32 value) {
      columns += ", " + column;
      values += ", " + std::to_string(value);
      updates += (updates.empty() ? "" : ", ") + column + " = " + std::to_string(value);
    };
    for (size_t index = 0; index < guildTrophySlots; index++) {
      const std::string column = "trophy_id_" + std::to_string(index + 1);
      set(column, trophies.benefitIds[index]);
      set(column + "_tier", trophies.tiers[index]);
    }
    set("trophy_time_remaining", trophies.timeRemaining);
    set("trophy_enabled", trophies.active ? 1 : 0);
    query(database, fmt::format("INSERT INTO guild_tributes (guild_id{}) VALUES ({}{}) ON DUPLICATE KEY UPDATE {}", columns, guildId, values, updates));
  }
}
