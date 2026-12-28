#include "housingUpkeep.h"

#include "housingNeighborhoods.h"
#include "world_config.h"
#include "worlddb.h"
#include "zonelist.h"

#include "../common/eqemu_logsys.h"
#include "../common/housingEventTypes.h"
#include "../common/housingCopies.h"
#include "../common/housingLedger.h"
#include "../common/item_layer.h"
#include "../common/random.h"
#include "../common/repositories/character_parcels_repository.h"
#include "../common/rulesys.h"
#include "../common/servertalk.h"
#include "../common/strings.h"
#include "../common/timer.h"
#include "../common/zone_store.h"

#include <cstring>
#include <ctime>
#include <memory>
#include <stdexcept>

namespace housing {
  namespace {
    constexpr uint32 passMilliseconds = 10000;
    constexpr uint32 duePerPass = 500;
    constexpr uint32 crateOfEvictionDefinition = 31;
    constexpr const char *expiryNoticeSubject = "Escrow expired on personal plot - First Notice";
    constexpr const char *reclaimNotice = "Plots will pack up all items, send them to the owner, and become available for purchase again if its escrow has been expired for 90 days.";
    constexpr const char *guildExpiryNoticeSubject = "Escrow expired on guild plot - First Notice";
    constexpr const char *guildReclaimNotice = "Guild plots will pack up all items, send them to the owner, and become available for purchase again if you have less than 10 guild members or 90 days after escrow expires.";

    Timer passTimer;
    EQ::Random random;

    void sendEvent(EventType type, uint32 propertyId, const std::string &payload) {
      auto pack = std::make_unique<ServerPacket>(ServerOP_Housing, static_cast<uint32>(sizeof(ServerHousingEvent_Struct) + payload.size()));
      auto *event = reinterpret_cast<ServerHousingEvent_Struct *>(pack->pBuffer);
      event->event_type = static_cast<uint32>(type);
      event->target_kind = static_cast<uint32>(EventTarget::property);
      event->target_id = propertyId;
      event->origin_zone_id = 0;
      event->origin_instance_id = 0;
      event->property_id = propertyId;
      event->payload_size = static_cast<uint32>(payload.size());
      if (!payload.empty()) {
        memcpy(event->payload, payload.data(), payload.size());
      }
      ZSList::Instance()->SendPacketToBootedZones(pack.get());
    }

    void sendPropertyChanged(uint32 propertyId, const PropertyChangedPayload &owners) {
      sendEvent(EventType::propertyChanged, propertyId, std::string(reinterpret_cast<const char *>(&owners), sizeof(owners)));
    }

    std::map<uint32, PropertyRow> ancestry(const PropertyRow &property) {
      std::map<uint32, PropertyRow> chain{{property.id, property}};
      for (uint32 id = property.parent_id; id;) {
        if (chain.size() > maximumPropertyDepth) {
          throw std::runtime_error(fmt::format("property [{}] has an ancestor chain deeper than [{}]", property.id, maximumPropertyDepth));
        }
        auto rows = RealEstatePropertiesRepository::GetWhere(database, fmt::format("id = {}", id));
        if (rows.size() != 1) {
          throw std::runtime_error(fmt::format("property [{}] has ancestor [{}], which does not exist", property.id, id));
        }
        chain[id] = rows.front();
        id = rows.front().parent_id;
      }
      return chain;
    }

    std::map<uint32, uint8> chainTypes(const std::map<uint32, PropertyRow> &chain) {
      std::set<uint32> definitionIds;
      for (const auto &[id, property] : chain) {
        definitionIds.insert(property.definition_id);
      }
      return definitionTypes(content_db, definitionIds);
    }

