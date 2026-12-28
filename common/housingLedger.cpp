#include "housingLedger.h"

#include "database.h"
#include "housingCopies.h"
#include "item_instance.h"
#include "repositories/character_parcels_repository.h"
#include "repositories/criteria/content_filter_criteria.h"
#include "rulesys.h"
#include "shareddb.h"
#include "strings.h"

#include <cstdlib>
#include <ctime>
#include <stdexcept>

namespace housing {
  Transaction::Transaction(Database &database) : scope(database) {
  }

  void Transaction::commit() {
    if (!scope.Commit()) {
      throw std::runtime_error("housing transaction did not commit");
    }
  }

  MySQLRequestResult query(Database &database, const std::string &statement) {
    auto result = database.QueryDatabase(statement);
    if (!result.Success()) {
      throw std::runtime_error(fmt::format("housing query failed: {} ({})", result.ErrorMessage(), statement));
    }
    return result;
  }

  void queryOneRow(Database &database, const std::string &statement) {
    const auto result = query(database, statement);
    if (result.RowsAffected() != 1) {
      throw std::runtime_error(fmt::format("[{}] touched [{}] rows, not one", statement, result.RowsAffected()));
    }
  }

  std::string idList(const std::set<uint32> &ids) {
    std::vector<std::string> parts;
    for (uint32 id : ids) {
      parts.push_back(std::to_string(id));
    }
    return Strings::Join(parts, ",");
  }

  std::string sqlAmount(double amount) {
    return fmt::format("{:.6f}", amount);
  }

  std::vector<uint32> definitionList(const std::string &text, const char *ruleName) {
    std::vector<uint32> ids;
    for (auto entry : Strings::Split(text, ",")) {
      Strings::Trim(entry);
      if (entry.empty()) {
        continue;
      }
      if (!Strings::IsNumber(entry) || Strings::ToInt(entry) <= 0) {
        throw std::runtime_error(fmt::format("{} lists [{}], which is not a definition id", ruleName, entry));
      }
      ids.push_back(Strings::ToUnsignedInt(entry));
    }
    return ids;
  }

  PropertyRow lockedProperty(Database &database, uint32 propertyId) {
    query(database, fmt::format("SELECT id FROM real_estate_properties WHERE id = {} FOR UPDATE", propertyId));
    auto rows = RealEstatePropertiesRepository::GetWhere(database, fmt::format("id = {}", propertyId));
    if (rows.size() != 1) {
      throw std::runtime_error(fmt::format("property [{}] does not exist", propertyId));
    }
    return rows.front();
  }

  std::set<uint32> carriedPropertyIds(Database &database, uint32 characterId) {
    std::set<uint32> ids;
    for (auto row : query(database, fmt::format(
      "SELECT p.id FROM real_estate_properties p "
      "JOIN item_instances i ON i.guid_first = p.container_guid_first AND i.guid_second = p.container_guid_second AND i.guid_third = p.container_guid_third "
      "LEFT JOIN item_instances b ON b.guid_first = i.parent_guid_first AND b.guid_second = i.parent_guid_second AND b.guid_third = i.parent_guid_third "
      "WHERE i.retirement_state IS NULL AND b.retirement_state IS NULL "
      "AND COALESCE(i.holder_type, b.holder_type) IN ('inventory', 'cursor', 'bank') AND COALESCE(i.holder_id, b.holder_id) = {}",
      characterId
    ))) {
      ids.insert(Strings::ToUnsignedInt(row[0]));
    }
    return ids;
  }

  bool isCarried(Database &database, uint32 propertyId) {
    auto rows = query(database, fmt::format(
      "SELECT COUNT(*) FROM real_estate_properties p "
      "JOIN item_instances i ON i.guid_first = p.container_guid_first AND i.guid_second = p.container_guid_second AND i.guid_third = p.container_guid_third "
      "WHERE p.id = {} AND NOT (i.holder_type <=> 'real_estate')",
      propertyId
    ));
    return Strings::ToUnsignedInt(rows.begin()[0]) > 0;
  }

  bool holdsContents(Database &database, uint32 propertyId) {
    auto rows = query(database, fmt::format(
      "SELECT (SELECT COUNT(*) FROM real_estate_items r "
      "JOIN item_instances i ON i.guid_first = r.guid_first AND i.guid_second = r.guid_second AND i.guid_third = r.guid_third "
      "WHERE i.holder_type = 'real_estate' AND i.holder_id = {0} AND i.retirement_state IS NULL) "
      "+ (SELECT COUNT(*) FROM real_estate_properties WHERE parent_id = {0})",
      propertyId
    ));
    return Strings::ToUnsignedInt(rows.begin()[0]) > 0;
  }

  PlotLeftovers plotLeftovers(Database &database, uint32 plotId) {
    auto rows = query(database, fmt::format(
      "SELECT (SELECT COUNT(*) FROM real_estate_property_balances WHERE property_id = {0}), "
      "(SELECT COUNT(*) FROM real_estate_items r "
      "JOIN item_instances i ON i.guid_first = r.guid_first AND i.guid_second = r.guid_second AND i.guid_third = r.guid_third "
      "WHERE i.holder_type = 'real_estate' AND i.retirement_state IS NULL AND (i.holder_id = {0} "
      "OR i.holder_id IN (SELECT id FROM real_estate_properties WHERE parent_id = {0} AND container_guid_first IS NULL))), "
      "(SELECT COUNT(*) FROM real_estate_properties WHERE parent_id = {0} AND container_guid_first IS NOT NULL)",
      plotId
    ));
    auto row = rows.begin();
    return PlotLeftovers{Strings::ToUnsignedInt(row[0]), Strings::ToUnsignedInt(row[1]), Strings::ToUnsignedInt(row[2])};
  }

