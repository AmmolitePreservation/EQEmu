#include "housingPlacement.h"

#include "housing.h"
#include "housingAccess.h"
#include "housingCatalog.h"
#include "housingContainers.h"
#include "housingEvents.h"
#include "housingGeometry.h"
#include "housingHandlers.h"
#include "housingItemTail.h"
#include "housingNpcItems.h"
#include "housingWorldObjects.h"

#include "../../common/eqemu_logsys.h"
#include "../../common/housingChildOrder.h"
#include "../../common/housingLedger.h"
#include "../../common/item_layer.h"
#include "../../common/patches/rof2.h"
#include "../../common/strings.h"
#include "../client.h"
#include "../guild_mgr.h"
#include "../npc.h"
#include "../zonedb.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>

namespace housing {
  namespace {
    bool isGuildTrophy(const EQ::ItemHousingTail &tail) {
      return tail.trophyBenefitId >= 0 && tail.placeable & (typeBit(DefinitionType::guildHall) | typeBit(DefinitionType::guildPlot));
    }

    // 0x46, as the client asks it of a guild's plot and all under it: a member whose rank may modify trophies, or a GM.
    bool guildTrophiesLocked(Client *client, const Property &property, const PropertyLookup &lookup) {
      const Property *guildPlot = ancestorOfType(property, typeBit(DefinitionType::guildPlot), false, lookup);
      if (!guildPlot || !activeGuildId(*guildPlot) || client->GetGM()) {
        return false;
      }
      return !inOwningGuild(client, property, lookup)
        || !guild_mgr.CheckPermission(client->GuildID(), client->GuildRank(), GUILD_ACTION_REAL_ESTATE_MODIFY_TROPHIES);
    }

    constexpr size_t placeRequestSize = 60;
    constexpr size_t commitSize = 96;
    constexpr size_t storeRequestSize = 48;
    constexpr size_t houseSwapSize = 24;
    constexpr size_t guidLength = 0x14;
    constexpr uint32 none = 0xFFFFFFFF;
    constexpr uint32 possessionsType = 0;

    enum class StorageDestination : uint32 { closet = 2, shed = 3, crate = 6 };

    // A request the server turns down with an 0x1228 code.
    struct ItemRefusal : std::runtime_error {
      ItemRefusal(ItemResult result, const std::string &reason) : std::runtime_error(reason), result(result) {}
      ItemResult result;
    };

    // Fresh property and item rows around the properties a request touches; the session's copies for the rest of the tree.
    struct View {
      std::map<uint32, Property> properties;
      std::map<uint32, std::vector<PlacedItem>> rows;
      std::map<uint32, AccessList> lists;

      PropertyLookup lookup() const {
        return [this](uint32 id) -> const Property * {
          auto found = properties.find(id);
          return found == properties.end() ? nullptr : &found->second;
        };
      }

      AccessListLookup listOf() const {
        return [this](uint32 id) -> const AccessList * {
          auto found = lists.find(id);
          return found == lists.end() ? nullptr : &found->second;
        };
      }

      std::vector<const Property *> childrenOf(uint32 id) const {
        std::vector<const Property *> children;
        for (const auto &[childId, property] : properties) {
          if (property.parent_id == id) {
            children.push_back(&property);
          }
        }
        return children;
      }

      const std::vector<PlacedItem> &rowsOf(uint32 id) const {
        static const std::vector<PlacedItem> empty;
        auto found = rows.find(id);
        return found == rows.end() ? empty : found->second;
      }

      bool holdsContents(uint32 id) const {
        return !rowsOf(id).empty() || !childrenOf(id).empty();
      }

      const Property &at(uint32 id) const {
        auto found = properties.find(id);
        if (found == properties.end()) {
          throw std::runtime_error(fmt::format("property [{}] is not in the request's view", id));
        }
        return found->second;
      }
    };

    View viewOf(const Session &state, const std::set<uint32> &focus) {
      View view;
      view.properties = state.properties;
      std::set<uint32> loaded(focus);
      for (auto &property : propertiesById(focus)) {
        view.properties[property.id] = property;
      }
      std::set<uint32> generation(focus);
      for (int depth = 0; depth < 2 && !generation.empty(); depth++) {
        std::set<uint32> next;
        for (auto &child : propertiesChildOf(generation)) {
          view.properties[child.id] = child;
          next.insert(child.id);
          loaded.insert(child.id);
        }
        generation = next;
      }
      for (uint32 id : focus) {
        if (!view.properties.count(id)) {
          throw std::runtime_error(fmt::format("property [{}] does not exist", id));
        }
      }
      for (auto &row : itemsOf(loaded)) {
        view.rows[row.property_id].push_back(row);
      }
      // The access lists too: another zone may have changed them since this one's session was built.
      std::set<uint32> judged(loaded);
      for (uint32 id : loaded) {
        for (uint32 parent = view.at(id).parent_id; parent && view.properties.count(parent); parent = view.at(parent).parent_id) {
          if (!judged.insert(parent).second) {
            break;
          }
        }
      }
      view.lists = accessLists(judged);
      return view;
    }

    // The item a request is about: an inventory instance, or a row of a property.
    struct Candidate {
      std::unique_ptr<EQ::ItemInstance> instance;
      const EQ::ItemData *item = nullptr;
      const EQ::ItemHousingTail *tail = nullptr;
      std::optional<PlacedItem> row;
      int16 inventorySlot = -1;
      std::optional<Property> carried;
      CarriedKind kind = CarriedKind::none;
      bool containerHoldsItems = false;
      std::string guid;
    };

    CarriedKind kindOf(uint8 definitionType) {
      switch (definitionType) {
        case playerHouseType:
          return CarriedKind::house;
        case guildHallType:
          return CarriedKind::guildHall;
        case movingCrateType:
          return CarriedKind::crate;
        default:
          throw std::runtime_error(fmt::format("an item names real estate of definition type [{}], which no item creates", definitionType));
      }
    }

    void describeCarrier(Candidate &candidate) {
      candidate.tail = EQ::placeableTail(candidate.item->ID);
      const uint32 carriedId = candidate.instance->GetRealEstateID();
      if (carriedId) {
        auto carried = propertiesById({carriedId});
        if (carried.size() != 1) {
          throw std::runtime_error(fmt::format("item [{}] names property [{}], which does not exist", candidate.item->ID, carriedId));
        }
        candidate.carried = carried.front();
        candidate.kind = kindOf(static_cast<uint8>(typeOf(*candidate.carried)));
      }
      else if (candidate.tail && candidate.tail->realEstateDefinitionId > 0) {
        const Definition *definition = catalog().definition(static_cast<uint32>(candidate.tail->realEstateDefinitionId));
        if (!definition) {
          throw std::runtime_error(fmt::format("item [{}] creates definition [{}], which does not exist", candidate.item->ID, candidate.tail->realEstateDefinitionId));
        }
        candidate.kind = kindOf(definition->row.type);
      }
    }