    // The zone's composition: a zone root's zone long name, a neighborhood's own name, a plot's address.
    std::string plotName(const PropertyRow &plot) {
      const auto chain = ancestry(plot);
      const auto types = chainTypes(chain);
      std::vector<const PropertyRow *> path;
      for (const PropertyRow *current = &chain.at(plot.id);; current = &chain.at(current->parent_id)) {
        path.insert(path.begin(), current);
        if (!current->parent_id) {
          break;
        }
      }
      std::vector<std::string> parts;
      for (const PropertyRow *property : path) {
        switch (types.at(property->definition_id)) {
          case regularZoneType: {
            const uint32 zoneId = zoneTemplateOf(content_db, property->definition_id).zoneId;
            const char *longName = ZoneLongName(zoneId);
            if (!longName) {
              throw std::runtime_error(fmt::format("zone root [{}] names zone [{}], which has no zone row", property->id, zoneId));
            }
            parts.push_back(longName);
            break;
          }
          case neighborhoodType:
            parts = {property->name};
            break;
          case plotType:
          case guildPlotType: {
            auto address = query(content_db, fmt::format("SELECT address FROM real_estate_definitions WHERE id = {}", property->definition_id));
            parts.push_back(address.begin()[0]);
            break;
          }
          default:
            throw std::runtime_error(fmt::format("property [{}] is of definition type [{}], which no plot hangs from", property->id, types.at(property->definition_id)));
        }
      }
      return Strings::Join(parts, ", ");
    }

    // A plot under a zone root that is delisted, or with zone roots off, is dormant and its upkeep pauses (X3).
    bool dormant(const PropertyRow &plot) {
      const auto chain = ancestry(plot);
      const auto types = chainTypes(chain);
      const auto listedIds = definitionList(RuleS(Housing, ZoneRootDefinitions), "Housing:ZoneRootDefinitions");
      const std::set<uint32> listed(listedIds.begin(), listedIds.end());
      for (const auto &[id, property] : chain) {
        if (types.at(property.definition_id) == regularZoneType && (!RuleB(Housing, EnableZoneRoots) || !listed.count(property.definition_id))) {
          return true;
        }
      }
      return false;
    }

    bool ownerDeleted(uint32 characterId) {
      auto rows = query(database, fmt::format("SELECT COUNT(*) FROM character_data WHERE id = {} AND deleted_at IS NULL", characterId));
      return Strings::ToUnsignedInt(rows.begin()[0]) == 0;
    }

    // The records each property's list loses or changes, sent with its item list event so a zone showing them takes the
    // withdrawn ones out of the world (INT-30).
    using ListChanges = std::map<uint32, std::vector<ItemListChangedRecord>>;

    void withdrawRow(ListChanges &changes, const ItemRow &row) {
      changes[row.property_id].push_back(ItemListChangedRecord{row.id, row.property_id, row.item_id, 0, row.guid});
    }

    // A deleted owner's items are lost (Live, RCL-3): everything the plot and the properties under it hold leaves retired,
    // and the houses and crates under it go with their items.
    void loseContents(const PropertyRow &plot, ListChanges &changes) {
      std::set<uint32> under = descendants(database, plot.id);
      std::set<uint32> holders = under;
      holders.insert(plot.id);
      for (uint32 home : fixedHouses(database, plot.id)) {
        under.erase(home);
        query(database, fmt::format("UPDATE real_estate_properties SET upkeep_expired_time = 0 WHERE id = {}", home));
      }
      const std::string held = idList(holders);
      for (const auto &row : RealEstateItemsRepository::GetWhere(database, fmt::format("property_id IN ({}) AND placed = 1", held))) {
        withdrawRow(changes, row);
      }
      query(database, fmt::format(
        "DELETE r FROM real_estate_items r "
        "JOIN item_instances i ON i.guid_first = r.guid_first AND i.guid_second = r.guid_second AND i.guid_third = r.guid_third "
        "WHERE i.holder_type = 'real_estate' AND i.holder_id IN ({})",
        held
      ));
      if (ItemLayer::RetireWhere(database, fmt::format("holder_type = 'real_estate' AND holder_id IN ({})", held), ItemRetirement::CharacterDeleted) < 0) {
        throw std::runtime_error(fmt::format("the items of plot [{}] and of the properties under it could not be retired", plot.id));
      }
      if (under.empty()) {
        return;
      }
      const std::string list = idList(under);
      query(database, fmt::format("DELETE FROM real_estate_property_balances WHERE property_id IN ({})", list));
      query(database, fmt::format("DELETE FROM real_estate_access_groups WHERE property_id IN ({})", list));
      query(database, fmt::format("DELETE FROM real_estate_access_names WHERE property_id IN ({})", list));
      query(database, fmt::format("DELETE FROM real_estate_properties WHERE id IN ({})", list));
    }