  void bumpRevision(Database &database, uint32 propertyId) {
    query(database, fmt::format("UPDATE real_estate_properties SET revision = revision + 1 WHERE id = {}", propertyId));
  }

  std::set<uint32> propertiesNaming(Database &database, const std::string &name) {
    std::set<uint32> ids;
    for (auto row : query(database, fmt::format("SELECT property_id FROM real_estate_access_names WHERE name = '{}'", Strings::Escape(name)))) {
      ids.insert(Strings::ToUnsignedInt(row[0]));
    }
    return ids;
  }

  void renameAccessNames(Database &database, const std::string &oldName, const std::string &newName) {
    const auto ids = propertiesNaming(database, oldName);
    if (ids.empty()) {
      return;
    }
    query(database, fmt::format("UPDATE real_estate_access_names SET name = '{}' WHERE name = '{}'", Strings::Escape(newName), Strings::Escape(oldName)));
    for (uint32 id : ids) {
      bumpRevision(database, id);
    }
  }

  void removeAccessNames(Database &database, const std::string &name) {
    const auto ids = propertiesNaming(database, name);
    if (ids.empty()) {
      return;
    }
    query(database, fmt::format("DELETE FROM real_estate_access_names WHERE name = '{}'", Strings::Escape(name)));
    for (uint32 id : ids) {
      bumpRevision(database, id);
    }
  }

  std::map<uint32, uint8> definitionTypes(Database &content, const std::set<uint32> &definitionIds) {
    std::map<uint32, uint8> types;
    if (definitionIds.empty()) {
      return types;
    }
    for (auto row : query(content, fmt::format("SELECT id, type FROM real_estate_definitions WHERE id IN ({})", idList(definitionIds)))) {
      types[Strings::ToUnsignedInt(row[0])] = static_cast<uint8>(Strings::ToUnsignedInt(row[1]));
    }
    for (uint32 id : definitionIds) {
      if (!types.count(id)) {
        throw std::runtime_error(fmt::format("definition [{}] does not exist", id));
      }
    }
    return types;
  }

  std::map<uint32, double> readBalances(Database &database, uint32 propertyId) {
    std::map<uint32, double> balances;
    for (auto row : query(database, fmt::format("SELECT currency, amount FROM real_estate_property_balances WHERE property_id = {}", propertyId))) {
      balances[Strings::ToUnsignedInt(row[0])] = std::strtod(row[1], nullptr);
    }
    return balances;
  }

  void writeBalances(Database &database, uint32 propertyId, const std::map<uint32, double> &balances) {
    for (const auto &[currency, amount] : balances) {
      if (amount < 0.0) {
        throw std::logic_error(fmt::format("property [{}] currency [{}] balance would be [{}]", propertyId, currency, amount));
      }
      query(database, fmt::format(
        "INSERT INTO real_estate_property_balances (property_id, currency, amount) VALUES ({}, {}, {}) ON DUPLICATE KEY UPDATE amount = VALUES(amount)",
        propertyId, currency, sqlAmount(amount)
      ));
    }
  }

  std::map<uint32, std::vector<UpkeepCost>> enabledCostOptions(Database &content) {
    std::map<uint32, std::vector<UpkeepCost>> options;
    std::map<std::pair<uint32, uint32>, uint32> itemCounts;
    auto rows = query(content, fmt::format(
      "SELECT o.cost_id, o.option_key, i.currency, i.amount FROM real_estate_cost_options o "
      "JOIN real_estate_cost_items i ON i.cost_id = o.cost_id AND i.option_key = o.option_key WHERE TRUE {} ORDER BY o.cost_id, o.option_key",
      ContentFilterCriteria::apply("o")
    ));
    for (auto row : rows) {
      const uint32 costId = Strings::ToUnsignedInt(row[0]);
      const uint32 optionKey = Strings::ToUnsignedInt(row[1]);
      if (++itemCounts[{costId, optionKey}] > 1) {
        throw std::runtime_error(fmt::format("cost [{}] option [{}] pays in more than one currency", costId, optionKey));
      }
      options[costId].push_back(UpkeepCost{Strings::ToUnsignedInt(row[2]), Strings::ToBigInt(row[3])});
    }
    return options;
  }

  std::map<uint32, int32> itemUpkeepIds(Database &content, const std::set<uint32> &itemIds) {
    std::map<uint32, int32> ids;
    if (itemIds.empty()) {
      return ids;
    }
    for (auto row : query(content, fmt::format("SELECT id, real_estate_upkeep_id FROM items WHERE id IN ({})", idList(itemIds)))) {
      ids[Strings::ToUnsignedInt(row[0])] = Strings::ToInt(row[1]);
    }
    for (uint32 id : itemIds) {
      if (!ids.count(id)) {
        throw std::runtime_error(fmt::format("item [{}] does not exist", id));
      }
    }
    return ids;
  }

