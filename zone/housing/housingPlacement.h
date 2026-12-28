#ifndef EQEMU_ZONE_HOUSING_HOUSING_PLACEMENT_H
#define EQEMU_ZONE_HOUSING_HOUSING_PLACEMENT_H

#include "housingAccess.h"
#include "housingItems.h"
#include "housingSession.h"
#include "housingWire.h"

#include "../../common/housingEventTypes.h"
#include "../../common/housingPlacementRules.h"

#include <string>
#include <vector>

class Client;

namespace housing {
  // The common header of the item requests (0x626e, 0x711a, 0x2036, 0x3424; windows/RealEstateItemsWnd.md, Request structs).
  struct ItemRequest {
    std::string guid;
    WireItemLocation location;
    uint32 propertyId;
    uint32 recordId;
    uint32 quantity;
  };

  constexpr size_t itemRequestSize = 0x2c;
  bool readItemRequest(WireReader &reader, ItemRequest &request);

  void handlePlaceRequest(Client *client, WireReader &reader);
  void handlePlaceCommit(Client *client, WireReader &reader);
  void handleMoveToInventory(Client *client, WireReader &reader);
  void handleMoveToStorage(Client *client, WireReader &reader);
  void handleStoreAll(Client *client, WireReader &reader);
  void handlePack(Client *client, WireReader &reader);
  void handleHouseSwap(Client *client, WireReader &reader);
  void handleLoadLayout(Client *client, WireReader &reader);

  // The facts of the pick-up rule a menu's Move to Inventory and the move itself share; the move adds LORE, the limit and room.
  PickUpFacts pickUpAccessFacts(Client *client, const Property &holder, const Property *carried, bool carriesItems, const PlacedItem &record,
    const EQ::ItemData &item, const Property *plot, const PropertyLookup &lookup, const AccessListLookup &listOf);

  void sendItemResult(Client *client, ItemResult result);
  // The plot whose region holds the player, else the current property (the client's +0x94).
  uint32 standingProperty(Client *client, const Session &state);
  void cancelPlacement(Client *client, const std::string &reason);
  // The free slot an item goes to, or the cursor, behind what it holds, when no slot takes it (Live, STT-12 and EQPOP-135).
  int16 freeSlotOrCursor(Client *client, const EQ::ItemData *item);
  // Puts an item in a free inventory slot or on the cursor as the last step of a transaction and commits it. After a failed
  // save or commit the character does not have the item, so neither side keeps half a hand-over.
  void giveAndCommit(Client *client, Transaction &transaction, int16 slot, EQ::ItemInstance &item);
  // A placed or stored row leaves its place: its world object or spawn goes, an open container closes, editors stop editing it.
  void withdrawRow(const PlacedItem &row);
  // Records another zone placed or withdrew (an item list event): where their property is shown here, a withdrawn record's
  // object or spawn goes and a placed one is read back and shown (INT-30).
  void applyItemListChange(const std::vector<ItemListChangedRecord> &records);
}

#endif