    std::string ownerNameOf(const PropertyRow &plot) {
      auto owner = query(database, fmt::format("SELECT name FROM character_data WHERE id = {}", plot.owner_character_id));
      if (owner.RowCount() != 1) {
        throw std::runtime_error(fmt::format("plot [{}]'s owner [{}] is missing", plot.id, plot.owner_character_id));
      }
      return owner.begin()[0];
    }

    struct Reclaim {
      uint32 crateId = 0;
      bool ownCrate = false;
      // Houses that were empty and own crates that end empty give up their property.
      std::set<uint32> dropped;
      std::string recipient;
      int parcelSlot = INVALID_INDEX;
    };

    // A new Crate of Eviction, filled whatever its caps. Without a free parcel slot it is archived for the owner and has no item yet.
    uint32 packIntoEvictionCrate(const PropertyRow &plot, const std::string &ownerName, bool archived, ListChanges &changes) {
      auto segment = query(content_db, fmt::format("SELECT name_segment, type FROM real_estate_definitions WHERE id = {}", crateOfEvictionDefinition));
      if (segment.RowCount() != 1 || Strings::ToUnsignedInt(segment.begin()[1]) != movingCrateType) {
        throw std::runtime_error(fmt::format("definition [{}], the Crate of Eviction, is missing or is not a moving crate", crateOfEvictionDefinition));
      }
      // Named for its recipient, as Live named a disband's ('Crate of Eviction, Ashvarin'; AUD-45).
      auto inserted = query(database, fmt::format(
        "INSERT INTO real_estate_properties (parent_id, definition_id, owner_character_id, name, archived) VALUES (0, {}, {}, '{}', {})",
        crateOfEvictionDefinition, plot.owner_character_id, Strings::Escape(fmt::format("{}, {}", segment.begin()[0], ownerName)), archived ? 1 : 0
      ));
      const uint32 crateId = inserted.LastInsertedID();
      for (const auto &row : packPlotInto(database, plot.id, crateId)) {
        withdrawRow(changes, row);
      }
      return crateId;
    }