  // An item upkeep id that names no cost is no upkeep: Live gives the carved tables (2) and the trophies (4) no cost element and
  // never charges or stamps them (AUD-5). A cost that exists keeps its own rules.
  std::map<uint32, int32> chargedUpkeepIds(Database &content, const std::set<uint32> &itemIds) {
    auto ids = itemUpkeepIds(content, itemIds);
    std::set<uint32> named;
    for (const auto &[itemId, upkeepId] : ids) {
      if (upkeepId > 0) {
        named.insert(static_cast<uint32>(upkeepId));
      }
    }
    std::set<uint32> existing;
    if (!named.empty()) {
      for (auto row : query(content, fmt::format("SELECT id FROM real_estate_costs WHERE id IN ({})", idList(named)))) {
        existing.insert(Strings::ToUnsignedInt(row[0]));
      }
    }
    for (auto &[itemId, upkeepId] : ids) {
      if (upkeepId > 0 && !existing.count(static_cast<uint32>(upkeepId))) {
        upkeepId = 0;
      }
    }
    return ids;
  }

  std::map<uint32, uint32> itemDefinitionIds(Database &content, const std::set<uint32> &itemIds) {
    std::map<uint32, uint32> ids;
    if (itemIds.empty()) {
      return ids;
    }
    for (auto row : query(content, fmt::format("SELECT id, real_estate_definition_id FROM items WHERE id IN ({})", idList(itemIds)))) {
      const int32 definition = Strings::ToInt(row[1]);
      ids[Strings::ToUnsignedInt(row[0])] = definition > 0 ? static_cast<uint32>(definition) : 0;
    }
    for (uint32 id : itemIds) {
      if (!ids.count(id)) {
        throw std::runtime_error(fmt::format("item [{}] does not exist", id));
      }
    }
    return ids;
  }

  std::set<uint32> fixedHouses(Database &database, uint32 plotId) {
    std::set<uint32> ids;
    for (auto row : query(database, fmt::format("SELECT id FROM real_estate_properties WHERE parent_id = {} AND container_guid_first IS NULL", plotId))) {
      ids.insert(Strings::ToUnsignedInt(row[0]));
    }
    return ids;
  }

  PlotContents placedUnder(Database &database, Database &content, const PropertyRow &plot) {
    PlotContents contents;
    std::set<uint32> holders{plot.id};
    for (auto &row : RealEstateItemsRepository::GetWhere(database, fmt::format("property_id = {} AND placed = 1 ORDER BY id", plot.id))) {
      const uint32 carried = row.carried_property_id;
      contents.placedItems.push_back(row);
      if (carried) {
        holders.insert(carried);
      }
    }
    std::set<uint32> carriedIds(holders);
    carriedIds.erase(plot.id);
    if (!carriedIds.empty()) {
      std::set<uint32> definitionIds;
      std::map<uint32, uint32> definitionOf;
      for (const auto &row : RealEstatePropertiesRepository::GetWhere(database, fmt::format("id IN ({})", idList(carriedIds)))) {
        definitionIds.insert(row.definition_id);
        definitionOf[row.id] = row.definition_id;
      }
      const auto types = definitionTypes(content, definitionIds);
      for (uint32 id : carriedIds) {
        auto definition = definitionOf.find(id);
        if (definition == definitionOf.end()) {
          throw std::runtime_error(fmt::format("an item placed on property [{}] names property [{}], which does not exist", plot.id, id));
        }
        const uint8 type = types.at(definition->second);
        if (type == guildHallType || type == playerHouseType) {
          contents.placedHouseIds.insert(id);
        }
      }
    }
    contents.placedHouseIds.merge(fixedHouses(database, plot.id));
    if (!contents.placedHouseIds.empty()) {
      for (auto &row : RealEstateItemsRepository::GetWhere(database, fmt::format("property_id IN ({}) AND placed = 1 ORDER BY id", idList(contents.placedHouseIds)))) {
        contents.placedItems.push_back(row);
      }
    }
    return contents;
  }

  std::vector<std::pair<uint32, int64>> upkeepCostItems(Database &database, Database &content, const PropertyRow &plot, const PlotContents &contents) {
    std::vector<std::pair<uint32, int64>> costItems;
    const auto options = enabledCostOptions(content);
    auto definition = query(content, fmt::format("SELECT upkeep_definition_id FROM real_estate_definitions WHERE id = {}", plot.definition_id));
    if (definition.RowCount() != 1) {
      throw std::runtime_error(fmt::format("property [{}] names definition [{}], which does not exist", plot.id, plot.definition_id));
    }
    const uint32 plotCostId = Strings::ToUnsignedInt(definition.begin()[0]);
    if (plotCostId) {
      auto cost = options.find(plotCostId);
      bool found = false;
      if (cost != options.end()) {
        for (const auto &option : cost->second) {
          if (option.currency == plot.upkeep_currency) {
            costItems.emplace_back(option.currency, option.amount);
            found = true;
            break;
          }
        }
      }
      if (!found) {
        throw std::runtime_error(fmt::format("property [{}] pays upkeep in currency [{}], which its upkeep cost [{}] doesn't offer", plot.id, plot.upkeep_currency, plotCostId));
      }
    }
    std::set<uint32> itemIds;
    for (const auto &row : contents.placedItems) {
      itemIds.insert(row.item_id);
    }
    const auto upkeepIds = chargedUpkeepIds(content, itemIds);
    for (const auto &row : contents.placedItems) {
      const int32 upkeepId = upkeepIds.at(row.item_id);
      if (upkeepId <= 0) {
        continue;
      }
      auto cost = options.find(static_cast<uint32>(upkeepId));
      if (cost == options.end() || cost->second.empty()) {
        throw std::runtime_error(fmt::format("item [{}] on property [{}] pays upkeep [{}], which has no enabled option", row.item_id, row.property_id, upkeepId));
      }
      costItems.emplace_back(cost->second.front().currency, cost->second.front().amount);
    }
    return costItems;
  }

