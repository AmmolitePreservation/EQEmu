#ifndef EQEMU_ZONE_HOUSING_HOUSING_CATALOG_H
#define EQEMU_ZONE_HOUSING_HOUSING_CATALOG_H

#include "housingGeometry.h"
#include "housingWire.h"

#include "../../common/repositories/real_estate_cost_items_repository.h"
#include "../../common/repositories/real_estate_definitions_repository.h"
#include "../../common/repositories/real_estate_regions_repository.h"
#include "../../common/repositories/real_estate_zone_templates_repository.h"

#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace housing {
  enum class DefinitionType : uint8 {
    none = 0,
    regularZone = 1,
    guildHall = 2,
    playerHouse = 3,
    plot = 4,
    neighborhood = 5,
    town = 6,
    movingCrate = 7,
    guildPlot = 8
  };

  // RoF2 keys region and current-property placement codes in one map (0x4b2bf0), so region ids stay below every property id.
  constexpr uint32 propertyIdFloor = 100000;

  struct Definition {
    RealEstateDefinitionsRepository::RealEstateDefinitions row;
    std::vector<uint32> children;
    uint32 maxChildren = 0;
    int32 maxNpcItems = -1;
  };

  // An NPC item's spawn (real_estate_npc_items): its NPC, a mount it rides, the race tag RoF2 previews it with, and its menu
  // actions (Live's b codes, in Live's order).
  // What a pet's menu action does (real_estate_npc_item_actions.behavior).
  enum class PetBehavior : uint8 {
    stay = 1,
    walkAround = 2,
    runAround = 3,
    followMe = 4,
    playDead = 5,
    sitDown = 6,
    sitOrStand = 7,
    crouch = 8,
    stand = 9,
    kickTheGnome = 10,
    petTheBear = 11,
    // Live's entry shows nothing when picked (the Decorative Bears' illusion).
    nothing = 12,
    // Never an action: what a pet does when its running tires it.
    nap = 13
  };

  // A pet tires of what it was told after a while and says so (real_estate_npc_item_behavior_ends); one without a row goes on.
  struct PetBehaviorEnd {
    uint32 seconds;
    std::string line;
  };

  struct NpcItemAction {
    uint32 action;
    uint32 label;
    PetBehavior behavior;
  };

  struct TrainingDummy {
    // Level to armor class; a level between two takes the lower's, one past the last the last's.
    std::map<int, int64> armorClasses;
    int64 armorClassAt(int level) const {
      return std::prev(armorClasses.upper_bound(level))->second;
    }
  };

  struct NpcItem {
    uint32 npcTypeId;
    uint32 mountNpcTypeId;
    std::string raceTag;
    std::optional<TrainingDummy> trainingDummy;
    std::vector<NpcItemAction> actions;
    std::map<PetBehavior, PetBehaviorEnd> behaviorEnds;
  };

  // A placed item's aura (real_estate_auras): the auras row (EQEmu's, by its type) its spawn runs, and that row's spell.
  struct AuraItem {
    uint32 auraType;
    uint32 spellId;
  };

  // Where a placed item's action moves the player, held as a door holds its destination (doors.dest_*).
  struct ItemActionDestination {
    std::string zone;
    uint32 instance;
    float x;
    float y;
    float z;
    float heading;
  };

  // A placed item's own menu action (real_estate_item_actions): Live's b code, its label's db_str id, and either the spell it
  // casts on whoever picks it or where it moves them.
  struct ItemAction {
    uint32 action;
    uint32 label;
    uint32 spellId;
    std::optional<ItemActionDestination> destination;
  };

  struct CostOption {
    uint32 key;
    uint32 currency;
    std::vector<RealEstateCostItemsRepository::RealEstateCostItems> items;
  };

  struct Cost {
    uint32 id;
    std::vector<CostOption> options;
  };

  using ZoneTemplate = RealEstateZoneTemplatesRepository::RealEstateZoneTemplates;

  RegionBox regionBox(const RealEstateRegionsRepository::RealEstateRegions &region);

  class Catalog {
  public:
    bool load();
    bool valid() const { return loaded; }
    // Counts the loads, so a session can tell whether its client holds this catalog.
    uint32 loadGeneration() const { return generation; }
    const Definition *definition(uint32 id) const;
    const Cost *cost(uint32 id) const;
    const CostOption *option(uint32 costId, uint32 currency) const;
    const RealEstateRegionsRepository::RealEstateRegions *region(uint32 id) const;
    // The box of the definition's region; none for a definition without one (a neighborhood, a house, a crate).
    std::optional<RegionBox> regionBoxOf(uint32 definitionId) const;
    const ZoneTemplate *zoneTemplate(uint32 dzId) const;
    bool isZoneTemplate(uint32 zoneId, uint16 zoneVersion) const;
    const NpcItem *npcItem(uint32 itemId) const;
    // The NPC items of the items table that no usable real_estate_npc_items row names; they cannot be placed.
    const std::set<uint32> &npcItemsWithoutRow() const { return npcItemsWithoutRows; }
    const AuraItem *auraItem(uint32 itemId) const;
    std::set<uint32> auraSpellIds() const;
    std::set<uint32> auraItemIds() const;
    const std::vector<ItemAction> &itemActions(uint32 itemId) const;
    const std::map<uint32, Definition> &allDefinitions() const { return definitions; }
    const std::map<uint32, RealEstateRegionsRepository::RealEstateRegions> &allRegions() const { return regions; }
    WireWriter message(int upkeepPercent) const;
    const std::vector<std::string> &problems() const { return lastProblems; }

  private:
    std::map<uint32, Definition> definitions;
    std::map<uint32, Cost> costs;
    std::set<uint32> upkeepCostIds;
    std::map<uint32, RealEstateRegionsRepository::RealEstateRegions> regions;
    std::map<uint32, ZoneTemplate> templates;
    std::map<uint32, NpcItem> npcItems;
    std::set<uint32> npcItemsWithoutRows;
    std::map<uint32, AuraItem> auraItems;
    std::map<uint32, std::vector<ItemAction>> itemActionRows;
    std::vector<std::string> lastProblems;
    bool loaded = false;
    uint32 generation = 0;
  };

  Catalog &catalog();
}

#endif
