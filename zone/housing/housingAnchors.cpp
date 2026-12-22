#include "housing.h"

#include "housingAccess.h"
#include "housingAnchors.h"
#include "housingInteriors.h"
#include "housingItems.h"
#include "housingSession.h"

#include "../../common/eqemu_logsys.h"
#include "../../common/spdat.h"
#include "../client.h"
#include "../guild_mgr.h"
#include "../mob.h"
#include "../zonedb.h"

#include <map>
#include <stdexcept>

namespace housing {
  namespace {
    constexpr uint32 primaryAnchor = 52584;
    constexpr uint32 secondaryAnchor = 52585;
    constexpr uint32 guildHallAnchor = 50874;
    constexpr size_t answerSize = 0x54;
    constexpr size_t nameLength = 64;
    constexpr uint32 none = 0xFFFFFFFF;
    // Live lands the feet at the anchor's own height, facing as the zone's arrivals do, however the anchor or the caster is turned (INT-23).
    constexpr float landingHeight = 3.5f;
    // The client's anchor dialog closes after 30 s (0x4d3aa0).
    constexpr int64 offerSeconds = 30;

    // The caster's own lines (a self Gate whose house stood in no yard printed 5452, Live 2026-12-22), a target's, and those of an
    // accepted offer that no longer holds.
    constexpr uint32 castNoAnchor = 5448;
    constexpr uint32 castNoGuildAnchor = 5449;
    constexpr uint32 castUpkeepExpired = 5450;
    constexpr uint32 castNoAccess = 5451;
    constexpr uint32 castNotInYard = 5452;
    constexpr uint32 targetNoAnchor = 5453;
    constexpr uint32 targetNoGuildAnchor = 5447;
    constexpr uint32 targetUpkeepExpired = 5348;
    constexpr uint32 targetNoAccess = 5330;
    constexpr uint32 targetNotInYard = 5347;
    constexpr uint32 acceptedNoAccess = 5346;
    constexpr uint32 acceptedGone = 5349;
    constexpr uint32 acceptedNotInYard = 5350;
    constexpr uint32 acceptedUpkeepExpired = 5351;

    struct Offer {
      uint32 propertyId;
      uint32 recordId;
      int64 expiresAt;
    };

    std::map<uint32, Offer> offers;

    // A personal anchor is the one its owner placed (Lore: one of a kind, INT-7); a Guild Hall Anchor is the guild's, in its
    // guild plot or the hall on it. Of several Guild Hall Anchors the first placed is used (INT-21).
    std::optional<PlacedItem> anchorFor(Client *owner, uint32 anchorItemId) {
      std::string where;
      if (anchorItemId == guildHallAnchor) {
        if (!owner->IsInAGuild()) {
          return std::nullopt;
        }
        where = fmt::format(
          "property_id IN (SELECT id FROM real_estate_properties WHERE guild_id = {0} UNION SELECT c.id FROM real_estate_properties c "
          "JOIN real_estate_properties p ON p.id = c.parent_id WHERE p.guild_id = {0})", owner->GuildID()
        );
      }
      else if (anchorItemId == primaryAnchor || anchorItemId == secondaryAnchor) {
        where = fmt::format("owner_character_id = {}", owner->CharacterID());
      }
      else {
        throw std::runtime_error(fmt::format("anchor effect names item [{}], which is no anchor", anchorItemId));
      }
      auto rows = RealEstateItemsRepository::GetWhere(database, fmt::format("item_id = {} AND placed = 1 AND {} ORDER BY id LIMIT 1", anchorItemId, where));
      return rows.empty() ? std::nullopt : std::optional<PlacedItem>(rows.front());
    }

    void sendOffer(Client *target, Mob *caster, const PlacedItem &anchor) {
      const std::string location = propertyName(anchor.property_id);
      WireWriter message;
      // Guild id -1 always: Live's Guild Hall Anchor prompt was 5329, which RoF2 shows only for a player anchor (0x4d37c8).
      message.cString(std::string(caster->GetCleanName()).substr(0, nameLength - 1))
        .u32(0)
        .u32(anchor.property_id)
        .u32(anchor.id)
        .u32(none)
        .u32(none)
        .lengthString(location);
      sendMessage(target, OP_RealEstateAnchorTeleport, message);
      offers[target->CharacterID()] = Offer{anchor.property_id, anchor.id, currentTime() + offerSeconds};
      LogHousing("Offered [{}] the anchor of record [{}] in property [{}]", target->GetCleanName(), anchor.id, anchor.property_id);
    }