  // The host zone's ruleset tunes upkeep (X3); its rule_values hold only overrides of the default ruleset, which world fills at boot.
  int upkeepPercent(Database &database, Database &content, uint32 hostZoneId) {
    auto zoneRow = query(content, fmt::format("SELECT ruleset FROM zone WHERE zoneidnumber = {} AND version = 0", hostZoneId));
    if (zoneRow.RowCount() != 1) {
      throw std::runtime_error(fmt::format("host zone [{}] has [{}] version 0 rows; one is needed for its ruleset", hostZoneId, zoneRow.RowCount()));
    }
    const uint32 rulesetId = Strings::ToUnsignedInt(zoneRow.begin()[0]);
    auto value = query(database, fmt::format(
      "SELECT v.rule_value FROM rule_values v JOIN rule_sets s ON s.ruleset_id = v.ruleset_id "
      "WHERE v.rule_name = 'Housing:UpkeepPercent' AND (v.ruleset_id = {} OR s.name = 'default') "
      "ORDER BY v.ruleset_id = {} DESC LIMIT 1",
      rulesetId, rulesetId
    ));
    if (value.RowCount() != 1) {
      throw std::runtime_error("rule Housing:UpkeepPercent is in neither the host zone's ruleset nor the default ruleset");
    }
    const std::string text = value.begin()[0] ? value.begin()[0] : "";
    if (!Strings::IsNumber(text) || Strings::ToInt(text) < 0) {
      throw std::runtime_error(fmt::format("rule Housing:UpkeepPercent is [{}] for host zone [{}]; it must be 0 or more", text, hostZoneId));
    }
    return Strings::ToInt(text);
  }

  UpkeepCharge settleUpkeep(Database &database, Database &content, const PropertyRow &plot, int64 now) {
    if (plot.upkeep_settled_at <= 0) {
      throw std::runtime_error(fmt::format("property [{}] is owned but has no upkeep_settled_at", plot.id));
    }
    // Housing:EnableUpkeep off pauses upkeep: the time passes free and the clock moves with it (the owner's decision, AUD-37).
    if (!RuleB(Housing, EnableUpkeep)) {
      query(database, fmt::format("UPDATE real_estate_properties SET upkeep_settled_at = FROM_UNIXTIME({}) WHERE id = {}", now, plot.id));
      UpkeepCharge paused;
      paused.balances = readBalances(database, plot.id);
      return paused;
    }
    const int64 elapsed = std::max<int64>(0, now - static_cast<int64>(plot.upkeep_settled_at));
    const PlotContents contents = placedUnder(database, content, plot);
    const auto daily = netDailyCost(upkeepCostItems(database, content, plot, contents));
    const UpkeepCharge charge = applyCharge(readBalances(database, plot.id), daily, upkeepPercent(database, content, hostZoneOf(database, content, plot)), elapsed);
    writeBalances(database, plot.id, charge.balances);
    query(database, fmt::format("UPDATE real_estate_properties SET upkeep_settled_at = FROM_UNIXTIME({}) WHERE id = {}", std::max(now, static_cast<int64>(plot.upkeep_settled_at)), plot.id));
    return charge;
  }

  std::set<uint32> clearPlacedUpkeepStamps(Database &database, const PropertyRow &plot, const PlotContents &contents) {
    std::set<uint32> clearedHouses;
    if (!contents.placedHouseIds.empty()) {
      for (auto row : query(database, fmt::format("SELECT id FROM real_estate_properties WHERE id IN ({}) AND upkeep_expired_time <> 0", idList(contents.placedHouseIds)))) {
        clearedHouses.insert(Strings::ToUnsignedInt(row[0]));
      }
    }
    std::set<uint32> stamped{plot.id};
    stamped.insert(contents.placedHouseIds.begin(), contents.placedHouseIds.end());
    query(database, fmt::format("UPDATE real_estate_properties SET upkeep_expired_time = 0 WHERE id IN ({})", idList(stamped)));
    std::set<uint32> itemRows;
    for (const auto &row : contents.placedItems) {
      itemRows.insert(row.id);
    }
    if (!itemRows.empty()) {
      query(database, fmt::format("UPDATE real_estate_items SET upkeep_expired_at = 0 WHERE id IN ({})", idList(itemRows)));
    }
    return clearedHouses;
  }

  void clearPlotUpkeepStamp(Database &database, const PropertyRow &plot) {
    query(database, fmt::format("UPDATE real_estate_properties SET upkeep_expired_time = 0 WHERE id = {}", plot.id));
  }

