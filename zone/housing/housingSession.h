#ifndef EQEMU_ZONE_HOUSING_HOUSING_SESSION_H
#define EQEMU_ZONE_HOUSING_HOUSING_SESSION_H

#include "housingAccess.h"
#include "housingStore.h"

#include "../../common/housingAugmentaterRules.h"
#include "../../common/housingPlacementRules.h"

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

class Client;

namespace housing {
  // The client's item location: u32 type, then three u16 indexes (RoF2's InventorySlot_Struct); all -1 for a placed item.
  struct WireItemLocation {
    uint32 type = 0xFFFFFFFF;
    int16 slot = -1;
    int16 subIndex = -1;
    int16 augIndex = -1;
  };

  // A placement in progress (S5), from the server's begin reply until a commit succeeds, the client starts another or the
  // server cancels it. The client holds its request latch until each request's result arrives; awaitingCommit is the server's
  // side of it, set only between the begin and the commit.
  struct Placement {
    bool editing = false;
    WireItemLocation location;
    int16 inventorySlot = -1;
    uint32 sourcePropertyId = 0;
    uint32 sourceRecordId = 0;
    std::string guid;
    uint32 contextPropertyId = 0;
    MountTilts tilts{0.0f, 0.0f};
    bool awaitingCommit = false;
  };

  // Rebuilt at zone-in and on every property refresh; the per-client state below the zone data carries across refreshes.
  struct Session {
    uint32 currentPropertyId = 0;
    std::set<uint32> hostedIds;
    std::vector<uint32> ownedIds;
    std::vector<uint32> carriedIds;
    std::map<uint32, Property> properties;
    std::map<uint32, AccessList> accessLists;
    std::optional<Placement> placement;
    std::optional<AugmentaterMode> augmentaterMode;
    // The client holds the records of knownIds: relatedIds, whose item and access lists it gets too, the current property's line
    // and those revealed on demand.
    std::set<uint32> relatedIds;
    std::set<uint32> knownIds;
    // The plots whose access list names the character and that nothing else relates: Live sends such a plot's record and an
    // empty item list, and its lists only while the character stands in its yard (ZIN-16).
    std::set<uint32> namedIds;
    // The plot whose yard the player stands in, in a zone that hosts no interior: related while they stand there (AUD-61).
    uint32 visitedYardId = 0;
    // A click on the teleflinger arms the next Go of Plot Search: Live's client keeps this flag, set by its 0x8a99, which RoF2 lacks (Q17).
    bool flingArmed = false;
    // The catalog load the client received at zone-in; its option keys are positions in that catalog (AUD-28).
    uint32 catalogGeneration = 0;
    PropertyLookup lookup() const;
    AccessListLookup accessLookup() const;
  };

  bool housingActive();
  bool reloadCatalog();
  Session *session(Client *client);
  void forEachSession(const std::function<void(Client *, Session &)> &visit);
  void refreshClients(const std::set<uint32> &propertyIds, const std::set<uint32> &characterIds);
  void refreshItemLists(const std::set<uint32> &propertyIds);
  void revealProperties(Client *client, const std::set<uint32> &propertyIds);
  std::string propertyName(uint32 propertyId);
  bool hostedHere(const Property &property);
  int64 currentTime();
}

#endif