    // Reclaim (D7, RCL-1): Live packs the plot into its own crate, placed or stored, and sends that crate to the owner as a parcel
    // from the plot in the same act (2026-12-28, EQPOP-64). A plot without a crate that can take it all gets a Crate of Eviction.
    // A deleted owner gets nothing.
    Reclaim reclaim(const PropertyRow &plot, bool itemsLost, ListChanges &changes) {
      Reclaim done;
      changes[plot.id];
      if (itemsLost) {
        loseContents(plot, changes);
        releasePlot(database, plot.id);
        return done;
      }
      const auto crate = crateOfPlot(database, content_db, plot.id, false);
      const PackingLoad load = packingLoad(database, content_db, plot.id, crate);
      if (crate || load.rows > 0) {
        done.recipient = ownerNameOf(plot);
        done.parcelSlot = CharacterParcelsRepository::GetNextFreeParcelSlot(database, plot.owner_character_id, RuleI(Parcel, ParcelMaxItems));
        const std::string from = plotName(plot);
        auto parcel = [&]() { return ItemLocation::InHolder(ItemHolderType::Parcel, plot.owner_character_id, static_cast<uint16>(done.parcelSlot)); };
        done.ownCrate = crate && (!load.rows || (!load.overItemCap && !load.overHouseCap)) && done.parcelSlot != INVALID_INDEX;
        ItemGUID sent;
        if (done.ownCrate) {
          done.crateId = crate->property.id;
          PackedCrate packed = packIntoOwnCrate(database, content_db, content_db, plot.id, *crate, plot.owner_character_id, from);
          if (!ItemLayer::Update(database, *packed.item, parcel())) {
            throw std::runtime_error(fmt::format("crate [{}]'s item could not be moved to character [{}]'s parcels", done.crateId, plot.owner_character_id));
          }
          sent = packed.item->GetGUID();
          changes[crate->row.property_id];
          if (crate->row.placed) {
            withdrawRow(changes, crate->row);
          }
          for (const auto &row : packed.placed) {
            withdrawRow(changes, row);
          }
          done.dropped = std::move(packed.emptiedHouses);
          if (!packed.carriesProperty) {
            done.dropped.insert(done.crateId);
          }
        }
        else {
          done.crateId = packIntoEvictionCrate(plot, done.recipient, done.parcelSlot == INVALID_INDEX, changes);
          if (done.parcelSlot != INVALID_INDEX) {
            const auto owner = ItemLayer::OwnerOf(database, plot.owner_character_id);
            if (!owner) {
              throw std::runtime_error(fmt::format("plot [{}]'s owner [{}] can hold no items", plot.id, plot.owner_character_id));
            }
            const auto item = newCrateItem(content_db, content_db, crateOfEvictionDefinition, done.crateId);
            issueCrateItem(database, *item, done.crateId, parcel(), *owner);
            sent = item->GetGUID();
          }
        }
        if (done.parcelSlot != INVALID_INDEX) {
          writeItemParcel(database, plot.owner_character_id, done.parcelSlot, sent, from, fmt::format("Crate - {}", from));
        }
        changes[done.crateId];
      }
      releasePlot(database, plot.id);
      return done;
    }

    // A charge the escrow cannot cover in full locks what carries upkeep, as Live does (UPK-32): a placed house whose item has an
    // upkeep id is stamped, and every other placed item with one is stamped and stored. What is stamped already keeps its second,
    // and a house without upkeep is left alone (UPK-31). Returns the item lists that changed, with the records stored.
    ListChanges lockUpkeepContents(const PlotContents &contents, int64 now, std::set<uint32> &stampedHouses) {
      std::set<uint32> itemIds;
      for (const auto &row : contents.placedItems) {
        itemIds.insert(row.item_id);
      }
      const auto upkeepIds = chargedUpkeepIds(content_db, itemIds);
      const auto definitionIds = itemDefinitionIds(content_db, itemIds);
      std::set<uint32> deedDefinitions;
      for (const auto &[itemId, definitionId] : definitionIds) {
        if (definitionId) {
          deedDefinitions.insert(definitionId);
        }
      }
      const auto deedTypes = definitionTypes(content_db, deedDefinitions);
      std::set<uint32> stampedRows;
      std::set<uint32> storedRows;
      std::set<uint32> houses;
      ListChanges changedLists;
      for (const auto &row : contents.placedItems) {
        if (upkeepIds.at(row.item_id) <= 0) {
          continue;
        }
        if (!row.upkeep_expired_at) {
          stampedRows.insert(row.id);
          changedLists[row.property_id];
        }
        const uint32 definitionId = definitionIds.at(row.item_id);
        const uint8 deedType = definitionId ? deedTypes.at(definitionId) : 0;
        if (deedType != guildHallType && deedType != playerHouseType) {
          storedRows.insert(row.id);
          withdrawRow(changedLists, row);
        }
        else if (row.carried_property_id) {
          houses.insert(row.carried_property_id);
        }
      }
      if (!houses.empty()) {
        for (auto row : query(database, fmt::format("SELECT id FROM real_estate_properties WHERE id IN ({}) AND upkeep_expired_time = 0", idList(houses)))) {
          stampedHouses.insert(Strings::ToUnsignedInt(row[0]));
        }
      }
      if (!stampedHouses.empty()) {
        query(database, fmt::format("UPDATE real_estate_properties SET upkeep_expired_time = {} WHERE id IN ({})", now, idList(stampedHouses)));
      }
      if (!stampedRows.empty()) {
        query(database, fmt::format("UPDATE real_estate_items SET upkeep_expired_at = {} WHERE id IN ({})", now, idList(stampedRows)));
      }
      if (!storedRows.empty()) {
        query(database, fmt::format("UPDATE real_estate_items SET placed = 0 WHERE id IN ({})", idList(storedRows)));
      }
      return changedLists;
    }