  namespace {
    uint32 countOfType(Database &database, Database &content, const std::string &where, uint8 type) {
      std::set<uint32> definitionIds;
      std::vector<uint32> definitionOfEach;
      // A locking read sees rows committed since the transaction's snapshot, which a limit check after a lock needs (AUD-26).
      for (auto row : query(database, fmt::format("SELECT definition_id FROM real_estate_properties WHERE {} LOCK IN SHARE MODE", where))) {
        definitionOfEach.push_back(Strings::ToUnsignedInt(row[0]));
        definitionIds.insert(definitionOfEach.back());
      }
      const auto types = definitionTypes(content, definitionIds);
      uint32 count = 0;
      for (uint32 definition : definitionOfEach) {
        if (types.at(definition) == type) {
          count++;
        }
      }
      return count;
    }

    uint32 checkedMask(int value, const char *rule) {
      if (value < 0 || static_cast<uint32>(value) & ~0x1FFFu) {
        throw std::runtime_error(fmt::format("rule {} is [{}]; a permission mask uses bits 0 to 12", rule, value));
      }
      return static_cast<uint32>(value);
    }

    uint8 checkedGroup(int value, const char *rule) {
      if (value < 1 || value > 5) {
        throw std::runtime_error(fmt::format("rule {} is [{}]; a guild rank goes in group 1 to 5", rule, value));
      }
      return static_cast<uint8>(value);
    }
  }

  uint32 ownedPlotCount(Database &database, Database &content, uint32 characterId) {
    return countOfType(database, content, fmt::format("owner_character_id = {}", characterId), plotType);
  }

  uint32 guildPlotCount(Database &database, Database &content, uint32 guildId) {
    return countOfType(database, content, fmt::format("guild_id = {}", guildId), guildPlotType);
  }

  std::set<uint32> descendants(Database &database, uint32 rootId) {
    std::set<uint32> found;
    std::set<uint32> frontier{rootId};
    for (int depth = 0; !frontier.empty(); depth++) {
      if (depth > maximumPropertyDepth) {
        throw std::runtime_error(fmt::format("property [{}] has descendants deeper than [{}]", rootId, maximumPropertyDepth));
      }
      std::set<uint32> next;
      for (auto row : query(database, fmt::format("SELECT id FROM real_estate_properties WHERE parent_id IN ({})", idList(frontier)))) {
        next.insert(Strings::ToUnsignedInt(row[0]));
      }
      found.insert(next.begin(), next.end());
      frontier = next;
    }
    return found;
  }

  void dropPropertyTree(Database &database, uint32 propertyId, ItemRetirement reason) {
    std::set<uint32> ids = descendants(database, propertyId);
    ids.insert(propertyId);
    const std::string list = idList(ids);
    query(database, fmt::format(
      "DELETE r FROM real_estate_items r "
      "JOIN item_instances i ON i.guid_first = r.guid_first AND i.guid_second = r.guid_second AND i.guid_third = r.guid_third "
      "WHERE i.holder_type = 'real_estate' AND i.holder_id IN ({})",
      list
    ));
    if (ItemLayer::RetireWhere(database, fmt::format("holder_type = 'real_estate' AND holder_id IN ({})", list), reason) < 0) {
      throw std::runtime_error(fmt::format("the items of properties [{}] could not be retired", list));
    }
    for (const char *table : {"real_estate_property_balances", "real_estate_access_groups", "real_estate_access_names"}) {
      query(database, fmt::format("DELETE FROM {} WHERE property_id IN ({})", table, list));
    }
    query(database, fmt::format("DELETE FROM real_estate_properties WHERE id IN ({})", list));
  }

  // Everything on the plot and in an apartment's own home goes into the crate: the items stored there, its houses and other crates under it with their contents.
  namespace {
    constexpr int packDepthLimit = 10;
  }

  // The released plot's expiry stamped its houses and the items under it; packed for their owner, they leave that expiry behind, or
  // a delivered house could never be placed again (AUD-6).
  static void clearStampsUnder(Database &database, uint32 plotId) {
    std::set<uint32> subtree{plotId};
    std::set<uint32> frontier{plotId};
    for (int depth = 0; !frontier.empty(); depth++) {
      if (depth > packDepthLimit) {
        throw std::runtime_error(fmt::format("plot [{}] holds properties nested deeper than [{}]", plotId, packDepthLimit));
      }
      std::set<uint32> next;
      for (auto row : query(database, fmt::format("SELECT id FROM real_estate_properties WHERE parent_id IN ({})", idList(frontier)))) {
        const uint32 id = Strings::ToUnsignedInt(row[0]);
        if (subtree.insert(id).second) {
          next.insert(id);
        }
      }
      frontier = next;
    }
    std::set<uint32> descendants(subtree);
    descendants.erase(plotId);
    if (!descendants.empty()) {
      query(database, fmt::format("UPDATE real_estate_properties SET upkeep_expired_time = 0 WHERE id IN ({})", idList(descendants)));
    }
    query(database, fmt::format(
      "UPDATE real_estate_items r JOIN item_instances i ON i.guid_first = r.guid_first AND i.guid_second = r.guid_second AND i.guid_third = r.guid_third "
      "SET r.upkeep_expired_at = 0 WHERE i.holder_type = 'real_estate' AND i.retirement_state IS NULL AND i.holder_id IN ({})",
      idList(subtree)
    ));
  }