    Candidate inventoryCandidate(Client *client, const ItemRequest &request) {
      if (request.location.type != possessionsType) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("location type [{}] is not the character's possessions", request.location.type));
      }
      const uint32 slot = RoF2::HousingItemLocationToServerSlot(request.location.type, request.location.slot, request.location.subIndex, request.location.augIndex);
      if (slot == static_cast<uint32>(EQ::invslot::SLOT_INVALID)) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("location [{}, {}, {}] names no slot", request.location.slot, request.location.subIndex, request.location.augIndex));
      }
      // The client offers only what the character carries, never what it wears: removing a worn item here would leave its
      // stats applied (AUD-31).
      const int16 carriedSlot = static_cast<int16>(slot);
      const bool carried = (carriedSlot >= EQ::invslot::GENERAL_BEGIN && carriedSlot <= EQ::invslot::GENERAL_END) || carriedSlot == EQ::invslot::slotCursor
        || (carriedSlot >= EQ::invbag::GENERAL_BAGS_BEGIN && carriedSlot <= EQ::invbag::GENERAL_BAGS_END);
      if (!carried) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("slot [{}] is not a general slot, a bag in one or the cursor", slot));
      }
      const EQ::ItemInstance *held = client->GetInv().GetItem(static_cast<int16>(slot));
      if (!held || !held->HasGUID() || ItemGUIDText(held->GetGUID()) != request.guid) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("slot [{}] does not hold item [{}]", slot, request.guid));
      }
      Candidate candidate;
      candidate.instance.reset(held->Clone());
      candidate.item = held->GetItem();
      candidate.inventorySlot = static_cast<int16>(slot);
      candidate.containerHoldsItems = held->IsClassBag() && held->GetTotalItemCount() > 1;
      candidate.guid = request.guid;
      describeCarrier(candidate);
      return candidate;
    }

    Candidate rowCandidate(const Session &state, const ItemRequest &request) {
      if (!state.properties.count(request.propertyId)) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("property [{}] is not one this zone sent", request.propertyId));
      }
      auto row = placedItem(request.propertyId, request.recordId);
      if (!row || ItemGUIDText(row->guid) != request.guid) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("record [{}] of property [{}] is not item [{}]", request.recordId, request.propertyId, request.guid));
      }
      Candidate candidate;
      candidate.instance = itemInstance(*row);
      if (!candidate.instance) {
        throw std::runtime_error(fmt::format("record [{}] holds item [{}], which does not exist", row->id, row->item_id));
      }
      candidate.item = candidate.instance->GetItem();
      candidate.row = row;
      candidate.guid = request.guid;
      describeCarrier(candidate);
      return candidate;
    }

    Candidate candidateFor(Client *client, const Session &state, const ItemRequest &request) {
      return request.propertyId == none ? inventoryCandidate(client, request) : rowCandidate(state, request);
    }

    // The properties an act changes, locked in ascending id order so two zones acting on the same pair never wait on each
    // other (AUD-32); std::set iterates in that order.
    std::map<uint32, Property> lockProperties(const std::set<uint32> &ids) {
      std::map<uint32, Property> locked;
      for (uint32 id : ids) {
        locked[id] = lockedProperty(database, id);
      }
      return locked;
    }

    // A row candidate read again under its property's lock: another zone may have moved or changed the row since the
    // request was judged, and a row no longer where it was, or a stack that no longer holds the quantity, refuses the act (AUD-32).
    void rereadRow(const Session &state, Candidate &candidate, uint32 quantity) {
      if (!candidate.row) {
        return;
      }
      ItemRequest request;
      request.guid = candidate.guid;
      request.location = WireItemLocation{};
      request.propertyId = candidate.row->property_id;
      request.recordId = candidate.row->id;
      request.quantity = 0;
      const uint32 lockedCarried = candidate.carried ? candidate.carried->id : 0;
      candidate = rowCandidate(state, request);
      if ((candidate.carried ? candidate.carried->id : 0) != lockedCarried) {
        throw ItemRefusal(ItemResult::failed, fmt::format("record [{}] carries another property than the one locked", candidate.row->id));
      }
      const int16 charges = candidate.instance->GetCharges();
      if (candidate.instance->IsStackable() && quantity > static_cast<uint32>(std::max<int16>(charges, 1))) {
        throw ItemRefusal(ItemResult::failed, fmt::format("record [{}]'s stack of [{}] can no longer give [{}]", candidate.row->id, charges, quantity));
      }
    }

    bool isAncestor(uint32 ancestorId, const Property &property, const PropertyLookup &lookup) {
      const Property *current = property.parent_id ? lookup(property.parent_id) : nullptr;
      for (int depth = 0; current && depth <= 10; depth++) {
        if (current->id == ancestorId) {
          return true;
        }
        current = current->parent_id ? lookup(current->parent_id) : nullptr;
      }
      return false;
    }

    struct FoundCrate {
      Property property;
      bool placed = false;
    };

    std::optional<FoundCrate> firstCrateOf(uint32 rootId) {
      std::map<uint32, Property> subtree;
      std::set<uint32> generation{rootId};
      for (int depth = 0; depth < 10 && !generation.empty(); depth++) {
        std::set<uint32> next;
        for (auto &child : propertiesChildOf(generation)) {
          next.insert(child.id);
          subtree[child.id] = child;
        }
        generation = next;
      }
      std::map<uint32, uint32> parentOf;
      std::set<uint32> crates;
      std::set<uint32> holders{rootId};
      for (const auto &[id, property] : subtree) {
        parentOf[id] = property.parent_id;
        holders.insert(id);
        if (typeOf(property) == DefinitionType::movingCrate) {
          crates.insert(id);
        }
      }
      std::set<uint32> placedCarriers;
      for (const auto &row : itemsOf(holders)) {
        if (row.placed && row.carried_property_id) {
          placedCarriers.insert(row.carried_property_id);
        }
      }
      const uint32 crateId = firstCrateUnder(rootId, parentOf, crates, placedCarriers);
      if (!crateId) {
        return std::nullopt;
      }
      return FoundCrate{subtree.at(crateId), placedCarriers.count(crateId) != 0};
    }

    const Property *placedCrateIn(const View &view, uint32 propertyId) {
      for (const Property *child : view.childrenOf(propertyId)) {
        if (typeOf(*child) != DefinitionType::movingCrate) {
          continue;
        }
        for (const auto &row : view.rowsOf(propertyId)) {
          if (row.placed && row.carried_property_id == child->id) {
            return child;
          }
        }
      }
      return nullptr;
    }

    // A stored or placed row merges only into a stack of its own placer, as RoF2's between-properties set keys it (AUD-2); an item
    // from inventory into the mover's.
    uint32 mergeOwnerFor(Client *client, const Candidate &candidate) {
      return candidate.row ? candidate.row->owner_character_id : client->CharacterID();
    }

    // A stored stack of the item and placer that still has room. Live tops it up and stores what is left over as a record of
    // its own, with nothing said (PLC-28, PLC-18); the client asks only that the stack holds fewer than its maximum (0x5b54b0).
    const PlacedItem *mergeTarget(const View &view, const Candidate &candidate, uint32 destinationId, uint32 ownerId) {
      if (!candidate.instance->IsStackable()) {
        return nullptr;
      }
      for (const auto &row : view.rowsOf(destinationId)) {
        if (row.placed || row.item_id != candidate.item->ID || row.owner_character_id != ownerId || (candidate.row && row.id == candidate.row->id)) {
          continue;
        }
        if (row.charges < candidate.item->StackSize) {
          return &row;
        }
      }
      return nullptr;
    }

    uint32 roomIn(const PlacedItem &stack, const Candidate &candidate, uint32 quantity) {
      return std::min<uint32>(quantity, static_cast<uint32>(candidate.item->StackSize - stack.charges));
    }

    bool movesWhole(const Candidate &candidate, uint32 quantity) {
      return !candidate.instance->IsStackable() || quantity >= static_cast<uint32>(std::max<int16>(candidate.instance->GetCharges(), 1));
    }

    // Live places exactly one item from a stack, carried or stored, and asks no quantity (REC-20, PLC-26); a placed record
    // moves whole.
    uint32 movingQuantity(const Candidate &candidate, const ItemRequest &request, bool placing) {
      const int16 charges = candidate.instance->GetCharges();
      if (!candidate.instance->IsStackable()) {
        return 1;
      }
      if (placing) {
        return candidate.row && candidate.row->placed ? static_cast<uint32>(std::max<int16>(charges, 1)) : 1;
      }
      if (request.quantity == 0) {
        return static_cast<uint32>(std::max<int16>(charges, 1));
      }
      if (request.quantity > static_cast<uint32>(charges)) {
        throw ItemRefusal(ItemResult::failed, fmt::format("a stack of [{}] cannot give [{}]", charges, request.quantity));
      }
      return request.quantity;
    }

    PlacementFacts factsFor(Client *client, const View &view, const Candidate &candidate, const Property &destination, bool intoStorage, uint32 quantity) {
      const auto lookup = view.lookup();
      const auto listOf = view.listOf();
      const DefinitionType destinationType = typeOf(destination);
      const Definition *definition = catalog().definition(destination.definition_id);
      if (!definition) {
        throw std::runtime_error(fmt::format("property [{}] names unknown definition [{}]", destination.id, destination.definition_id));
      }
      const uint32 expansions = client->GetPP().expansions;
      const uint32 carriedId = candidate.carried ? candidate.carried->id : 0;
      PlacementFacts facts;
      facts.source = !candidate.row ? PlacementSource::inventory
        : candidate.row->property_id == destination.id ? PlacementSource::sameProperty : PlacementSource::otherProperty;
      facts.houseOfThule = expansions & houseOfThule;
      facts.veilOfAlaris = expansions & veilOfAlaris;
      facts.underGuildPlot = ancestorOfType(destination, typeBit(DefinitionType::guildPlot), false, lookup) != nullptr;
      const Property *plot = ancestorOfType(destination, typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot), false, lookup);
      facts.plotUpkeepExpired = plot && plot->upkeep_expired_time;
      facts.placeable = candidate.tail && candidate.tail->placeable;
      facts.intoOwnProperty = carriedId && (destination.id == carriedId || isAncestor(carriedId, destination, lookup));
      // A zone root holds plots only: nothing is placed outside a plot there, the Regular Zone items included (Q4).
      facts.allowedHere = destinationType == DefinitionType::movingCrate ? facts.placeable
        : destinationType != DefinitionType::regularZone && facts.placeable && (candidate.tail->placeable & typeBit(destinationType));
      facts.carried = candidate.kind;
      facts.carriedHoldsItems = carriedId && view.holdsContents(carriedId);
      facts.carriedHouseHoldsPlacedCrate = carriedId && isHouseKind(candidate.kind) && placedCrateIn(view, carriedId);
      facts.intoStorage = intoStorage;
      facts.fromPlaced = candidate.row && candidate.row->placed;
      facts.destinationIsCrate = destinationType == DefinitionType::movingCrate;
      for (const Property *child : view.childrenOf(destination.id)) {
        const DefinitionType childType = typeOf(*child);
        if (child->id == carriedId || (childType != DefinitionType::playerHouse && childType != DefinitionType::guildHall)) {
          continue;
        }
        facts.destinationHouses++;
        for (const auto &row : view.rowsOf(destination.id)) {
          if (row.placed && row.carried_property_id == child->id) {
            facts.destinationPlacedHouses++;
          }
        }
        if (view.holdsContents(child->id)) {
          facts.crateHoldsNonEmptyHouse = facts.destinationIsCrate;
        }
      }
      facts.carriedIsChild = carriedId && candidate.carried->parent_id == destination.id;
      facts.maxHouses = definition->maxChildren;
      // Only placing tests the crate limit (0x5b48b0), so only placing walks the plot and the carried house for crates.
      if (!intoStorage && plot && (candidate.kind == CarriedKind::crate || isHouseKind(candidate.kind))) {
        const auto plotCrate = firstCrateOf(plot->id);
        facts.plotHoldsOtherCrate = plotCrate && plotCrate->property.id != carriedId;
        facts.carriedHouseHoldsCrate = carriedId && isHouseKind(candidate.kind) && firstCrateOf(carriedId).has_value();
      }
      // A stored stack that gives one item to a placement keeps its entry, so it still counts (PLC-26).
      const bool keepsRow = !intoStorage && candidate.row && !candidate.row->placed && !movesWhole(candidate, quantity);
      facts.splitsStack = keepsRow && candidate.row->property_id == destination.id;
      for (const auto &row : view.rowsOf(destination.id)) {
        if (candidate.row && row.id == candidate.row->id && !keepsRow) {
          continue;
        }
        const EQ::ItemHousingTail *tail = EQ::placeableTail(row.item_id);
        if (tail && tail->placeable) {
          facts.realEstateCount++;
        }
        else {
          facts.vaultCount++;
        }
        if (isNpcItemId(row.item_id)) {
          facts.npcCount++;
        }
        if (row.item_id == candidate.item->ID) {
          facts.sameItemCount++;
        }
      }
      facts.maxItems = definition->row.max_items;
      facts.maxNonRealEstateItems = definition->row.max_non_real_estate_items;
      facts.npcItem = isNpcItemId(candidate.item->ID);
      facts.npcCap = definition->maxNpcItems;
      facts.mergesIntoStack = intoStorage && mergeTarget(view, candidate, destination.id, mergeOwnerFor(client, candidate));
      facts.containerHoldsItems = candidate.containerHoldsItems;
      const bool destinationCarriesUpkeep = destinationType == DefinitionType::playerHouse || destinationType == DefinitionType::guildHall || destinationType == DefinitionType::movingCrate;
      // A record's own stamp refuses nothing: Live places an item its expiry stored once the plot is paid (UPK-24).
      facts.itemUpkeepExpired = (candidate.carried && candidate.carried->upkeep_expired_time) || (destinationCarriesUpkeep && destination.upkeep_expired_time);
      const Permission add = isHouseKind(candidate.kind) ? Permission::addHouse : candidate.kind == CarriedKind::crate ? Permission::addCrate : Permission::addItem;
      facts.mayAdd = permitted(client, add, destination, lookup, listOf);
      if (candidate.row) {
        const Property &holder = view.at(candidate.row->property_id);
        facts.mayMove = permitted(client, Permission::moveItem, destination, lookup, listOf);
        facts.mayRemoveHouse = permitted(client, Permission::removeHouse, destination, lookup, listOf);
        const uint32 plotTypes = typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot);
        const Property *sourcePlot = ancestorOfType(holder, plotTypes, false, lookup);
        const Property *destinationPlot = ancestorOfType(destination, plotTypes, false, lookup);
        facts.crossPlot = facts.source == PlacementSource::otherProperty && (!sourcePlot || !destinationPlot || sourcePlot->id != destinationPlot->id);
        facts.sourceUpkeepExpired = !client->GetGM() && holder.upkeep_expired_time;
        facts.sourceIsPlot = sourcePlot && sourcePlot->id == holder.id;
        if (facts.crossPlot) {
          const bool carriesItems = candidate.carried && view.holdsContents(candidate.carried->id);
          facts.sourceRemoveResult = pickUpAccessResult(pickUpAccessFacts(client, holder, candidate.carried ? &*candidate.carried : nullptr, carriesItems,
            *candidate.row, *candidate.item, sourcePlot, lookup, listOf));
        }
      }
      facts.maxPerRealEstate = candidate.tail ? candidate.tail->maxPerRealEstate : -1;
      if (candidate.tail && candidate.tail->trophyBenefitId >= 0) {
        facts.personalTrophy = candidate.tail->placeable & (typeBit(DefinitionType::playerHouse) | typeBit(DefinitionType::plot));
        facts.guildTrophy = isGuildTrophy(*candidate.tail);
        facts.ownsDestination = client->GetGM() || (plot && plot->owner_character_id == client->CharacterID());
        facts.itemNamesOwner = candidate.row && candidate.row->owner_character_id;
        facts.guildTrophiesLocked = guildTrophiesLocked(client, destination, lookup);
      }
      return facts;
    }

    ItemResult judge(Client *client, const View &view, const Candidate &candidate, const Property &destination, bool intoStorage, uint32 quantity) {
      // An NPC item the catalog has no usable row for spawns nothing, so it stays in inventory or storage (the catalog logged it at load).
      if (!intoStorage && isNpcItemId(candidate.item->ID) && !catalog().npcItem(candidate.item->ID)) {
        LogHousing("[{}] tried to place NPC item [{}], which has no usable real_estate_npc_items row", client->GetCleanName(), candidate.item->ID);
        return ItemResult::notPlaceable;
      }
      return placementResult(factsFor(client, view, candidate, destination, intoStorage, quantity));
    }

    // The plot whose region holds the point, else the current property (the client's fallback, 0x4b2bf0, 0x4b2f40).
    uint32 propertyAt(const Session &state, float x, float y, float z) {
      for (uint32 id : state.hostedIds) {
        const auto box = catalog().regionBoxOf(state.properties.at(id).definition_id);
        if (box && regionContains(*box, x, y, z)) {
          return id;
        }
      }
      return state.currentPropertyId;
    }

    std::vector<std::pair<uint32, uint32>> regionPlots(const Session &state) {
      std::vector<std::pair<uint32, uint32>> plots;
      for (uint32 id : state.hostedIds) {
        const Definition *definition = catalog().definition(state.properties.at(id).definition_id);
        if (definition && definition->row.area_id) {
          plots.emplace_back(definition->row.area_id, id);
        }
      }
      return plots;
    }

    // The owner of the plot the property stands on; a guild plot's houses have none (Live: halls carry no owner).
    uint32 ownerFor(const Property &destination, const PropertyLookup &lookup) {
      const Property *plot = ancestorOfType(destination, typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot), false, lookup);
      if (plot) {
        return typeOf(*plot) == DefinitionType::plot ? plot->owner_character_id : 0;
      }
      return destination.owner_character_id;
    }

    // Puts the real estate an item carries (or creates the real estate a house or crate item makes) under the destination.
    void attachCarried(Candidate &candidate, PlacedItem &row, const Property &destination, const PropertyLookup &lookup, std::set<uint32> &changed) {
      if (candidate.kind == CarriedKind::none) {
        return;
      }
      const uint32 owner = ownerFor(destination, lookup);
      if (candidate.carried) {
        query(database, fmt::format(
          "UPDATE real_estate_properties SET parent_id = {}, owner_character_id = {}, name = '', archived = 0, revision = revision + 1 WHERE id = {}",
          destination.id, owner, candidate.carried->id
        ));
        changed.insert(candidate.carried->id);
        return;
      }
      auto created = query(database, fmt::format(
        "INSERT INTO real_estate_properties (parent_id, definition_id, owner_character_id, container_guid_first, container_guid_second, container_guid_third) "
        "VALUES ({}, {}, {}, {}, {}, {})",
        destination.id, candidate.tail->realEstateDefinitionId, owner, row.guid.first, row.guid.second, row.guid.third
      ));
      const uint32 propertyId = static_cast<uint32>(created.LastInsertedID());
      // A property-carrying item is No Trade per instance for as long as it carries one (STT-6).
      candidate.instance->SetAttuned(true);
      candidate.instance->SetRealEstateID(propertyId);
      if (!ItemLayer::Update(database, *candidate.instance, ItemLocation::InRealEstate(destination.id))) {
        throw std::runtime_error(fmt::format("item [{}] could not be bound to its new property [{}]", candidate.item->ID, propertyId));
      }
      row.attuned = 1;
      row.carried_property_id = propertyId;
      changed.insert(propertyId);
    }

    // An update in place keeps the row's id, so any look stored for it survives (NPC-19).
    void updateRow(const PlacedItem &row) {
      if (!ItemLayer::MoveRow(database, row.guid, ItemLocation::InRealEstate(row.property_id))) {
        throw std::runtime_error(fmt::format("record [{}] could not move to property [{}]", row.id, row.property_id));
      }
      queryOneRow(database, fmt::format(
        "UPDATE real_estate_items SET owner_character_id = {}, placed = {}, heading = {}, pitch = {}, roll = {}, scale = {}, x = {}, y = {}, z = {} WHERE id = {}",
        row.owner_character_id, row.placed, row.heading, row.pitch, row.roll, row.scale, row.x, row.y, row.z, row.id
      ));
    }

    // The housing side of an item its property already holds, before the row is inserted. Never placed, it has Live's
    // all-zero transform (REC-11).
    PlacedItem rowFor(const EQ::ItemInstance &item, uint32 propertyId, uint32 placerId) {
      PlacedItem row{};
      row.guid = item.GetGUID();
      row.owner_character_id = placerId;
      row.property_id = propertyId;
      row.item_id = item.GetID();
      row.charges = item.GetCharges();
      row.attuned = item.IsAttuned();
      row.carried_property_id = item.GetRealEstateID();
      return row;
    }

    // Moves the candidate's item into the property's holder, or issues a new item there for part of its stack and lowers
    // the stack by that part. Either way the candidate's instance is the item the property holds afterwards.
    void holdIn(Client *client, Candidate &candidate, uint32 propertyId, bool whole, uint32 quantity) {
      const ItemLocation held = ItemLocation::InRealEstate(propertyId);
      if (whole) {
        if (!ItemLayer::Update(database, *candidate.instance, held)) {
          throw std::runtime_error(fmt::format("item [{}] could not move to property [{}]", candidate.item->ID, propertyId));
        }
        return;
      }
      const ItemGUID source = candidate.instance->GetGUID();
      const int16 remaining = static_cast<int16>(candidate.instance->GetCharges() - quantity);
      ItemLayer::ClearGUID(*candidate.instance);
      candidate.instance->SetCharges(static_cast<int16>(quantity));
      if (!ItemLayer::Save(database, *candidate.instance, held, client->ItemOwner()) || !ItemLayer::SetCharges(database, source, remaining)) {
        throw std::runtime_error(fmt::format("[{}] of item [{}] could not be split off into property [{}]", quantity, candidate.item->ID, propertyId));
      }
    }

    // Live gives an item that does not stack a new GUID when its stored record is placed in the property that stores it:
    // the record stays and the item under it is issued anew. A stored single of a stackable item, an item coming from a
    // crate or another property, and a placed item set down again all keep theirs (REC-20).
    bool takesNewGUID(const Candidate &candidate, uint32 destinationId) {
      return candidate.row && !candidate.row->placed && candidate.row->property_id == destinationId && !candidate.instance->IsStackable();
    }

    void reissueStored(Client *client, Candidate &candidate) {
      const ItemGUID stored = candidate.instance->GetGUID();
      if (!ItemLayer::Reissue(database, *candidate.instance, ItemLocation::InRealEstate(candidate.row->property_id), client->ItemOwner())) {
        throw std::runtime_error(fmt::format("record [{}] could not take a new GUID", candidate.row->id));
      }
      const ItemGUID issued = candidate.instance->GetGUID();
      query(database, fmt::format(
        "UPDATE real_estate_properties SET container_guid_first = {}, container_guid_second = {}, container_guid_third = {} "
        "WHERE container_guid_first = {} AND container_guid_second = {} AND container_guid_third = {}",
        issued.first, issued.second, issued.third, stored.first, stored.second, stored.third
      ));
      queryOneRow(database, fmt::format(
        "UPDATE real_estate_items SET guid_first = {}, guid_second = {}, guid_third = {} WHERE id = {}",
        issued.first, issued.second, issued.third, candidate.row->id
      ));
      candidate.row->guid = issued;
      candidate.guid = ItemGUIDText(issued);
    }

    // The inventory's side of a committed move: the transaction already moved the item's row or lowered its stack.
    void takeFromInventory(Client *client, int16 slot, bool whole, uint32 quantity) {
      if (whole) {
        client->RemoveItemFromInventory(slot, true);
        return;
      }
      EQ::ItemInstance *held = client->GetInv().GetItem(slot);
      held->SetCharges(static_cast<int16>(held->GetCharges() - quantity));
      client->SendSlotChange(slot, held, false, static_cast<int16>(quantity), true);
    }

    void sendRemoved(const PlacedItem &row) {
      forEachSession([&](Client *client, Session &state) {
        if (state.relatedIds.count(row.property_id)) {
          WireWriter message;
          message.u32(row.property_id).u32(row.id);
          sendMessage(client, OP_RealEstateItemRemove, message);
        }
        if (state.placement && state.placement->sourcePropertyId == row.property_id && state.placement->sourceRecordId == row.id) {
          state.placement.reset();
        }
      });
    }

    void refuse(Client *client, const ItemRefusal &refusal, const char *request) {
      LogHousing("Refused [{}]'s {}: {} (code [{}])", client->GetCleanName(), request, refusal.what(), static_cast<uint32>(refusal.result));
      sendItemResult(client, refusal.result);
    }

    struct LayoutRecord {
      bool place = false;
      ItemRequest request;
      ObjectTransform transform{};
      uint32 destinationId = 0;
    };

    // What one or more applied placements and moves changed, for what follows their transactions.
    struct Applied {
      std::set<uint32> itemLists;
      std::map<uint32, PropertyChangedPayload> changedProperties;
      std::vector<PlacedItem> withdrawn;
      std::vector<PlacedItem> shown;
      uint32 count = 0;
    };

    // A commit's rules and changes, the client's request latch aside.
    PlacedItem commitPlacement(Client *client, const Session &state, Candidate &candidate, uint32 destinationId, const ObjectTransform &transform,
                               const MountTilts &tilts, uint32 quantity, Applied &applied) {
      if (std::isnan(transform.x) || std::isnan(transform.y) || std::isnan(transform.z)) {
        throw ItemRefusal(ItemResult::failed, "the commit's position is not a number");
      }
      if (!candidate.tail || !candidate.tail->placeable) {
        throw ItemRefusal(ItemResult::notPlaceable, fmt::format("item [{}] is not placeable", candidate.item->ID));
      }
      if (!scaleAllowed(transform.scale, candidate.tail->placeableScaleMin, candidate.tail->placeableScaleMax)) {
        throw ItemRefusal(ItemResult::failed, fmt::format("scale [{}] is outside [{}, {}]", transform.scale, candidate.tail->placeableScaleMin, candidate.tail->placeableScaleMax));
      }
      if (candidate.tail->disablePlacementRotation && !tiltsKept(transform.pitch, transform.roll, tilts)) {
        throw ItemRefusal(ItemResult::failed, fmt::format("pitch [{}] and roll [{}] left [{}, {}] while rotation is disabled", transform.pitch, transform.roll, tilts.pitch, tilts.roll));
      }
      if (!destinationId) {
        throw ItemRefusal(ItemResult::notPlaceableZone, "no property holds the position");
      }
      std::set<uint32> focus{destinationId};
      if (candidate.row) {
        focus.insert(candidate.row->property_id);
      }
      if (candidate.carried) {
        focus.insert(candidate.carried->id);
      }
      bool wholeSource = false;
      PlacedItem placed;
      {
        Transaction transaction(database);
        std::set<uint32> lockIds{destinationId};
        if (candidate.row) {
          lockIds.insert(candidate.row->property_id);
        }
        if (candidate.carried) {
          lockIds.insert(candidate.carried->id);
        }
        const Property destination = lockProperties(lockIds).at(destinationId);
        rereadRow(state, candidate, quantity);
        wholeSource = movesWhole(candidate, quantity);
        // One item placed off a stored stack is a new item and a new record; the stack keeps its own (REC-20).
        const bool splitsStoredStack = candidate.row && !wholeSource;
        const uint32 placerId = splitsStoredStack ? candidate.row->owner_character_id : client->CharacterID();
        View view = viewOf(state, focus);
        view.properties[destinationId] = destination;
        const ItemResult result = judge(client, view, candidate, destination, false, quantity);
        if (result != ItemResult::success) {
          throw ItemRefusal(result, fmt::format("the item may not be placed in property [{}]", destinationId));
        }
        if (!candidate.row || splitsStoredStack) {
          holdIn(client, candidate, destinationId, wholeSource, quantity);
        }
        else if (takesNewGUID(candidate, destinationId)) {
          reissueStored(client, candidate);
        }
        placed = candidate.row && !splitsStoredStack ? *candidate.row : rowFor(*candidate.instance, destinationId, placerId);
        placed.property_id = destinationId;
        // Live's record of a hall on its plot names nobody, so a placer who no longer leads the guild cannot take it (RCL-4).
        if (candidate.kind == CarriedKind::guildHall) {
          placed.owner_character_id = 0;
        }
        placed.placed = 1;
        placed.heading = transform.heading;
        placed.pitch = transform.pitch;
        placed.roll = transform.roll;
        placed.scale = transform.scale;
        placed.x = transform.x;
        placed.y = transform.y;
        placed.z = transform.z;
        // A stored crate holds no real estate, so placing it makes one, as placing one from inventory does (PLC-35).
        const bool makesProperty = candidate.kind != CarriedKind::none && !candidate.carried;
        if (!candidate.row || candidate.row->property_id != destinationId || makesProperty) {
          std::set<uint32> carriedChanged;
          attachCarried(candidate, placed, destination, view.lookup(), carriedChanged);
          for (uint32 id : carriedChanged) {
            const uint32 previousOwner = candidate.carried ? candidate.carried->owner_character_id : 0;
            applied.changedProperties[id] = PropertyChangedPayload{previousOwner, ownerFor(destination, view.lookup()), 0, 0};
          }
          // An ordinary item changes the destination's item list only; its record goes out again when a property came with it (AUD-36).
          if (!carriedChanged.empty()) {
            applied.changedProperties[destinationId] = PropertyChangedPayload{destination.owner_character_id, destination.owner_character_id, destination.guild_id, destination.guild_id};
          }
        }
        if (candidate.row && !splitsStoredStack) {
          updateRow(placed);
        }
        else {
          placed.id = RealEstateItemsRepository::InsertOne(database, placed);
        }
        if (candidate.row) {
          bumpRevision(database, candidate.row->property_id);
          applied.itemLists.insert(candidate.row->property_id);
        }
        bumpRevision(database, destinationId);
        applied.itemLists.insert(destinationId);
        transaction.commit();
      }
      if (!candidate.row) {
        takeFromInventory(client, candidate.inventorySlot, wholeSource, quantity);
      }
      // A placed item moved to another property leaves its old place, which another zone may show (AUD-14).
      if (candidate.row && candidate.row->placed && candidate.row->property_id != destinationId) {
        applied.withdrawn.push_back(*candidate.row);
      }
      applied.shown.push_back(placed);
      applied.count++;
      return placed;
    }

    // A move into a property's storage, its rules and changes; the destination is the resolved closet, shed or crate.
    // An empty house or crate that is picked up, and an empty crate that is stored, loses its real estate (STT-4, PLC-35).
    void dropEmptyProperty(uint32 propertyId) {
      for (const char *table : {"real_estate_access_groups", "real_estate_access_names", "real_estate_property_balances"}) {
        query(database, fmt::format("DELETE FROM {} WHERE property_id = {}", table, propertyId));
      }
      query(database, fmt::format("DELETE FROM real_estate_properties WHERE id = {}", propertyId));
    }

    PlacedItem storeInto(Client *client, const Session &state, Candidate &candidate, std::set<uint32> focus, uint32 destinationId, uint32 quantity, Applied &applied) {
      const uint32 asked = quantity;
      bool wholeAsked = false;
      PlacedItem stored;
      {
        Transaction transaction(database);
        std::set<uint32> lockIds{destinationId};
        if (candidate.row) {
          lockIds.insert(candidate.row->property_id);
        }
        // The house or crate it is, too: someone inside may be putting an item into what is about to count as empty.
        if (candidate.carried) {
          lockIds.insert(candidate.carried->id);
        }
        const Property destination = lockProperties(lockIds).at(destinationId);
        rereadRow(state, candidate, quantity);
        wholeAsked = movesWhole(candidate, asked);
        bool wholeSource = wholeAsked;
        focus.insert(destinationId);
        View fresh = viewOf(state, focus);
        fresh.properties[destination.id] = destination;
        const ItemResult result = judge(client, fresh, candidate, destination, true, quantity);
        if (result != ItemResult::success) {
          throw ItemRefusal(result, fmt::format("the item may not be stored in property [{}]", destination.id));
        }
        std::map<uint32, PropertyChangedPayload> changedProperties;
        const PlacedItem *merge = mergeTarget(fresh, candidate, destination.id, mergeOwnerFor(client, candidate));
        const uint32 fits = merge ? roomIn(*merge, candidate, quantity) : 0;
        if (fits) {
          stored = *merge;
          stored.charges = static_cast<int16>(stored.charges + fits);
          const ItemGUID source = candidate.instance->GetGUID();
          const int16 left = static_cast<int16>(candidate.instance->GetCharges() - fits);
          const bool absorbed = ItemLayer::SetCharges(database, stored.guid, stored.charges) && (wholeSource && fits == quantity
            ? ItemLayer::RetireRow(database, source, ItemRetirement::Stacked)
            : ItemLayer::SetCharges(database, source, left));
          if (!absorbed) {
            throw std::runtime_error(fmt::format("[{}] of item [{}] could not stack onto record [{}]", fits, candidate.item->ID, stored.id));
          }
          // What the stack had no room for goes on as the source's own move, below.
          quantity -= fits;
          candidate.instance->SetCharges(left);
          if (candidate.row) {
            candidate.row->charges = left;
          }
          wholeSource = movesWhole(candidate, quantity);
        }
        if (fits && quantity == 0) {
          if (candidate.row && wholeAsked) {
            queryOneRow(database, fmt::format("DELETE FROM real_estate_items WHERE id = {}", candidate.row->id));
          }
        }
        else if (candidate.row && wholeSource) {
          stored = *candidate.row;
          stored.property_id = destination.id;
          stored.placed = 0;
          if (candidate.row->property_id != destination.id) {
            std::set<uint32> carriedChanged;
            attachCarried(candidate, stored, destination, fresh.lookup(), carriedChanged);
            for (uint32 id : carriedChanged) {
              changedProperties[id] = PropertyChangedPayload{candidate.carried ? candidate.carried->owner_character_id : 0, ownerFor(destination, fresh.lookup()), 0, 0};
            }
          }
          // Live's empty crate or house keeps no real estate in storage, and makes a new one when it is placed again (PLC-35,
          // PLC-36).
          if (candidate.carried && !holdsContents(database, candidate.carried->id)) {
            dropEmptyProperty(candidate.carried->id);
            candidate.instance->SetRealEstateID(0);
            candidate.instance->SetAttuned(false);
            if (!ItemLayer::Update(database, *candidate.instance, ItemLocation::InRealEstate(destination.id))) {
              throw std::runtime_error(fmt::format("record [{}] could not give up its property [{}]", stored.id, candidate.carried->id));
            }
            stored.attuned = 0;
            stored.carried_property_id = 0;
            changedProperties[candidate.carried->id] = PropertyChangedPayload{candidate.carried->owner_character_id, 0, 0, 0};
          }
          updateRow(stored);
        }
        else {
          holdIn(client, candidate, destination.id, wholeSource, quantity);
          stored = rowFor(*candidate.instance, destination.id, candidate.row ? candidate.row->owner_character_id : client->CharacterID());
          // An empty crate or house makes no real estate in storage (PLC-35, PLC-36).
          if (!candidate.row && candidate.carried) {
            std::set<uint32> carriedChanged;
            attachCarried(candidate, stored, destination, fresh.lookup(), carriedChanged);
            for (uint32 id : carriedChanged) {
              changedProperties[id] = PropertyChangedPayload{candidate.carried ? candidate.carried->owner_character_id : 0, ownerFor(destination, fresh.lookup()), 0, 0};
            }
          }
          stored.id = RealEstateItemsRepository::InsertOne(database, stored);
        }
        if (candidate.row) {
          if (wholeAsked && candidate.row->placed) {
            applied.withdrawn.push_back(*candidate.row);
            if (candidate.carried && isHouseKind(candidate.kind)) {
              const Property &house = *candidate.carried;
              changedProperties.emplace(house.id, PropertyChangedPayload{house.owner_character_id, house.owner_character_id, house.guild_id, house.guild_id});
            }
          }
          bumpRevision(database, candidate.row->property_id);
          applied.itemLists.insert(candidate.row->property_id);
        }
        if (!changedProperties.empty()) {
          changedProperties[destination.id] = PropertyChangedPayload{destination.owner_character_id, destination.owner_character_id, destination.guild_id, destination.guild_id};
        }
        for (const auto &[id, payload] : changedProperties) {
          applied.changedProperties.emplace(id, payload);
        }
        bumpRevision(database, destination.id);
        applied.itemLists.insert(destination.id);
        transaction.commit();
      }
      if (!candidate.row) {
        takeFromInventory(client, candidate.inventorySlot, wholeAsked, asked);
      }
      applied.count++;
      return stored;
    }

    // A placed row left its place here: its object or spawn goes, its container closes, editors moving it stop.
    void hideRow(const PlacedItem &row, const char *request) {
      closeContainersOf(row.id);
      if (isNpcItemId(row.item_id)) {
        despawnNpcItem(row.id);
      }
      else {
        broadcastWorldObjectRemove(row);
      }
      forEachSession([&](Client *editor, Session &editorState) {
        if (editorState.placement && editorState.placement->sourceRecordId == row.id && editorState.placement->sourcePropertyId == row.property_id) {
          cancelPlacement(editor, fmt::format("record [{}] was moved by {}", row.id, request));
        }
      });
    }

    void showRow(const PlacedItem &row) {
      closeContainersOf(row.id);
      if (isNpcItemId(row.item_id)) {
        spawnPlacedNpcItem(row);
      }
      else {
        broadcastWorldObject(row);
      }
    }

    // Live lets several edit one item at once: when one sets it down the others keep their previews, and read that it has moved.
    // RoF2 prints that itself (5225) when the entry of the item being placed is replaced.
    void tellOtherEditors(const Client *mover, const PlacedItem &row) {
      forEachSession([&](Client *editor, Session &editorState) {
        if (editor != mover && editorState.placement && editorState.placement->sourceRecordId == row.id && editorState.placement->sourcePropertyId == row.property_id) {
          sendMessage(editor, OP_RealEstateItemReplace, itemReplacement(row, editorState.properties.at(row.property_id).owner_character_id));
        }
      });
    }

    // The events: the owners each changed property had and has, and per item list the records withdrawn from it and placed in it.
    void announce(const Applied &applied) {
      for (const auto &[propertyId, owners] : applied.changedProperties) {
        sendPropertyChanged(propertyId, owners);
      }
      std::map<uint32, std::vector<ItemListChangedRecord>> changes;
      for (const PlacedItem &row : applied.withdrawn) {
        changes[row.property_id].push_back(ItemListChangedRecord{row.id, row.property_id, row.item_id, 0, row.guid});
      }
      for (const PlacedItem &row : applied.shown) {
        changes[row.property_id].push_back(ItemListChangedRecord{row.id, row.property_id, row.item_id, 1, row.guid});
      }
      std::set<uint32> lists = applied.itemLists;
      for (const auto &[propertyId, records] : changes) {
        lists.insert(propertyId);
      }
      for (uint32 propertyId : lists) {
        sendItemListChanged(propertyId, changes[propertyId]);
      }
    }

    void finishApplied(const Applied &applied, const char *request) {
      const std::set<uint32> shown = propertiesShownInZone();
      for (const PlacedItem &row : applied.withdrawn) {
        if (shown.count(row.property_id)) {
          hideRow(row, request);
        }
      }
      for (const PlacedItem &row : applied.shown) {
        if (row.placed && shown.count(row.property_id)) {
          showRow(row);
        }
      }
      announce(applied);
    }

    // Store All, Pack and Unpack: every row of the source that passes the individual move rules into the destination moves,
    // like items stacking into one stored entry, and nothing is said (Live, INT-9).
    Candidate bulkCandidate(const PlacedItem &row) {
      Candidate candidate;
      candidate.instance = itemInstance(row);
      if (!candidate.instance) {
        throw std::runtime_error(fmt::format("record [{}] holds item [{}], which does not exist", row.id, row.item_id));
      }
      candidate.item = candidate.instance->GetItem();
      candidate.row = row;
      candidate.guid = ItemGUIDText(row.guid);
      describeCarrier(candidate);
      return candidate;
    }

    Applied moveRows(Client *client, const Session &state, uint32 sourceId, uint32 destinationId, bool placedOnly) {
      Applied result;
      Transaction transaction(database);
      const Property destination = lockProperties({sourceId, destinationId}).at(destinationId);
      View view = viewOf(state, {sourceId, destinationId});
      view.properties[destination.id] = destination;
      const std::vector<PlacedItem> rows = view.rowsOf(sourceId);
      for (const PlacedItem &row : rows) {
        if ((placedOnly && !row.placed) || row.carried_property_id == destinationId) {
          continue;
        }
        if (row.carried_property_id) {
          lockedProperty(database, row.carried_property_id);
        }
        Candidate candidate = bulkCandidate(row);
        // A house that holds items stays where it is; an empty one moves like any item (Live, AUD-42).
        const bool carriedIsEmpty = candidate.carried && !holdsContents(database, candidate.carried->id);
        if (isHouseKind(candidate.kind) && candidate.carried && !carriedIsEmpty) {
          continue;
        }
        const uint32 quantity = candidate.instance->IsStackable() ? static_cast<uint32>(std::max<int16>(candidate.instance->GetCharges(), 1)) : 1;
        if (judge(client, view, candidate, destination, true, quantity) != ItemResult::success) {
          continue;
        }
        auto &sourceRows = view.rows[sourceId];
        sourceRows.erase(std::remove_if(sourceRows.begin(), sourceRows.end(), [&](const PlacedItem &entry) { return entry.id == row.id; }), sourceRows.end());
        const PlacedItem *merge = mergeTarget(view, candidate, destinationId, row.owner_character_id);
        const uint32 fits = merge ? roomIn(*merge, candidate, quantity) : 0;
        if (fits) {
          const PlacedItem target = *merge;
          const int16 merged = static_cast<int16>(target.charges + fits);
          const int16 left = static_cast<int16>(quantity - fits);
          if (!ItemLayer::SetCharges(database, target.guid, merged) ||
            !(left ? ItemLayer::SetCharges(database, row.guid, left) : ItemLayer::RetireRow(database, row.guid, ItemRetirement::Stacked))) {
            throw std::runtime_error(fmt::format("record [{}] could not stack onto record [{}]", row.id, target.id));
          }
          if (!left) {
            queryOneRow(database, fmt::format("DELETE FROM real_estate_items WHERE id = {}", row.id));
          }
          for (auto &entry : view.rows[destinationId]) {
            if (entry.id == target.id) {
              entry.charges = merged;
            }
          }
        }
        if (fits < quantity) {
          PlacedItem stored = row;
          stored.charges = static_cast<int16>(quantity - fits);
          stored.property_id = destinationId;
          stored.placed = 0;
          if (carriedIsEmpty) {
            // Off its place an empty crate or house holds no real estate (PLC-35, PLC-36).
            dropEmptyProperty(candidate.carried->id);
            candidate.instance->SetRealEstateID(0);
            candidate.instance->SetAttuned(false);
            if (!ItemLayer::Update(database, *candidate.instance, ItemLocation::InRealEstate(sourceId))) {
              throw std::runtime_error(fmt::format("record [{}] could not give up its property [{}]", row.id, candidate.carried->id));
            }
            stored.attuned = 0;
            stored.carried_property_id = 0;
            result.changedProperties[candidate.carried->id] = PropertyChangedPayload{candidate.carried->owner_character_id, 0, 0, 0};
          }
          else if (sourceId != destinationId) {
            std::set<uint32> carriedChanged;
            attachCarried(candidate, stored, destination, view.lookup(), carriedChanged);
            for (uint32 id : carriedChanged) {
              result.changedProperties[id] = PropertyChangedPayload{candidate.carried ? candidate.carried->owner_character_id : 0, ownerFor(destination, view.lookup()), 0, 0};
            }
          }
          updateRow(stored);
          view.rows[destinationId].push_back(stored);
        }
        if (row.placed) {
          result.withdrawn.push_back(row);
        }
        result.count++;
      }
      if (result.count) {
        bumpRevision(database, sourceId);
        if (destinationId != sourceId) {
          bumpRevision(database, destinationId);
        }
        result.itemLists = {sourceId, destinationId};
        if (!result.changedProperties.empty()) {
          result.changedProperties[destination.id] = PropertyChangedPayload{destination.owner_character_id, destination.owner_character_id, destination.guild_id, destination.guild_id};
        }
      }
      transaction.commit();
      return result;
    }

    void finishBulkMove(Client *client, const Applied &result, const char *request) {
      sendItemResult(client, result.count ? ItemResult::success : ItemResult::nothingToTransfer);
      finishApplied(result, request);
      LogHousing("[{}]'s {} moved [{}] records", client->GetCleanName(), request, result.count);
    }

    // The yard the player stands in, or the house or hall they are inside: Store All's and the crate's "current location".
    uint32 locationOf(Client *client, const Session &state) {
      const uint32 location = propertyAt(state, client->GetX(), client->GetY(), client->GetZ());
      if (!location) {
        return 0;
      }
      const DefinitionType type = typeOf(state.properties.at(location));
      const bool yardOrHouse = type == DefinitionType::plot || type == DefinitionType::guildPlot || type == DefinitionType::playerHouse || type == DefinitionType::guildHall;
      return yardOrHouse ? location : 0;
    }

    constexpr int carriedDepthLimit = 10;

    // The carried stack of the item that has room for the count, top-level slots before bags, as the server stacks loot.
    int16 carriedStackWithRoom(Client *client, const Candidate &candidate, uint32 quantity) {
      if (!candidate.instance->IsStackable()) {
        return INVALID_INDEX;
      }
      const EQ::InventoryProfile &inventory = client->GetInv();
      auto hasRoom = [&](int16 slot) {
        const EQ::ItemInstance *held = inventory.GetItem(slot);
        return held && held->GetID() == candidate.item->ID && held->HasGUID() &&
          static_cast<uint32>(held->GetCharges()) + quantity <= static_cast<uint32>(candidate.item->StackSize);
      };
      for (int16 slot = EQ::invslot::GENERAL_BEGIN; slot <= EQ::invslot::GENERAL_END; slot++) {
        if (hasRoom(slot)) {
          return slot;
        }
      }
      for (int16 slot = EQ::invslot::GENERAL_BEGIN; slot <= EQ::invslot::GENERAL_END; slot++) {
        const EQ::ItemInstance *bag = inventory.GetItem(slot);
        if (!bag || !bag->IsClassBag()) {
          continue;
        }
        for (uint8 index = 0; index < bag->GetItem()->BagSlots; index++) {
          const int16 inside = EQ::InventoryProfile::CalcSlotId(slot, index);
          if (hasRoom(inside)) {
            return inside;
          }
        }
      }
      return INVALID_INDEX;
    }

    // The pick-up rules on fresh rows: throws the refusal, or tells whether the item carries real estate that holds contents.
    bool checkPickUp(Client *client, const Session &state, const Candidate &candidate) {
      const PlacedItem &taken = *candidate.row;
      std::set<uint32> focus{taken.property_id};
      if (candidate.carried) {
        focus.insert(candidate.carried->id);
      }
      const View view = viewOf(state, focus);
      const Property &holder = view.at(taken.property_id);
      const auto lookup = view.lookup();
      const auto listOf = view.listOf();
      const Property *plot = ancestorOfType(holder, typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot), false, lookup);
      const bool carriesItems = candidate.carried && view.holdsContents(candidate.carried->id);
      bool takerCarriesSameKind = false;
      if (carriesItems) {
        // RoF2 counts a property of the kind anywhere inside a carried one too, such as a house packed in a crate (0x5b56d0, 0x5b4eb0).
        // The carried list comes from the database: the session's catches up only when world's event returns (AUD-33).
        std::set<uint32> frontier = carriedPropertyIds(database, client->CharacterID());
        frontier.erase(candidate.carried->id);
        for (int depth = 0; !frontier.empty() && !takerCarriesSameKind; depth++) {
          if (depth > carriedDepthLimit) {
            throw std::runtime_error(fmt::format("[{}] carries properties nested deeper than [{}]", client->GetCleanName(), carriedDepthLimit));
          }
          for (const auto &carried : propertiesById(frontier)) {
            if (sameCategory(kindOf(static_cast<uint8>(typeOf(carried))), candidate.kind) && propertiesChildOf({carried.id}).size() + itemsOf({carried.id}).size() > 0) {
              takerCarriesSameKind = true;
            }
          }
          std::set<uint32> next;
          for (const auto &child : propertiesChildOf(frontier)) {
            next.insert(child.id);
          }
          frontier = next;
        }
      }
      PickUpFacts facts = pickUpAccessFacts(client, holder, candidate.carried ? &*candidate.carried : nullptr, carriesItems, taken, *candidate.item, plot, lookup, listOf);
      // Live lets an item out of a crate on an expired plot, the one move it allows there (UPK-30).
      if (typeOf(holder) == DefinitionType::movingCrate) {
        facts.plotUpkeepExpired = false;
      }
      facts.loreHeld = client->HoldsLoreItem(candidate.item) || loreInRealEstate(client->CharacterID(), candidate.item, taken.id);
      facts.takerCarriesSameKindWithItems = takerCarriesSameKind;
      const ItemResult result = pickUpResult(facts);
      if (result != ItemResult::success) {
        throw ItemRefusal(result, fmt::format("record [{}] may not be taken", taken.id));
      }
      return carriesItems;
    }
  }

  PickUpFacts pickUpAccessFacts(Client *client, const Property &holder, const Property *carried, bool carriesItems, const PlacedItem &record,
    const EQ::ItemData &item, const Property *plot, const PropertyLookup &lookup, const AccessListLookup &listOf) {
    PickUpFacts facts;
    facts.plotUpkeepExpired = plot && plot->upkeep_expired_time;
    // Live locks what stands in a stamped house with the item-or-house line, on a plot that is not stamped too (UPK-25).
    const bool holderIsPlot = plot && plot->id == holder.id;
    facts.itemUpkeepExpired = (carried && carried->upkeep_expired_time) || (!holderIsPlot && holder.upkeep_expired_time);
    facts.kind = carried ? kindOf(static_cast<uint8>(typeOf(*carried))) : CarriedKind::none;
    const Permission removal = facts.kind == CarriedKind::none ? Permission::removeItem
      : facts.kind == CarriedKind::crate ? Permission::removeCrate : Permission::removeHouse;
    facts.mayRemoveKind = permitted(client, removal, holder, lookup, listOf);
    // An entry without a placer is the plot owner's, as the Items window counts it (RealEstateItemsWnd.md, filters).
    facts.placedByTaker = record.owner_character_id ? record.owner_character_id == client->CharacterID() : accessGroup(client, holder, lookup, listOf) == ownerGroup;
    // Placement attunes every house and crate; only the item's own flag makes one No Trade (ACC-11). A crate or a house that
    // holds items goes home with whoever holds Remove Crate or Remove House (Live, ACC-12).
    facts.noTrade = !item.NoDrop;
    facts.carriesItems = carriesItems;
    const EQ::ItemHousingTail *tail = EQ::placeableTail(item.ID);
    facts.guildTrophyLocked = tail && isGuildTrophy(*tail) && guildTrophiesLocked(client, holder, lookup);
    return facts;
  }

  bool readItemRequest(WireReader &reader, ItemRequest &request) {
    request.guid = reader.fixedString(guidLength);
    request.location.type = reader.u32();
    request.location.slot = static_cast<int16>(reader.u16());
    request.location.subIndex = static_cast<int16>(reader.u16());
    request.location.augIndex = static_cast<int16>(reader.u16());
    reader.u16();
    request.propertyId = reader.u32();
    request.recordId = reader.u32();
    request.quantity = reader.u32();
    return !reader.failed();
  }

  uint32 standingProperty(Client *client, const Session &state) {
    return propertyAt(state, client->GetX(), client->GetY(), client->GetZ());
  }

  void sendItemResult(Client *client, ItemResult result) {
    WireWriter message;
    message.u32(static_cast<uint32>(result));
    sendMessage(client, OP_RealEstateItemResult, message);
  }

  void cancelPlacement(Client *client, const std::string &reason) {
    Session *state = session(client);
    if (state) {
      state->placement.reset();
    }
    sendMessage(client, OP_RealEstatePlaceCancel, WireWriter{});
    LogHousing("Cancelled [{}]'s placement: {}", client->GetCleanName(), reason);
  }

  int16 freeSlotOrCursor(Client *client, const EQ::ItemData *item) {
    const int16 slot = client->GetInv().FindFirstFreeSlotThatFitsItem(item);
    return slot == INVALID_INDEX ? static_cast<int16>(EQ::invslot::slotCursor) : slot;
  }

  void giveAndCommit(Client *client, Transaction &transaction, int16 slot, EQ::ItemInstance &item) {
    if (slot == EQ::invslot::slotCursor) {
      // Saved at the queue's end before the commit, so that a failure leaves the cursor in memory as it was.
      const ItemLocation waiting = ItemLocation::InHolder(ItemHolderType::Cursor, client->CharacterID(), static_cast<uint16>(client->GetInv().CursorSize()));
      if (!ItemLayer::Save(database, item, waiting, client->ItemOwner())) {
        throw std::runtime_error(fmt::format("item [{}] could not be saved on [{}]'s cursor", item.GetID(), client->GetCleanName()));
      }
      transaction.commit();
      if (!client->PushItemOnCursor(item, true)) {
        LogError("Housing: item [{}] is on [{}]'s cursor, and the cursor did not save again", item.GetID(), client->GetCleanName());
      }
      return;
    }
    try {
      if (!client->PutItemInInventory(slot, item, true)) {
        throw std::runtime_error(fmt::format("item [{}] could not be saved in [{}]'s slot [{}]", item.GetID(), client->GetCleanName(), slot));
      }
      transaction.commit();
    }
    catch (...) {
      client->RemoveItemFromInventory(slot, true);
      throw;
    }
  }

  void withdrawRow(const PlacedItem &row) {
    closeContainersOf(row.id);
    if (row.placed) {
      if (isNpcItemId(row.item_id)) {
        despawnNpcItem(row.id);
      }
      else {
        broadcastWorldObjectRemove(row);
      }
    }
    sendRemoved(row);
  }

  void applyItemListChange(const std::vector<ItemListChangedRecord> &records) {
    const std::set<uint32> shown = propertiesShownInZone();
    for (const auto &record : records) {
      if (!shown.count(record.propertyId)) {
        continue;
      }
      if (!record.placed) {
        PlacedItem row{};
        row.id = record.recordId;
        row.property_id = record.propertyId;
        row.item_id = record.itemId;
        row.guid = record.guid;
        row.placed = 1;
        hideRow(row, "another zone");
        continue;
      }
      auto row = placedItem(record.propertyId, record.recordId);
      if (!row || !row->placed) {
        LogHousing("Record [{}] of property [{}] was placed from another zone but is not placed there now; a later event carries it", record.recordId, record.propertyId);
        continue;
      }
      showRow(*row);
    }
  }

  void handlePlaceRequest(Client *client, WireReader &reader) {
    if (reader.remaining() != placeRequestSize) {
      LogError("Housing: [{}] sent a [{}]-byte place request; it is [{}] bytes", client->GetCleanName(), reader.remaining(), placeRequestSize);
      return;
    }
    ItemRequest request;
    readItemRequest(reader, request);
    reader.u32();
    reader.u8();
    reader.skip(3);
    const uint32 clickX = reader.u32();
    const uint32 clickY = reader.u32();
    Session *state = session(client);
    if (!state) {
      return;
    }
    try {
      if (!state->currentPropertyId) {
        throw ItemRefusal(ItemResult::notPlaceableZone, "this zone has no current property");
      }
      Candidate candidate = candidateFor(client, *state, request);
      const auto plots = regionPlots(*state);
      std::set<uint32> focus{state->currentPropertyId};
      for (const auto &[region, plotId] : plots) {
        focus.insert(plotId);
      }
      if (candidate.row) {
        focus.insert(candidate.row->property_id);
      }
      if (candidate.carried) {
        focus.insert(candidate.carried->id);
      }
      const View view = viewOf(*state, focus);
      const uint32 quantity = movingQuantity(candidate, request, true);
      const uint32 standing = propertyAt(*state, client->GetX(), client->GetY(), client->GetZ());
      const ItemResult standingResult = judge(client, view, candidate, view.at(standing), false, quantity);
      if (standingResult != ItemResult::success) {
        throw ItemRefusal(standingResult, fmt::format("the item may not be placed in property [{}]", standing));
      }

      const bool editing = candidate.row && candidate.row->placed;
      const auto tail = candidate.tail;
      const MountTilts tilts = mountTilts(*candidate.instance);
      ObjectTransform transform = editing ? rowTransform(*candidate.row)
        : ObjectTransform{tail->placeableDefaultScale, tail->placeableDefaultHeading, tilts.pitch, tilts.roll, client->GetX(), client->GetY(), client->GetZ()};
      const uint32 propertyId = candidate.row ? candidate.row->property_id : none;
      const uint32 recordId = candidate.row ? candidate.row->id : none;
      NPC *spawn = editing && isNpcItemId(candidate.item->ID) ? npcItemSpawn(candidate.row->id) : nullptr;

      WireWriter message;
      writePlacementObject(message, placementObject(*candidate.instance, candidate.guid, propertyId, recordId, transform));
      message.u8(static_cast<uint8>(request.location.type))
        .u16(static_cast<uint16>(request.location.slot))
        .u16(static_cast<uint16>(request.location.subIndex))
        .u16(static_cast<uint16>(request.location.augIndex))
        .u8(editing)
        .u8(1)
        .u8(0)
        .u32(clickX)
        .u32(clickY)
        .u32(spawn ? spawn->GetID() : 0)
        .u32(static_cast<uint32>(plots.size()));
      for (const auto &[region, plotId] : plots) {
        message.u32(region).u32(static_cast<uint32>(judge(client, view, candidate, view.at(plotId), false, quantity)));
      }
      message.u32(state->currentPropertyId).u32(static_cast<uint32>(judge(client, view, candidate, view.at(state->currentPropertyId), false, quantity)));

      Placement placement;
      placement.editing = editing;
      placement.location = request.location;
      placement.inventorySlot = candidate.inventorySlot;
      placement.sourcePropertyId = candidate.row ? candidate.row->property_id : 0;
      placement.sourceRecordId = candidate.row ? candidate.row->id : 0;
      placement.guid = candidate.guid;
      placement.contextPropertyId = state->currentPropertyId;
      placement.tilts = tilts;
      placement.awaitingCommit = true;
      state->placement = placement;
      sendMessage(client, OP_RealEstatePlace, message);
      LogHousing("[{}] began placing item [{}] ([{}], record [{}] of property [{}])", client->GetCleanName(), candidate.item->ID, candidate.guid, recordId, propertyId);
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, "place request");
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s place request for [{}] failed: {}", client->GetCleanName(), request.guid, error.what());
      sendItemResult(client, ItemResult::failed);
    }
  }

  void handlePlaceCommit(Client *client, WireReader &reader) {
    if (reader.remaining() != commitSize) {
      LogError("Housing: [{}] sent a [{}]-byte placement commit; it is [{}] bytes", client->GetCleanName(), reader.remaining(), commitSize);
      return;
    }
    ItemRequest request;
    readItemRequest(reader, request);
    // The sender (0x5b1f90) pushes the placement object's +0x80, +0x84, +0x88, +0x7c: scale comes after the rotation here,
    // unlike the object's own order in 0x626e and 0x1045.
    ObjectTransform transform;
    transform.heading = reader.f32();
    transform.pitch = reader.f32();
    transform.roll = reader.f32();
    transform.scale = reader.f32();
    transform.y = reader.f32();
    transform.x = reader.f32();
    transform.z = reader.f32();
    Session *state = session(client);
    if (!state) {
      return;
    }
    Applied applied;
    PlacedItem placed;
    bool newlyPlacedItem = false;
    try {
      if (!state->placement || !state->placement->awaitingCommit || state->placement->guid != request.guid) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("no placement of [{}] is in progress", request.guid));
      }
      const Placement placement = *state->placement;
      ItemRequest source = request;
      source.location = placement.location;
      source.propertyId = placement.sourcePropertyId ? placement.sourcePropertyId : none;
      source.recordId = placement.sourcePropertyId ? placement.sourceRecordId : none;
      Candidate candidate = candidateFor(client, *state, source);
      newlyPlacedItem = !isHouseKind(candidate.kind) && (!candidate.row || !candidate.row->placed);
      // The server has no model data: it judges the property holding the item's position, not the client's 8-corner box.
      const uint32 destinationId = propertyAt(*state, transform.x, transform.y, transform.z);
      placed = commitPlacement(client, *state, candidate, destinationId, transform, placement.tilts, movingQuantity(candidate, source, true), applied);
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, "placement commit");
      return;
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s placement commit of [{}] failed: {}", client->GetCleanName(), request.guid, error.what());
      sendItemResult(client, ItemResult::failed);
      return;
    }
    state->placement.reset();
    sendItemResult(client, ItemResult::success);
    finishApplied(applied, "placement commit");
    if (newlyPlacedItem) {
      tellShortEscrow(client, placed);
    }
    tellOtherEditors(client, placed);
    LogHousing("[{}] placed record [{}] (item [{}]) in property [{}] at ({}, {}, {})", client->GetCleanName(), placed.id, placed.item_id, placed.property_id, placed.x, placed.y, placed.z);
  }

  void handleMoveToInventory(Client *client, WireReader &reader) {
    if (reader.remaining() != itemRequestSize) {
      LogError("Housing: [{}] sent a [{}]-byte move to inventory; it is [{}] bytes", client->GetCleanName(), reader.remaining(), itemRequestSize);
      return;
    }
    ItemRequest request;
    readItemRequest(reader, request);
    Session *state = session(client);
    if (!state) {
      return;
    }
    PlacedItem taken;
    std::map<uint32, PropertyChangedPayload> changedProperties;
    bool wholeRow = true;
    try {
      Candidate candidate = rowCandidate(*state, request);
      checkPickUp(client, *state, candidate);
      // A container gives its contents back to whoever has it open before its item is read for the taker, and they can fill the
      // slot the taker had free, so the slot is chosen after (AUD-13).
      closeContainersOf(candidate.row->id);
      Transaction transaction(database);
      const Property holder = lockedProperty(database, candidate.row->property_id);
      candidate = rowCandidate(*state, request);
      if (candidate.carried) {
        candidate.carried = lockedProperty(database, candidate.carried->id);
      }
      taken = *candidate.row;
      const uint32 quantity = movingQuantity(candidate, request, false);
      // Live adds a stackable item to a carried stack with room, free slot or none; the stack keeps its GUID (PLC-27).
      const int16 stackSlot = carriedStackWithRoom(client, candidate, quantity);
      const bool carriesItems = checkPickUp(client, *state, candidate);
      wholeRow = movesWhole(candidate, quantity);
      EQ::ItemInstance &given = *candidate.instance;
      if (wholeRow) {
        queryOneRow(database, fmt::format("DELETE FROM real_estate_items WHERE id = {}", taken.id));
      }
      else {
        if (!ItemLayer::SetCharges(database, taken.guid, static_cast<int16>(taken.charges - quantity))) {
          throw std::runtime_error(fmt::format("record [{}]'s stack could not give [{}]", taken.id, quantity));
        }
        ItemLayer::ClearGUID(given);
        given.SetCharges(static_cast<int16>(quantity));
      }
      if (candidate.carried) {
        if (carriesItems) {
          const std::string lastPlace = propertyName(candidate.carried->id);
          query(database, fmt::format(
            "UPDATE real_estate_properties SET parent_id = 0, owner_character_id = {}, name = '{}', archived = 0, revision = revision + 1 WHERE id = {}",
            client->CharacterID(), Strings::Escape(lastPlace), candidate.carried->id
          ));
          changedProperties[candidate.carried->id] = PropertyChangedPayload{candidate.carried->owner_character_id, client->CharacterID(), 0, 0};
        }
        else {
          // An empty house or crate picked up loses its real estate (STT-4) and with it the No Trade it carried.
          dropEmptyProperty(candidate.carried->id);
          given.SetRealEstateID(0);
          given.SetAttuned(false);
          changedProperties[candidate.carried->id] = PropertyChangedPayload{candidate.carried->owner_character_id, 0, 0, 0};
        }
        changedProperties[holder.id] = PropertyChangedPayload{holder.owner_character_id, holder.owner_character_id, holder.guild_id, holder.guild_id};
      }
      bumpRevision(database, holder.id);
      if (stackSlot != INVALID_INDEX) {
        EQ::ItemInstance *stack = client->GetInv().GetItem(stackSlot);
        const int16 merged = static_cast<int16>(stack->GetCharges() + quantity);
        if (!ItemLayer::SetCharges(database, stack->GetGUID(), merged) || (given.HasGUID() && !ItemLayer::Retire(database, given, ItemRetirement::Stacked))) {
          throw std::runtime_error(fmt::format("record [{}] could not join the stack in [{}]'s slot [{}]", taken.id, client->GetCleanName(), stackSlot));
        }
        transaction.commit();
        stack->SetCharges(merged);
        client->SendItemPacket(stackSlot, stack, ItemPacketTrade);
      }
      else {
        giveAndCommit(client, transaction, freeSlotOrCursor(client, candidate.item), given);
      }
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, "move to inventory");
      return;
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s move to inventory of record [{}] failed: {}", client->GetCleanName(), request.recordId, error.what());
      sendItemResult(client, ItemResult::failed);
      return;
    }
    Applied applied;
    applied.itemLists.insert(taken.property_id);
    applied.changedProperties = changedProperties;
    if (wholeRow) {
      withdrawRow(taken);
      if (taken.placed) {
        applied.withdrawn.push_back(taken);
      }
    }
    sendItemResult(client, ItemResult::success);
    announce(applied);
    LogHousing("[{}] took record [{}] (item [{}]) from property [{}]", client->GetCleanName(), taken.id, taken.item_id, taken.property_id);
  }

  void handleMoveToStorage(Client *client, WireReader &reader) {
    if (reader.remaining() != storeRequestSize) {
      LogError("Housing: [{}] sent a [{}]-byte move to storage; it is [{}] bytes", client->GetCleanName(), reader.remaining(), storeRequestSize);
      return;
    }
    ItemRequest request;
    readItemRequest(reader, request);
    const uint32 destinationCode = reader.u32();
    Session *state = session(client);
    if (!state) {
      return;
    }
    Applied applied;
    PlacedItem stored;
    try {
      Candidate candidate = candidateFor(client, *state, request);
      const uint32 base = candidate.row ? candidate.row->property_id : propertyAt(*state, client->GetX(), client->GetY(), client->GetZ());
      if (!base) {
        throw ItemRefusal(ItemResult::notPlaceableZone, "the player stands in no property");
      }
      std::set<uint32> focus{base};
      const Property *basePlot = ancestorOfType(state->properties.at(base), typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot), false, state->lookup());
      if (basePlot) {
        focus.insert(basePlot->id);
      }
      if (candidate.carried) {
        focus.insert(candidate.carried->id);
      }
      View view = viewOf(*state, focus);
      const Property &baseProperty = view.at(base);
      const DefinitionType baseType = typeOf(baseProperty);
      std::optional<uint32> destinationId;
      switch (static_cast<StorageDestination>(destinationCode)) {
        case StorageDestination::closet:
          if (baseType == DefinitionType::playerHouse || baseType == DefinitionType::guildHall) {
            destinationId = base;
          }
          else if (basePlot) {
            std::vector<uint32> houses;
            for (const Property *child : view.childrenOf(basePlot->id)) {
              const DefinitionType childType = typeOf(*child);
              if (childType == DefinitionType::playerHouse || childType == DefinitionType::guildHall) {
                houses.push_back(child->id);
              }
            }
            std::set<uint32> placedCarriers;
            for (const auto &row : view.rowsOf(basePlot->id)) {
              if (row.placed && row.carried_property_id) {
                placedCarriers.insert(row.carried_property_id);
              }
            }
            // The client's closet is the plot's house at +0x9c, the first house in its child list (AUD-12).
            const auto ordered = inClientOrder(houses, placedCarriers);
            if (!ordered.empty()) {
              destinationId = ordered.front();
            }
          }
          break;
        case StorageDestination::shed:
          if (basePlot) {
            destinationId = basePlot->id;
          }
          break;
        case StorageDestination::crate:
          if (basePlot) {
            const auto crate = firstCrateOf(basePlot->id);
            if (crate && crate->placed) {
              destinationId = crate->property.id;
            }
          }
          break;
        default:
          throw ItemRefusal(ItemResult::failed, fmt::format("[{}] is not a storage destination", destinationCode));
      }
      if (!destinationId) {
        throw ItemRefusal(destinationCode == static_cast<uint32>(StorageDestination::crate) ? ItemResult::crateRequired : ItemResult::failed,
          fmt::format("property [{}] has no storage [{}]", base, destinationCode));
      }
      stored = storeInto(client, *state, candidate, focus, *destinationId, movingQuantity(candidate, request, false), applied);
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, "move to storage");
      return;
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s move to storage of [{}] failed: {}", client->GetCleanName(), request.guid, error.what());
      sendItemResult(client, ItemResult::failed);
      return;
    }
    sendItemResult(client, ItemResult::success);
    finishApplied(applied, "move to storage");
    LogHousing("[{}] stored item [{}] as record [{}] in property [{}]", client->GetCleanName(), stored.item_id, stored.id, stored.property_id);
  }

  // 0x21ba (0x735784): the placed house the client found on the yard and the stored house the menu named. The incoming house takes
  // the placed one's transform, the placed one goes to the yard's storage, and its items into the incoming house's storage (5337).
  void handleHouseSwap(Client *client, WireReader &reader) {
    if (reader.remaining() != houseSwapSize) {
      LogError("Housing: [{}] sent a [{}]-byte house swap; it is [{}] bytes", client->GetCleanName(), reader.remaining(), houseSwapSize);
      return;
    }
    reader.u32();
    reader.u32();
    const uint32 placedPropertyId = reader.u32();
    const uint32 placedRecordId = reader.u32();
    const uint32 storedPropertyId = reader.u32();
    const uint32 storedRecordId = reader.u32();
    Session *state = session(client);
    if (!state) {
      return;
    }
    Applied applied;
    PlacedItem incoming;
    try {
      if (!state->properties.count(placedPropertyId) || !state->properties.count(storedPropertyId)) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("property [{}] or [{}] is not one this zone sent", placedPropertyId, storedPropertyId));
      }
      const uint32 standing = propertyAt(*state, client->GetX(), client->GetY(), client->GetZ());
      const Property *standingPlot = standing ? ancestorOfType(state->properties.at(standing), typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot), false, state->lookup()) : nullptr;
      Transaction transaction(database);
      // The house the swap takes off is known only from its row: read it, lock the yard and that house in ascending id
      // order, then read the rows again under the locks (AUD-32).
      const auto peeked = placedItem(placedPropertyId, placedRecordId);
      std::set<uint32> lockIds{placedPropertyId};
      if (peeked && peeked->carried_property_id) {
        lockIds.insert(peeked->carried_property_id);
      }
      const Property yard = lockProperties(lockIds).at(placedPropertyId);
      auto outgoingRow = placedItem(placedPropertyId, placedRecordId);
      if (outgoingRow && (!peeked || outgoingRow->carried_property_id != peeked->carried_property_id)) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("record [{}] of property [{}] changed while the swap locked it", placedRecordId, placedPropertyId));
      }
      Candidate outgoing = outgoingRow ? bulkCandidate(*outgoingRow) : Candidate{};
      if (!outgoingRow || !outgoingRow->placed || !isHouseKind(outgoing.kind) || !outgoing.carried || !standingPlot || standingPlot->id != placedPropertyId) {
        throw ItemRefusal(ItemResult::swapNoHousePlaced, fmt::format("record [{}] of property [{}] is no house placed on the yard the player stands in", placedRecordId, placedPropertyId));
      }
      auto incomingRow = placedItem(storedPropertyId, storedRecordId);
      Candidate candidate = incomingRow ? bulkCandidate(*incomingRow) : Candidate{};
      const ItemResult source = swapSourceResult(SwapSource{incomingRow.has_value(), incomingRow && incomingRow->property_id == yard.id,
        incomingRow && incomingRow->placed, isHouseKind(candidate.kind)});
      if (source != ItemResult::success) {
        throw ItemRefusal(source, fmt::format("record [{}] of property [{}] is no house stored in yard [{}]", storedRecordId, storedPropertyId, yard.id));
      }
      const uint32 outgoingHouseId = outgoing.carried->id;
      std::set<uint32> focus{yard.id, outgoingHouseId, storedPropertyId};
      if (candidate.carried) {
        candidate.carried = lockedProperty(database, candidate.carried->id);
        focus.insert(candidate.carried->id);
      }
      View view = viewOf(*state, focus);
      view.properties[yard.id] = yard;
      if (placedCrateIn(view, outgoingHouseId)) {
        throw ItemRefusal(ItemResult::swapPlacedCrate, fmt::format("house [{}] holds a placed crate", outgoingHouseId));
      }
      if (!permitted(client, Permission::removeHouse, yard, view.lookup(), view.listOf()) || !permitted(client, Permission::moveItem, yard, view.lookup(), view.listOf())) {
        throw ItemRefusal(ItemResult::noRemoveHouse, fmt::format("the player may not take house [{}] off yard [{}]", outgoingHouseId, yard.id));
      }
      PlacementFacts facts = factsFor(client, view, candidate, yard, false, 1);
      if (facts.destinationHouses) {
        facts.destinationHouses--;
      }
      if (facts.destinationPlacedHouses) {
        facts.destinationPlacedHouses--;
      }
      const ItemResult rules = placementResult(facts);
      if (rules != ItemResult::success) {
        throw ItemRefusal(rules, fmt::format("record [{}] may not be placed on yard [{}]", storedRecordId, yard.id));
      }
      SwapCapacity space;
      std::vector<std::pair<uint32, uint32>> moving;
      for (const auto &row : view.rowsOf(outgoingHouseId)) {
        const EQ::ItemHousingTail *tail = EQ::placeableTail(row.item_id);
        (tail && tail->placeable ? space.realEstateMoving : space.vaultMoving)++;
        space.npcMoving += isNpcItemId(row.item_id);
      }
      if (candidate.carried) {
        for (const auto &row : view.rowsOf(candidate.carried->id)) {
          const EQ::ItemHousingTail *tail = EQ::placeableTail(row.item_id);
          (tail && tail->placeable ? space.realEstateHeld : space.vaultHeld)++;
          space.npcHeld += isNpcItemId(row.item_id);
        }
      }
      const uint32 incomingDefinitionId = candidate.carried ? candidate.carried->definition_id : static_cast<uint32>(candidate.tail->realEstateDefinitionId);
      const Definition *incomingDefinition = catalog().definition(incomingDefinitionId);
      if (!incomingDefinition) {
        throw std::runtime_error(fmt::format("record [{}]'s house names unknown definition [{}]", storedRecordId, incomingDefinitionId));
      }
      space.maxItems = incomingDefinition->row.max_items;
      space.maxVault = incomingDefinition->row.max_non_real_estate_items;
      space.npcCap = incomingDefinition->maxNpcItems;
      const ItemResult room = swapCapacityResult(space);
      if (room != ItemResult::success) {
        throw ItemRefusal(room, fmt::format("house [{}]'s items do not fit the incoming house", outgoingHouseId));
      }

      incoming = *incomingRow;
      incoming.owner_character_id = candidate.kind == CarriedKind::guildHall ? 0 : incomingRow->owner_character_id;
      incoming.property_id = yard.id;
      incoming.placed = 1;
      incoming.heading = outgoingRow->heading;
      incoming.pitch = outgoingRow->pitch;
      incoming.roll = outgoingRow->roll;
      incoming.scale = outgoingRow->scale;
      incoming.x = outgoingRow->x;
      incoming.y = outgoingRow->y;
      incoming.z = outgoingRow->z;
      std::set<uint32> carriedChanged;
      if (!candidate.carried) {
        attachCarried(candidate, incoming, yard, view.lookup(), carriedChanged);
      }
      updateRow(incoming);
      const uint32 incomingHouseId = incoming.carried_property_id;
      PlacedItem outgoingStored = *outgoingRow;
      outgoingStored.placed = 0;
      updateRow(outgoingStored);
      for (const auto &row : view.rowsOf(outgoingHouseId)) {
        PlacedItem moved = row;
        moved.property_id = incomingHouseId;
        moved.placed = 0;
        updateRow(moved);
        if (const uint32 carriedId = row.carried_property_id) {
          query(database, fmt::format("UPDATE real_estate_properties SET parent_id = {}, revision = revision + 1 WHERE id = {}", incomingHouseId, carriedId));
          applied.changedProperties[carriedId] = PropertyChangedPayload{0, 0, 0, 0};
        }
        if (row.placed) {
          applied.withdrawn.push_back(row);
        }
      }
      for (uint32 id : {yard.id, incomingHouseId, storedPropertyId}) {
        bumpRevision(database, id);
        applied.itemLists.insert(id);
      }
      // The outgoing house goes into storage with nothing in it, so it keeps no real estate, as on Live (INT-29, PLC-36).
      dropEmptyProperty(outgoingHouseId);
      outgoing.instance->SetRealEstateID(0);
      outgoing.instance->SetAttuned(false);
      if (!ItemLayer::Update(database, *outgoing.instance, ItemLocation::InRealEstate(yard.id))) {
        throw std::runtime_error(fmt::format("record [{}] could not give up its property [{}]", outgoingRow->id, outgoingHouseId));
      }
      transaction.commit();
      const Property &outgoingHouse = *outgoing.carried;
      applied.changedProperties[outgoingHouseId] = PropertyChangedPayload{outgoingHouse.owner_character_id, 0, outgoingHouse.guild_id, 0};
      const uint32 incomingOwner = ownerFor(yard, view.lookup());
      applied.changedProperties[incomingHouseId] = PropertyChangedPayload{candidate.carried ? candidate.carried->owner_character_id : 0, incomingOwner, 0, 0};
      applied.changedProperties[yard.id] = PropertyChangedPayload{yard.owner_character_id, yard.owner_character_id, yard.guild_id, yard.guild_id};
      applied.withdrawn.push_back(*outgoingRow);
      applied.shown.push_back(incoming);
      applied.count = 1;
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, "house swap");
      return;
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s house swap of record [{}] for [{}] failed: {}", client->GetCleanName(), placedRecordId, storedRecordId, error.what());
      sendItemResult(client, ItemResult::failed);
      return;
    }
    sendItemResult(client, ItemResult::success);
    finishApplied(applied, "house swap");
    LogHousing("[{}] swapped record [{}] of property [{}] for record [{}]", client->GetCleanName(), placedRecordId, placedPropertyId, storedRecordId);
  }

  // 0x5b41: the client planned the layout itself (windows/RealEstateItemsWnd.md, How Load plans); the server checks each record
  // with the placement or move rules and applies the ones that pass.
  void handleLoadLayout(Client *client, WireReader &reader) {
    const uint32 yardId = reader.u32();
    const uint32 houseId = reader.u32();
    const uint16 count = reader.u16();
    if (reader.failed()) {
      LogError("Housing: [{}] sent a layout without its header", client->GetCleanName());
      return;
    }
    {
      // A layout holds no more than its yard, its house and the plot's crate do; a longer one is refused before it is read (AUD-35).
      Session *sender = session(client);
      if (!sender) {
        return;
      }
      std::set<uint32> holders{yardId, houseId};
      if (const auto crate = firstCrateOf(yardId)) {
        holders.insert(crate->property.id);
      }
      uint64 cap = 0;
      for (uint32 id : holders) {
        const auto found = sender->properties.find(id);
        const Definition *definition = found == sender->properties.end() ? nullptr : catalog().definition(found->second.definition_id);
        if (definition) {
          cap += static_cast<uint64>(definition->row.max_items) + definition->row.max_non_real_estate_items;
        }
      }
      if (count > cap) {
        LogError("Housing: [{}] sent a layout of [{}] records; yard [{}], house [{}] and the plot's crate hold [{}]", client->GetCleanName(), count, yardId, houseId, cap);
        return;
      }
    }
    std::vector<LayoutRecord> records;
    for (uint16 index = 0; index < count && !reader.failed(); index++) {
      LayoutRecord record;
      const uint8 tag = reader.u8();
      if (tag == 1) {
        record.place = true;
        record.request.guid = reader.cString();
        record.request.location.type = reader.u8();
        record.request.location.slot = static_cast<int16>(reader.u16());
        record.request.location.subIndex = static_cast<int16>(reader.u16());
        record.request.location.augIndex = static_cast<int16>(reader.u16());
        record.request.propertyId = reader.u32();
        record.request.recordId = reader.u32();
        record.request.quantity = 0;
        record.transform.heading = reader.f32();
        record.transform.pitch = reader.f32();
        record.transform.roll = reader.f32();
        record.transform.scale = reader.f32();
        record.transform.y = reader.f32();
        record.transform.x = reader.f32();
        record.transform.z = reader.f32();
        record.destinationId = reader.u32();
      }
      else if (tag == 0) {
        record.request.propertyId = reader.u32();
        record.request.recordId = reader.u32();
        record.request.quantity = reader.u32();
        record.destinationId = reader.u32();
      }
      else {
        LogError("Housing: [{}] sent layout record [{}] with tag [{}]; tags are 0 and 1", client->GetCleanName(), index, tag);
        return;
      }
      records.push_back(record);
    }
    if (reader.failed() || reader.remaining()) {
      LogError("Housing: [{}] sent a malformed layout of [{}] records", client->GetCleanName(), count);
      return;
    }
    Session *state = session(client);
    if (!state) {
      return;
    }
    // RoF2 sends the yard the player stands in and that yard's house (window +0x26c, +0x270) and plans only from them and the
    // plot's crate, so a load reaches nothing else (AUD-43).
    std::set<uint32> scope;
    try {
      const uint32 location = locationOf(client, *state);
      const Property *standingPlot = location ? ancestorOfType(state->properties.at(location), typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot), false, state->lookup()) : nullptr;
      if (!standingPlot) {
        throw ItemRefusal(ItemResult::notPlaceableZone, "the player stands in no yard or house");
      }
      const bool yardGiven = yardId && yardId != none;
      const bool houseGiven = houseId && houseId != none;
      if (!yardGiven && !houseGiven) {
        throw ItemRefusal(ItemResult::notFound, "the layout names neither a yard nor a house");
      }
      if (yardGiven && yardId != standingPlot->id) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("yard [{}] is not plot [{}], where the player stands", yardId, standingPlot->id));
      }
      if (houseGiven && RealEstateItemsRepository::GetWhere(database, fmt::format("property_id = {} AND carried_property_id = {} AND placed = 1", standingPlot->id, houseId)).empty()) {
        throw ItemRefusal(ItemResult::notFound, fmt::format("house [{}] is not placed on plot [{}], where the player stands", houseId, standingPlot->id));
      }
      if (yardGiven) {
        scope.insert(yardId);
      }
      if (houseGiven) {
        scope.insert(houseId);
      }
      if (const auto crate = firstCrateOf(standingPlot->id)) {
        scope.insert(crate->property.id);
      }
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, "layout load");
      return;
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s layout load onto yard [{}] and house [{}] failed: {}", client->GetCleanName(), yardId, houseId, error.what());
      sendItemResult(client, ItemResult::failed);
      return;
    }
    Applied applied;
    std::optional<ItemResult> firstRefusal;
    for (auto &record : records) {
      try {
        if (!scope.count(record.destinationId) || !state->properties.count(record.destinationId)) {
          throw ItemRefusal(ItemResult::notFound, fmt::format("destination [{}] is not the layout's yard [{}], house [{}] or the plot's crate", record.destinationId, yardId, houseId));
        }
        if (record.request.propertyId != none && !scope.count(record.request.propertyId)) {
          throw ItemRefusal(ItemResult::notFound, fmt::format("source [{}] is not the layout's yard [{}], house [{}] or the plot's crate", record.request.propertyId, yardId, houseId));
        }
        if (record.place) {
          Candidate candidate = candidateFor(client, *state, record.request);
          // An interior has no regions, so its house is the destination wherever the layout puts an item (chunk 4).
          const DefinitionType destinationType = typeOf(state->properties.at(record.destinationId));
          const bool interior = destinationType == DefinitionType::playerHouse || destinationType == DefinitionType::guildHall;
          if (!interior && propertyAt(*state, record.transform.x, record.transform.y, record.transform.z) != record.destinationId) {
            throw ItemRefusal(ItemResult::notAllowedHere, fmt::format("the position does not lie in destination [{}]", record.destinationId));
          }
          commitPlacement(client, *state, candidate, record.destinationId, record.transform, mountTilts(*candidate.instance), movingQuantity(candidate, record.request, true), applied);
        }
        else {
          auto row = placedItem(record.request.propertyId, record.request.recordId);
          if (!row) {
            throw ItemRefusal(ItemResult::notFound, fmt::format("record [{}] of property [{}] does not exist", record.request.recordId, record.request.propertyId));
          }
          record.request.guid = ItemGUIDText(row->guid);
          Candidate candidate = rowCandidate(*state, record.request);
          std::set<uint32> focus{row->property_id};
          if (candidate.carried) {
            focus.insert(candidate.carried->id);
          }
          storeInto(client, *state, candidate, focus, record.destinationId, movingQuantity(candidate, record.request, false), applied);
        }
      }
      catch (const ItemRefusal &refusal) {
        LogHousing("Refused [{}]'s layout record for record [{}] of property [{}]: {} (code [{}])", client->GetCleanName(), record.request.recordId,
          record.request.propertyId, refusal.what(), static_cast<uint32>(refusal.result));
        if (!firstRefusal) {
          firstRefusal = refusal.result;
        }
      }
      catch (const std::exception &error) {
        LogError("Housing: [{}]'s layout record for record [{}] of property [{}] failed: {}", client->GetCleanName(), record.request.recordId, record.request.propertyId, error.what());
        if (!firstRefusal) {
          firstRefusal = ItemResult::failed;
        }
      }
    }
    // One result ends the client's request latch: 0 when every record applied, else the first refusal's code (INT-29).
    sendItemResult(client, firstRefusal ? *firstRefusal : ItemResult::success);
    finishApplied(applied, "layout load");
    LogHousing("[{}] loaded a layout onto yard [{}] and house [{}]: [{}] of [{}] records applied", client->GetCleanName(), yardId, houseId, applied.count, records.size());
  }

  void handleStoreAll(Client *client, WireReader &reader) {
    if (reader.remaining()) {
      LogError("Housing: [{}] sent a [{}]-byte store all; it has no body", client->GetCleanName(), reader.remaining());
      return;
    }
    Session *state = session(client);
    if (!state) {
      return;
    }
    try {
      const uint32 location = locationOf(client, *state);
      if (!location) {
        throw ItemRefusal(ItemResult::notPlaceableZone, "the player stands in no yard or house");
      }
      finishBulkMove(client, moveRows(client, *state, location, location, true), "store all");
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, "store all");
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s store all failed: {}", client->GetCleanName(), error.what());
      sendItemResult(client, ItemResult::failed);
    }
  }

  // RoF2 writes 0x613d's byte: 1 from the pack dialog, 0 from the unpack dialog (0x735480; INT-8).
  void handlePack(Client *client, WireReader &reader) {
    const uint8 pack = reader.u8();
    if (reader.failed() || reader.remaining() || pack > 1) {
      LogError("Housing: [{}] sent a malformed pack request", client->GetCleanName());
      return;
    }
    Session *state = session(client);
    if (!state) {
      return;
    }
    const char *request = pack ? "pack" : "unpack";
    try {
      const uint32 location = locationOf(client, *state);
      if (!location) {
        throw ItemRefusal(ItemResult::notPlaceableZone, "the player stands in no yard or house");
      }
      const Property *plot = ancestorOfType(state->properties.at(location), typeBit(DefinitionType::plot) | typeBit(DefinitionType::guildPlot), false, state->lookup());
      if (!plot) {
        throw ItemRefusal(ItemResult::crateRequired, fmt::format("property [{}] stands on no plot", location));
      }
      const auto crate = firstCrateOf(plot->id);
      if (!crate || !crate->placed) {
        throw ItemRefusal(ItemResult::crateRequired, fmt::format("plot [{}]'s moving crate is not placed", plot->id));
      }
      const uint32 crateId = crate->property.id;
      finishBulkMove(client, pack ? moveRows(client, *state, location, crateId, false) : moveRows(client, *state, crateId, location, false), request);
    }
    catch (const ItemRefusal &refusal) {
      refuse(client, refusal, request);
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s {} failed: {}", client->GetCleanName(), request, error.what());
      sendItemResult(client, ItemResult::failed);
    }
  }
}