    // Live mails the owner at the expiring second, the body the two chat lines (UPK-5, UPK-6); the sender is the server's own name.
    void mailExpiryNotice(uint32 characterId, const char *subject, const std::string &firstLine, const char *secondLine, int64 now) {
      const std::string sender = fmt::format("@{}@", Strings::ToLower(WorldConfig::get()->ShortName));
      query(database, fmt::format(
        "INSERT INTO mail (charid, timestamp, `from`, subject, body, `to`, status) VALUES ({}, {}, '{}', '{}', '{}', '', 1)",
        characterId, now, Strings::Escape(sender), Strings::Escape(subject), Strings::Escape(fmt::format("{}\n\n{}", firstLine, secondLine))
      ));
    }

    struct ChargeOutcome {
      bool changed = false;
      bool reclaimed = false;
      bool itemsLost = false;
      Reclaim reclaim;
      std::string noticeLine;
      const char *reclaimLine = reclaimNotice;
      std::string ownerName;
      ListChanges itemListsChanged;
      // The houses and crates that stood under a reclaimed plot: their interiors learn they are no longer in a yard (INT-38).
      std::set<uint32> propertiesUnder;
      std::set<uint32> homes;
      // The placed houses a charge stamped or whose plot it stamped: their records go out again and their interiors hear of it (AUD-38).
      std::set<uint32> housesChanged;
    };