  std::vector<ItemRow> packPlotInto(Database &database, uint32 plotId, uint32 crateId) {
    clearStampsUnder(database, plotId);
    const std::set<uint32> homes = fixedHouses(database, plotId);
    std::set<uint32> emptied(homes);
    emptied.insert(plotId);
    std::set<uint32> stays(homes);
    stays.insert(crateId);
    std::set<uint32> moved;
    std::vector<ItemRow> placed;
    for (const auto &row : RealEstateItemsRepository::GetWhere(database, fmt::format("property_id IN ({})", idList(emptied)))) {
      if (row.carried_property_id == crateId) {
        continue;
      }
      if (!ItemLayer::MoveRow(database, row.guid, ItemLocation::InRealEstate(crateId))) {
        throw std::runtime_error(fmt::format("record [{}] could not be moved from plot [{}] into crate [{}]", row.id, plotId, crateId));
      }
      moved.insert(row.id);
      if (row.placed) {
        placed.push_back(row);
      }
    }
    if (!moved.empty()) {
      query(database, fmt::format("UPDATE real_estate_items SET placed = 0 WHERE id IN ({})", idList(moved)));
    }
    query(database, fmt::format("UPDATE real_estate_properties SET parent_id = {} WHERE parent_id IN ({}) AND id NOT IN ({})", crateId, idList(emptied), idList(stays)));
    return placed;
  }

  std::optional<PlotCrate> crateOfPlot(Database &database, Database &content, uint32 plotId, bool placedOnly) {
    const std::string standing = placedOnly ? " AND placed = 1" : "";
    auto crateIn = [&](uint32 holderId, uint32 houseId) -> std::optional<PlotCrate> {
      for (const auto &row : RealEstateItemsRepository::GetWhere(database, fmt::format("property_id = {} AND carried_property_id <> 0{} ORDER BY placed DESC, id", holderId, standing))) {
        const auto carried = RealEstatePropertiesRepository::GetWhere(database, fmt::format("id = {}", row.carried_property_id));
        if (carried.size() != 1) {
          throw std::runtime_error(fmt::format("record [{}] carries property [{}], which does not exist", row.id, row.carried_property_id));
        }
        if (definitionTypes(content, {carried.front().definition_id}).at(carried.front().definition_id) == movingCrateType) {
          return PlotCrate{carried.front(), row, houseId};
        }
      }
      return std::nullopt;
    };
    if (auto inYard = crateIn(plotId, 0)) {
      return inYard;
    }
    // Live's sale takes the plot's placed crate from inside a house on the plot too, and packs that house with the rest (AUD-60).
    for (const auto &child : RealEstatePropertiesRepository::GetWhere(database, fmt::format("parent_id = {} ORDER BY id", plotId))) {
      const uint8 type = definitionTypes(content, {child.definition_id}).at(child.definition_id);
      if (type != playerHouseType && type != guildHallType) {
        continue;
      }
      if (auto inHouse = crateIn(child.id, child.id)) {
        return inHouse;
      }
    }
    return std::nullopt;
  }

  PackingLoad packingLoad(Database &database, Database &content, uint32 plotId, const std::optional<PlotCrate> &crate) {
    // What stands in an apartment's own home leaves with its owner as what stands in the yard does; the home stays.
    const std::set<uint32> homes = fixedHouses(database, plotId);
    std::set<uint32> emptied(homes);
    emptied.insert(plotId);
    PackingLoad load;
    for (const auto &row : RealEstateItemsRepository::GetWhere(database, fmt::format("property_id IN ({})", idList(emptied)))) {
      if (!crate || row.id != crate->row.id) {
        load.rows++;
      }
    }
    if (!crate) {
      return load;
    }
    auto cap = query(content, fmt::format("SELECT max_items FROM real_estate_definitions WHERE id = {}", crate->property.definition_id));
    if (cap.RowCount() != 1) {
      throw std::runtime_error(fmt::format("crate [{}] names definition [{}], which does not exist", crate->property.id, crate->property.definition_id));
    }
    const size_t held = RealEstateItemsRepository::GetWhere(database, fmt::format("property_id = {}", crate->property.id)).size();
    load.overItemCap = held + load.rows > Strings::ToUnsignedInt(cap.begin()[0]);
    uint32 fullHouses = 0;
    for (const auto &child : RealEstatePropertiesRepository::GetWhere(database, fmt::format("parent_id IN ({}, {})", plotId, crate->property.id))) {
      const uint8 type = definitionTypes(content, {child.definition_id}).at(child.definition_id);
      if ((type != playerHouseType && type != guildHallType) || homes.count(child.id)) {
        continue;
      }
      // The house the crate leaves holds items only for what else stands in it.
      const bool holdsOthers = child.id == crate->houseId
        ? !RealEstateItemsRepository::GetWhere(database, fmt::format("property_id = {} AND id <> {}", child.id, crate->row.id)).empty()
        : holdsContents(database, child.id);
      if (holdsOthers) {
        fullHouses++;
      }
    }
    load.overHouseCap = fullHouses > 1;
    return load;
  }

  PackedCrate::PackedCrate() = default;
  PackedCrate::~PackedCrate() = default;
  PackedCrate::PackedCrate(PackedCrate &&) noexcept = default;

