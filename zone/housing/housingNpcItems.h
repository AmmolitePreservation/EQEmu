#ifndef EQEMU_ZONE_HOUSING_HOUSING_NPC_ITEMS_H
#define EQEMU_ZONE_HOUSING_HOUSING_NPC_ITEMS_H

#include "housingItems.h"

#include <functional>

class Client;
class NPC;

namespace housing {
  bool isTrainingDummyAction(uint32 action);
  bool isNpcItemId(uint32 itemId);

  void spawnShownNpcItems();
  void spawnNpcItem(const PlacedItem &row);
  void despawnNpcItem(uint32 recordId);
  NPC *npcItemSpawn(uint32 recordId);
  void forEachNpcItemSpawn(const std::function<void(const PlacedItem &, NPC *)> &visit);
  void processNpcItems();
  void resetNpcItems();
  void performNpcItemAction(Client *client, const PlacedItem &row, uint32 action);
}

#endif