    bool refuseCast(Client *client, EntryState state, uint32 propertyId, Mob *caster) {
      if (state == EntryState::open) {
        return false;
      }
      const std::string name = propertyName(propertyId);
      if (client == caster) {
        client->MessageString(Chat::Red, state == EntryState::notInYard ? castNotInYard : state == EntryState::upkeepExpired ? castUpkeepExpired : castNoAccess, name.c_str());
      }
      else {
        const uint32 message = state == EntryState::notInYard ? targetNotInYard : state == EntryState::upkeepExpired ? targetUpkeepExpired : targetNoAccess;
        client->MessageString(Chat::Red, message, caster->GetCleanName(), name.c_str());
      }
      return true;
    }

    void sayNoAnchor(Client *client, Client *owner, Mob *caster, uint32 anchorItemId) {
      const std::string guild = anchorItemId == guildHallAnchor && owner->IsInAGuild() ? guild_mgr.GetGuildNameByID(owner->GuildID()) : std::string();
      if (client == caster) {
        client->MessageString(Chat::Red, guild.empty() ? castNoAnchor : castNoGuildAnchor, guild.c_str());
      }
      else {
        client->MessageString(Chat::Red, guild.empty() ? targetNoAnchor : targetNoGuildAnchor, caster->GetCleanName(), guild.c_str());
      }
    }

    void moveToAnchor(Client *client, const PlacedItem &anchor, EntryCheck check) {
      moveInto(client, *check.property, glm::vec3(anchor.x, anchor.y, anchor.z + landingHeight));
    }
  }

  // 437 sends the target to the caster's anchor, 438 to the target's own; a self Gate moves at once, every other cast asks (INT-7).
  void handleAnchorEffect(Mob *caster, Mob *target, uint16 spellEffect, uint16 spellId, int32 anchorItemId) {
    if (!housingActive() || !caster || !target || !target->IsClient()) {
      return;
    }
    Client *client = target->CastToClient();
    try {
      Client *owner = spellEffect == SE_TranslocatetoAnchor ? client : caster->IsClient() ? caster->CastToClient() : nullptr;
      if (!owner) {
        LogHousing("Anchor spell [{}] cast by a non-player on [{}]; nothing happens", spellId, client->GetCleanName());
        return;
      }
      const bool selfGate = caster == target && spells[spellId].target_type == ST_Self;
      const auto anchor = anchorFor(owner, static_cast<uint32>(anchorItemId));
      if (!anchor) {
        sayNoAnchor(client, owner, caster, static_cast<uint32>(anchorItemId));
        return;
      }
      const EntryCheck check = checkEntry(client, anchor->property_id);
      if (refuseCast(client, check.state, anchor->property_id, caster)) {
        return;
      }
      if (selfGate) {
        moveToAnchor(client, *anchor, check);
        return;
      }
      sendOffer(client, caster, *anchor);
    }
    catch (const std::exception &error) {
      LogError("Housing: anchor spell [{}] on [{}] failed: {}", spellId, client->GetCleanName(), error.what());
    }
  }

  // The client echoes the offer's 0x54 bytes on Yes and sends nothing on No (README, 0x7bb1).
  void handleAnchorAnswer(Client *client, WireReader &reader) {
    if (reader.remaining() != answerSize) {
      LogError("Housing: [{}] sent a [{}]-byte anchor answer; it is [{}] bytes", client->GetCleanName(), reader.remaining(), answerSize);
      return;
    }
    reader.skip(nameLength);
    reader.u32();
    const uint32 propertyId = reader.u32();
    const uint32 recordId = reader.u32();
    auto offer = offers.find(client->CharacterID());
    if (offer == offers.end() || offer->second.propertyId != propertyId || offer->second.recordId != recordId || currentTime() > offer->second.expiresAt) {
      LogHousing("[{}] accepted an anchor teleport to record [{}] of property [{}] they were not offered", client->GetCleanName(), recordId, propertyId);
      return;
    }
    offers.erase(offer);
    try {
      const auto anchor = placedItem(propertyId, recordId);
      const EntryCheck check = checkEntry(client, propertyId);
      if (!anchor || !anchor->placed) {
        client->MessageString(Chat::Red, acceptedGone, check.property ? propertyName(propertyId).c_str() : "");
        return;
      }
      if (check.state != EntryState::open) {
        const uint32 message = check.state == EntryState::gone ? acceptedGone : check.state == EntryState::notInYard ? acceptedNotInYard
          : check.state == EntryState::upkeepExpired ? acceptedUpkeepExpired : acceptedNoAccess;
        client->MessageString(Chat::Red, message, check.property ? propertyName(propertyId).c_str() : "");
        return;
      }
      moveToAnchor(client, *anchor, check);
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s anchor teleport to record [{}] failed: {}", client->GetCleanName(), recordId, error.what());
    }
  }

  void forgetAnchorOffer(Client *client) {
    offers.erase(client->CharacterID());
  }
}