  PackedCrate packIntoOwnCrate(Database &database, Database &content, SharedDatabase &items, uint32 plotId, const PlotCrate &crate, uint32 ownerId, const std::string &plotName) {
    const uint32 crateId = crate.property.id;
    auto load = [&](const ItemRow &row) {
      std::unique_ptr<EQ::ItemInstance> item(ItemLayer::LoadOne(database, items, row.guid));
      if (!item) {
        throw std::runtime_error(fmt::format("record [{}] holds item [{}], which did not load", row.id, row.item_id));
      }
      return item;
    };
    PackedCrate packed;
    if (crate.houseId) {
      queryOneRow(database, fmt::format("UPDATE real_estate_properties SET parent_id = {}, revision = revision + 1 WHERE id = {}", plotId, crateId));
    }
    packed.placed = packPlotInto(database, plotId, crateId);
    packed.item = load(crate.row);
    // Out of the house it is in, before the houses are looked through: one that held nothing but the crate is empty then, and
    // whatever still lies in an empty house goes with it.
    if (!ItemLayer::Update(database, *packed.item, ItemLocation::InRealEstate(plotId))) {
      throw std::runtime_error(fmt::format("crate row [{}] could not leave property [{}]", crate.row.id, crate.row.property_id));
    }
    queryOneRow(database, fmt::format("DELETE FROM real_estate_items WHERE id = {}", crate.row.id));
    // An empty house in the crate holds no real estate (Live, AUD-60, PLC-36).
    for (const auto &house : RealEstatePropertiesRepository::GetWhere(database, fmt::format("parent_id = {}", crateId))) {
      const uint8 type = definitionTypes(content, {house.definition_id}).at(house.definition_id);
      if ((type != playerHouseType && type != guildHallType) || holdsContents(database, house.id)) {
        continue;
      }
      for (const auto &row : RealEstateItemsRepository::GetWhere(database, fmt::format("property_id = {} AND carried_property_id = {}", crateId, house.id))) {
        auto houseItem = load(row);
        houseItem->SetRealEstateID(0);
        houseItem->SetAttuned(false);
        if (!ItemLayer::Update(database, *houseItem, ItemLocation::InRealEstate(crateId))) {
          throw std::runtime_error(fmt::format("house row [{}] could not give up its property [{}]", row.id, house.id));
        }
      }
      dropPropertyTree(database, house.id, ItemRetirement::Destroyed);
      packed.emptiedHouses.insert(house.id);
    }
    packed.carriesProperty = holdsContents(database, crateId);
    packed.item->SetAttuned(packed.carriesProperty);
    if (packed.carriesProperty) {
      auto segment = query(content, fmt::format("SELECT name_segment FROM real_estate_definitions WHERE id = {}", crate.property.definition_id));
      queryOneRow(database, fmt::format(
        "UPDATE real_estate_properties SET parent_id = 0, owner_character_id = {}, name = '{}', archived = 0, revision = revision + 1 WHERE id = {}",
        ownerId, Strings::Escape(fmt::format("{}, {}", plotName, segment.begin()[0])), crateId
      ));
    }
    else {
      packed.item->SetRealEstateID(0);
      dropPropertyTree(database, crateId, ItemRetirement::Destroyed);
    }
    return packed;
  }

  std::unique_ptr<EQ::ItemInstance> newCrateItem(Database &content, SharedDatabase &items, uint32 definitionId, uint32 crateId) {
    auto named = query(content, fmt::format("SELECT id FROM items WHERE real_estate_definition_id = {}", definitionId));
    if (named.RowCount() != 1) {
      throw std::runtime_error(fmt::format("[{}] items name real estate definition [{}]; a crate needs exactly one", named.RowCount(), definitionId));
    }
    const uint32 itemId = Strings::ToUnsignedInt(named.begin()[0]);
    const EQ::ItemData *data = items.GetItem(itemId);
    std::unique_ptr<EQ::ItemInstance> item(data ? items.CreateBaseItem(data) : nullptr);
    if (!item) {
      throw std::runtime_error(fmt::format("item [{}] could not be created", itemId));
    }
    item->SetRealEstateID(crateId);
    item->SetAttuned(true);
    return item;
  }

  void issueCrateItem(SharedDatabase &database, EQ::ItemInstance &item, uint32 crateId, const ItemLocation &location, const ItemLayer::Owner &owner) {
    if (!ItemLayer::Save(database, item, location, owner)) {
      throw std::runtime_error(fmt::format("crate [{}]'s item could not be issued", crateId));
    }
    const ItemGUID guid = item.GetGUID();
    queryOneRow(database, fmt::format(
      "UPDATE real_estate_properties SET container_guid_first = {}, container_guid_second = {}, container_guid_third = {} WHERE id = {}",
      guid.first, guid.second, guid.third, crateId
    ));
  }

  void writeItemParcel(Database &database, uint32 recipientId, int slot, const ItemGUID &guid, const std::string &from, const std::string &note) {
    auto parcel = CharacterParcelsRepository::NewEntity();
    parcel.char_id = recipientId;
    CharacterParcelsRepository::SetGUID(parcel, guid);
    parcel.slot_id = static_cast<uint32>(slot);
    parcel.from_name = from;
    parcel.note = note;
    parcel.sent_date = std::time(nullptr);
    if (!CharacterParcelsRepository::InsertOne(database, parcel).id) {
      throw std::runtime_error(fmt::format("a parcel to character [{}] could not be written", recipientId));
    }
  }