    ChargeOutcome chargeProperty(uint32 propertyId, int64 now) {
      ChargeOutcome outcome;
      Transaction transaction(database);
      const PropertyRow plot = lockedProperty(database, propertyId);
      if (plot.next_upkeep_at <= 0 || plot.next_upkeep_at > now) {
        return outcome;
      }
      const uint8 type = definitionTypes(content_db, {plot.definition_id}).at(plot.definition_id);
      const bool guildPlot = type == guildPlotType;
      if (type != plotType && !guildPlot) {
        throw std::runtime_error(fmt::format("property [{}] has an upkeep clock but is of type [{}], not a plot", plot.id, type));
      }
      const int jitter = RuleI(Housing, UpkeepJitterSeconds);
      const int64 nextCharge = now + nextChargeDelay(RuleI(Housing, UpkeepIntervalSeconds), jitter, random.Int(-jitter, jitter));
      // With Housing:EnableUpkeep off a due plot pauses as a dormant one does: nothing charged, stamped or reclaimed (AUD-37).
      if (dormant(plot) || !RuleB(Housing, EnableUpkeep)) {
        query(database, fmt::format("UPDATE real_estate_properties SET upkeep_settled_at = FROM_UNIXTIME({}), next_upkeep_at = FROM_UNIXTIME({}) WHERE id = {}", now, nextCharge, plot.id));
        transaction.commit();
        return outcome;
      }
      outcome.changed = true;
      if (plot.upkeep_expired_time) {
        const bool deleted = !guildPlot && ownerDeleted(plot.owner_character_id);
        if (deleted || reclaimDue(plot.upkeep_expired_time, now, RuleI(Housing, UnpaidUpkeepEvictionDays))) {
          if (guildPlot) {
            LogError("Housing: guild plot [{}] has been expired since [{}] and is due for reclaim, but who receives a guild plot's Crate of Eviction is undecided; it is not reclaimed", plot.id, plot.upkeep_expired_time);
          }
          else {
            outcome.propertiesUnder = descendants(database, plot.id);
            outcome.homes = fixedHouses(database, plot.id);
            outcome.reclaim = reclaim(plot, deleted, outcome.itemListsChanged);
            outcome.reclaimed = true;
            outcome.itemsLost = deleted;
            transaction.commit();
            LogHousing("Reclaimed plot [{}] from character [{}]; {} crate [{}] in parcel slot [{}] (crate 0: nothing to send, or a deleted owner's items are lost; slot -1: it waits for room)",
              plot.id, plot.owner_character_id, outcome.reclaim.ownCrate ? "its own" : "a new", outcome.reclaim.crateId, outcome.reclaim.parcelSlot);
            return outcome;
          }
        }
      }
      const UpkeepCharge charge = settleUpkeep(database, content_db, plot, now);
      const PlotContents contents = placedUnder(database, content_db, plot);
      if (charge.escrowFellShort) {
        outcome.itemListsChanged = lockUpkeepContents(contents, now, outcome.housesChanged);
        if (!outcome.itemListsChanged.empty() || !outcome.housesChanged.empty()) {
          LogHousing("Plot [{}]'s escrow fell short of its charge; what carries upkeep on it is locked", plot.id);
        }
      }
      // Live expires the plot itself, with the notice, only at a charge that finds the escrow already empty (UPK-32).
      if (charge.escrowFoundEmpty && !plot.upkeep_expired_time) {
        query(database, fmt::format("UPDATE real_estate_properties SET upkeep_expired_time = {} WHERE id = {}", now, plot.id));
        // A house on an expired plot is closed whether it carries a stamp of its own or not (UPK-31).
        outcome.housesChanged.insert(contents.placedHouseIds.begin(), contents.placedHouseIds.end());
        if (!guildPlot) {
          auto owner = query(database, fmt::format("SELECT name FROM character_data WHERE id = {} AND deleted_at IS NULL", plot.owner_character_id));
          if (owner.RowCount() == 1) {
            outcome.ownerName = owner.begin()[0];
            outcome.noticeLine = fmt::format("Your player plot at {}'s escrow has expired!", plotName(plot));
            mailExpiryNotice(plot.owner_character_id, expiryNoticeSubject, outcome.noticeLine, reclaimNotice, now);
          }
        }
        else {
          // Live mails the guild's leader and prints the same two lines to them alone; no other member hears of it (UPK-23, UPK-28).
          auto leader = query(database, fmt::format(
            "SELECT c.id, c.name FROM guilds g JOIN character_data c ON c.id = g.leader AND c.deleted_at IS NULL WHERE g.id = {}", plot.guild_id));
          if (leader.RowCount() == 1) {
            auto row = leader.begin();
            outcome.ownerName = row[1];
            outcome.noticeLine = fmt::format("Your guild plot at {}'s escrow has expired!", plotName(plot));
            outcome.reclaimLine = guildReclaimNotice;
            mailExpiryNotice(Strings::ToUnsignedInt(row[0]), guildExpiryNoticeSubject, outcome.noticeLine, guildReclaimNotice, now);
          }
          else {
            LogHousing("Guild plot [{}] expired and guild [{}] has no leader to mail", plot.id, plot.guild_id);
          }
        }
        LogHousing("Plot [{}] found its escrow empty and is expired at [{}]", plot.id, now);
      }
      query(database, fmt::format("UPDATE real_estate_properties SET next_upkeep_at = FROM_UNIXTIME({}), revision = revision + 1 WHERE id = {}", nextCharge, plot.id));
      transaction.commit();
      return outcome;
    }

