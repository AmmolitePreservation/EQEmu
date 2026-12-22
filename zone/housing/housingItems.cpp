#include "housingItems.h"

#include "housing.h"
#include "housingStore.h"

#include "../../common/eqemu_logsys.h"
#include "../../common/item_layer.h"
#include "../../common/patches/rof2.h"
#include "../zonedb.h"

namespace housing {
  namespace {
    // Live names a record's placer only where the placer is not the owner of the property that holds it (REC-25).
    bool writeItemEntry(WireWriter &message, const PlacedItem &row, uint32 holderOwnerId, const EQ::ItemInstance &instance,
      const std::map<uint32, CharacterIdentity> &owners) {
      const CharacterIdentity *owner = nullptr;
      if (row.owner_character_id && row.owner_character_id != holderOwnerId) {
        auto found = owners.find(row.owner_character_id);
        if (found == owners.end()) {
          LogError("Housing: property [{}] record [{}] was placed by character [{}], which does not exist; not sent", row.property_id, row.id, row.owner_character_id);
          return false;
        }
        owner = &found->second;
      }
      message.u32(row.property_id)
        .u32(row.id)
        .u8(row.placed)
        .u32(row.upkeep_expired_at)
        .f32(row.heading)
        .f32(row.pitch)
        .f32(row.roll)
        .f32(row.scale)
        .f32(row.y)
        .f32(row.x)
        .f32(row.z)
        .lengthString(owner ? owner->name : "")
        .lengthString(owner ? std::to_string(owner->accountId) : "");
      const std::string serialized = RoF2::SerializeItemForHousing(&instance, EQ::invslot::SLOT_INVALID, ItemPacketViewLink);
      message.bytes(serialized.data(), serialized.size());
      return true;
    }
  }

  bool loreInRealEstate(uint32 characterId, const EQ::ItemData *item, uint32 exceptRecord) {
    if (!item || !item->LoreFlag || item->LoreGroup == 0) {
      return false;
    }
    try {
      std::string itemIds = std::to_string(item->ID);
      if (item->LoreGroup > 0) {
        auto rows = content_db.QueryDatabase(fmt::format("SELECT id FROM items WHERE loregroup = {}", item->LoreGroup));
        if (!rows.Success()) {
          throw std::runtime_error(fmt::format("lore group [{}] could not be read: {}", item->LoreGroup, rows.ErrorMessage()));
        }
        for (auto row : rows) {
          itemIds += fmt::format(", {}", row[0]);
        }
      }
      return !RealEstateItemsRepository::GetWhere(
        database, fmt::format("owner_character_id = {} AND item_id IN ({}) AND id <> {} LIMIT 1", characterId, itemIds, exceptRecord)
      ).empty();
    }
    catch (const std::exception &error) {
      // Unread, the item counts as held: a refused lore item is put right by a retry, a second one is not.
      LogError("Housing: lore item [{}] in character [{}]'s real estate could not be read: {}", item->ID, characterId, error.what());
      return true;
    }
  }

  std::vector<PlacedItem> itemsOf(const std::set<uint32> &propertyIds) {
    if (propertyIds.empty()) {
      return {};
    }
    return RealEstateItemsRepository::GetWhere(database, fmt::format("property_id IN ({}) ORDER BY property_id, id", idList(propertyIds)));
  }

  HeldInstances itemInstancesOf(const std::set<uint32> &propertyIds) {
    HeldInstances instances;
    if (propertyIds.empty()) {
      return instances;
    }
    for (const auto &held : ItemLayer::Load(database, database, fmt::format("holder_type = 'real_estate' AND holder_id IN ({})", idList(propertyIds)))) {
      instances[ItemGUIDText(held.inst->GetGUID())].reset(held.inst);
    }
    return instances;
  }

  std::unique_ptr<EQ::ItemInstance> itemInstance(const PlacedItem &row) {
    return std::unique_ptr<EQ::ItemInstance>(ItemLayer::LoadOne(database, database, row.guid));
  }

  WireWriter itemList(uint32 propertyId, uint32 holderOwnerId, const std::vector<PlacedItem> &rows, const HeldInstances &instances,
    const std::map<uint32, CharacterIdentity> &owners) {
    WireWriter entries;
    uint32 count = 0;
    for (const auto &row : rows) {
      if (row.property_id != propertyId) {
        continue;
      }
      auto instance = instances.find(ItemGUIDText(row.guid));
      if (instance == instances.end()) {
        LogError("Housing: property [{}] record [{}] holds item [{}], which did not load; not sent", row.property_id, row.id, row.item_id);
        continue;
      }
      if (writeItemEntry(entries, row, holderOwnerId, *instance->second, owners)) {
        count++;
      }
    }
    WireWriter message;
    message.u32(propertyId).u32(count).bytes(entries.content().data(), entries.content().size());
    return message;
  }

  WireWriter itemReplacement(const PlacedItem &row, uint32 holderOwnerId) {
    const auto instance = itemInstance(row);
    WireWriter message;
    message.u32(row.property_id);
    if (!instance || !writeItemEntry(message, row, holderOwnerId, *instance, characterIdentities({row.owner_character_id}))) {
      throw std::runtime_error(fmt::format("record [{}] holds item [{}], which did not load", row.id, row.item_id));
    }
    return message;
  }

  std::optional<PlacedItem> placedItem(uint32 propertyId, uint32 recordId) {
    auto rows = RealEstateItemsRepository::GetWhere(database, fmt::format("id = {} AND property_id = {}", recordId, propertyId));
    if (rows.empty()) {
      return std::nullopt;
    }
    return rows.front();
  }
}