  void releasePlot(Database &database, uint32 plotId) {
    query(database, fmt::format("DELETE FROM real_estate_property_balances WHERE property_id = {}", plotId));
    query(database, fmt::format("DELETE FROM real_estate_access_groups WHERE property_id = {}", plotId));
    query(database, fmt::format("DELETE FROM real_estate_access_names WHERE property_id = {}", plotId));
    query(database, fmt::format(
      "UPDATE real_estate_properties SET owner_character_id = 0, guild_id = 0, upkeep_currency = 0, upkeep_expired_time = 0, "
      "upkeep_settled_at = NULL, next_upkeep_at = NULL, voting_opt_out = 0, revision = revision + 1 WHERE id = {}",
      plotId
    ));
  }

  void writeAccessList(Database &database, uint32 propertyId, const std::array<uint32, 7> &masks, const std::vector<std::pair<std::string, uint8>> &names) {
    query(database, fmt::format("DELETE FROM real_estate_access_groups WHERE property_id = {}", propertyId));
    query(database, fmt::format("DELETE FROM real_estate_access_names WHERE property_id = {}", propertyId));
    std::vector<std::string> groups;
    for (size_t group = 0; group < masks.size(); group++) {
      groups.push_back(fmt::format("({}, {}, {})", propertyId, group, masks[group]));
    }
    query(database, fmt::format("INSERT INTO real_estate_access_groups (property_id, group_number, permissions) VALUES {}", Strings::Join(groups, ", ")));
    if (names.empty()) {
      return;
    }
    std::vector<std::string> entries;
    for (const auto &[name, group] : names) {
      entries.push_back(fmt::format("({}, '{}', {})", propertyId, Strings::Escape(name), group));
    }
    query(database, fmt::format("INSERT INTO real_estate_access_names (property_id, name, group_number) VALUES {}", Strings::Join(entries, ", ")));
  }

  void writeDefaultAccessList(Database &database, uint32 propertyId, bool guildPlot) {
    std::array<uint32, 7> masks{};
    std::vector<std::pair<std::string, uint8>> names;
    if (guildPlot) {
      masks = {
        checkedMask(RuleI(Housing, DefaultGuildPlotAccessEveryone), "Housing:DefaultGuildPlotAccessEveryone"),
        checkedMask(RuleI(Housing, DefaultGuildPlotAccessVisitor), "Housing:DefaultGuildPlotAccessVisitor"),
        checkedMask(RuleI(Housing, DefaultGuildPlotAccessAcquaintance), "Housing:DefaultGuildPlotAccessAcquaintance"),
        checkedMask(RuleI(Housing, DefaultGuildPlotAccessFriend), "Housing:DefaultGuildPlotAccessFriend"),
        checkedMask(RuleI(Housing, DefaultGuildPlotAccessTrustee), "Housing:DefaultGuildPlotAccessTrustee"),
        checkedMask(RuleI(Housing, DefaultGuildPlotAccessCoOwner), "Housing:DefaultGuildPlotAccessCoOwner"),
        checkedMask(RuleI(Housing, DefaultGuildPlotAccessOwner), "Housing:DefaultGuildPlotAccessOwner")
      };
      names = {
        {"_Guild2", checkedGroup(RuleI(Housing, DefaultGuildPlotAccessGuild2), "Housing:DefaultGuildPlotAccessGuild2")},
        {"_Guild3", checkedGroup(RuleI(Housing, DefaultGuildPlotAccessGuild3), "Housing:DefaultGuildPlotAccessGuild3")},
        {"_Guild4", checkedGroup(RuleI(Housing, DefaultGuildPlotAccessGuild4), "Housing:DefaultGuildPlotAccessGuild4")},
        {"_Guild5", checkedGroup(RuleI(Housing, DefaultGuildPlotAccessGuild5), "Housing:DefaultGuildPlotAccessGuild5")},
        {"_Guild6", checkedGroup(RuleI(Housing, DefaultGuildPlotAccessGuild6), "Housing:DefaultGuildPlotAccessGuild6")},
        {"_Guild7", checkedGroup(RuleI(Housing, DefaultGuildPlotAccessGuild7), "Housing:DefaultGuildPlotAccessGuild7")},
        {"_Guild8", checkedGroup(RuleI(Housing, DefaultGuildPlotAccessGuild8), "Housing:DefaultGuildPlotAccessGuild8")}
      };
    }
    else {
      masks = {
        checkedMask(RuleI(Housing, DefaultAccessEveryone), "Housing:DefaultAccessEveryone"),
        checkedMask(RuleI(Housing, DefaultAccessVisitor), "Housing:DefaultAccessVisitor"),
        checkedMask(RuleI(Housing, DefaultAccessAcquaintance), "Housing:DefaultAccessAcquaintance"),
        checkedMask(RuleI(Housing, DefaultAccessFriend), "Housing:DefaultAccessFriend"),
        checkedMask(RuleI(Housing, DefaultAccessTrustee), "Housing:DefaultAccessTrustee"),
        checkedMask(RuleI(Housing, DefaultAccessCoOwner), "Housing:DefaultAccessCoOwner"),
        checkedMask(RuleI(Housing, DefaultAccessOwner), "Housing:DefaultAccessOwner")
      };
    }
    writeAccessList(database, propertyId, masks, names);
  }
}