    void chargeDueUpkeep() {
      const int64 now = static_cast<int64>(std::time(nullptr));
      std::vector<std::pair<uint32, PropertyRow>> due;
      for (const auto &row : RealEstatePropertiesRepository::GetWhere(database, fmt::format(
        "next_upkeep_at IS NOT NULL AND next_upkeep_at <= FROM_UNIXTIME({}) ORDER BY next_upkeep_at LIMIT {}", now, duePerPass))) {
        due.emplace_back(row.id, row);
      }
      bool ownershipChanged = false;
      for (const auto &[id, before] : due) {
        ChargeOutcome outcome;
        try {
          outcome = chargeProperty(id, now);
        }
        catch (const std::exception &error) {
          LogError("Housing: the upkeep charge of property [{}] failed: {}", id, error.what());
          continue;
        }
        if (!outcome.changed) {
          continue;
        }
        if (!outcome.ownerName.empty()) {
          ZSList::Instance()->SendEmoteMessageRaw(outcome.ownerName.c_str(), 0, AccountStatus::Player, Chat::White, outcome.noticeLine.c_str());
          ZSList::Instance()->SendEmoteMessageRaw(outcome.ownerName.c_str(), 0, AccountStatus::Player, Chat::White, outcome.reclaimLine);
        }
        if (outcome.reclaimed) {
          ownershipChanged = true;
          sendPropertyChanged(id, PropertyChangedPayload{before.owner_character_id, 0, before.guild_id, 0});
          if (outcome.reclaim.crateId && !outcome.reclaim.ownCrate) {
            sendPropertyChanged(outcome.reclaim.crateId, PropertyChangedPayload{0, before.owner_character_id, 0, 0});
          }
          const uint32 ownerAfter = outcome.itemsLost ? 0 : before.owner_character_id;
          for (uint32 under : outcome.propertiesUnder) {
            const bool gone = outcome.homes.count(under) || outcome.reclaim.dropped.count(under);
            sendPropertyChanged(under, PropertyChangedPayload{before.owner_character_id, gone ? 0 : ownerAfter, 0, 0});
          }
          if (outcome.reclaim.parcelSlot != INVALID_INDEX) {
            auto pack = std::make_unique<ServerPacket>(ServerOP_ParcelDelivery, static_cast<uint32>(sizeof(Parcel_Struct)));
            auto *delivery = reinterpret_cast<Parcel_Struct *>(pack->pBuffer);
            delivery->item_slot = static_cast<uint32>(outcome.reclaim.parcelSlot);
            strn0cpy(delivery->send_to, outcome.reclaim.recipient.c_str(), sizeof(delivery->send_to));
            ZSList::Instance()->SendPacketToBootedZones(pack.get());
          }
        }
        else {
          sendPropertyChanged(id, PropertyChangedPayload{before.owner_character_id, before.owner_character_id, before.guild_id, before.guild_id});
          for (uint32 house : outcome.housesChanged) {
            sendPropertyChanged(house, PropertyChangedPayload{before.owner_character_id, before.owner_character_id, before.guild_id, before.guild_id});
          }
        }
        for (const auto &[holder, records] : outcome.itemListsChanged) {
          sendEvent(EventType::itemListChanged, holder, itemListChangedPayload(records));
        }
      }
      if (ownershipChanged) {
        balanceNeighborhoods();
      }
    }
  }

  bool startUpkeep() {
    try {
      validateUpkeepClock(RuleI(Housing, UpkeepIntervalSeconds), RuleI(Housing, UpkeepJitterSeconds));
      if (RuleI(Housing, UnpaidUpkeepEvictionDays) < 0) {
        throw std::invalid_argument(fmt::format("Housing:UnpaidUpkeepEvictionDays is [{}]; it must be 0 (never) or more", RuleI(Housing, UnpaidUpkeepEvictionDays)));
      }
    }
    catch (const std::exception &error) {
      LogError("Housing: {}", error.what());
      return false;
    }
    return true;
  }

  void processUpkeep() {
    if (!passTimer.Enabled()) {
      passTimer.Start(passMilliseconds);
    }
    else if (!passTimer.Check()) {
      return;
    }
    try {
      chargeDueUpkeep();
    }
    catch (const std::exception &error) {
      LogError("Housing: the upkeep pass failed and is tried again at the next: {}", error.what());
    }
  }
}
