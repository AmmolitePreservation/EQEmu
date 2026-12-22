#ifndef EQEMU_ZONE_HOUSING_HOUSING_H
#define EQEMU_ZONE_HOUSING_HOUSING_H

#include "../../common/item_location.h"
#include "../../common/types.h"

#include <glm/vec4.hpp>

#include <optional>
#include <string>
#include <vector>

class Client;
class Doors;
namespace EQ {
  class ItemInstance;
  struct ItemData;
}
class EQApplicationPacket;
class Mob;
class NPC;
class Seperator;
class ServerPacket;

namespace EQ {
  class ItemInstance;
}

namespace housing {
  // Next to client.h's POPUPID_* ids, which end at 1000001.
  constexpr uint32 geodePopupId = 1000002;

  bool onZoneBoot();
  void onZoneShutdown();
  void process();
  void handlePacket(Client *client, const EQApplicationPacket *app);
  void onZoneContents(Client *client);
  void onZoneIn(Client *client);
  // The character's trophy benefits, read as the character loads so that the first bonuses hold them.
  void loadTrophies(Client *client);
  void saveTrophyTime(Client *client);
  std::vector<uint32> trophyBenefitItems(Client *client);
  void onGuildChanged(Client *client);
  bool guildTrophiesOptedIn(Client *client);
  uint32 guildTrophyTime(uint32 guildId);
  void onDisconnect(Client *client);
  uint32 hostedCopyPropertyId();
  struct ExitPoint {
    uint32 zoneId;
    uint16 instanceId;
    glm::vec4 position;
  };
  std::optional<ExitPoint> zoneLineExit(Client *client);
  void handleServerPacket(ServerPacket *pack);
  void handleFindRequest(Client *client, uint32 type, int32 propertyId, int32 recordId);
  void handleContainerOpened(Client *client, const EQApplicationPacket *app);
  bool handleDoorClick(Client *client, Doors *door);
  void handleAnchorEffect(Mob *caster, Mob *target, uint16 spellEffect, uint16 spellId, int32 anchorItemId);
  void handleItemCastFinished(Client *client, uint16 spellId, uint32 inventorySlot);
  uint32 guildHallGuildId();
  bool hostsGuildHall();
  bool isGuildHallZone(uint32 zoneId);
  bool guildBankServes(uint32 guildId);
  bool refuseGuildBank(Client *client);
  bool endGuildHousing(Client *actor, uint32 guildId);
  void onCarriedPropertyReceived(Client *client, uint32 propertyId);
  void retireWithCarriedProperty(Client *client, const EQ::ItemInstance &item, ItemRetirement reason);
  bool questOpenPurchase(Client *client, uint32 propertyId);
  bool questEnter(Client *client, uint32 propertyId);
  uint32 questGuildHallProperty(Client *client);
  void questLeave(Client *client);
  bool questUseNeighborhoodWrit(Client *client, uint32 definitionId);
  bool questHasPermission(Client *client, uint32 propertyId, int permission);
  // A lore item, or one of its lore group, among the items the character owns in any real estate, placed or stored;
  // exceptRecord leaves out the record being moved.
  bool loreInRealEstate(uint32 characterId, const EQ::ItemData *item, uint32 exceptRecord = 0);
  void handleCommand(Client *client, const Seperator *sep);
  // After a rename renamed the character's access entries, every zone shows those lists again.
  void onCharacterRenamed(const std::string &newName);
}

#endif
