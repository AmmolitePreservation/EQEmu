#include "housingTrophies.h"

#include "housing.h"
#include "housingSession.h"
#include "housingStore.h"

#include "../../common/eqemu_logsys.h"
#include "../../common/features.h"
#include "../../common/housingLedger.h"
#include "../../common/itemHousingTail.h"
#include "../../common/item_instance.h"
#include "../../common/repositories/character_tribute_repository.h"
#include "../../common/rulesys.h"
#include "../../common/strings.h"
#include "../client.h"
#include "../string_ids.h"
#include "../zonedb.h"

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <unordered_map>

extern std::map<uint32, TributeData> tribute_list;

namespace housing {
  namespace {
    constexpr uint8 trophyKind = 1;
    constexpr uint32 favorExhausted = 5253;
    constexpr uint32 slotsFull = 5254;

    struct TrophySlot {
      uint32 benefitId = TRIBUTE_NONE;
      uint32 tier = 0;
      bool empty() const { return benefitId == TRIBUTE_NONE; }
    };

    struct TrophyState {
      std::array<TrophySlot, EQ::invtype::TROPHY_TRIBUTE_SIZE> slots;
      bool active = false;
      Timer timer;
      bool holdsAny() const {
        return std::any_of(slots.begin(), slots.end(), [](const TrophySlot &slot) { return !slot.empty(); });
      }
      void start(uint32 milliseconds) {
        active = true;
        timer.Start(milliseconds);
      }
      void stop() {
        active = false;
        timer.Disable();
      }
    };

    std::unordered_map<Client *, TrophyState> states;

    TrophyState *stateOf(Client *client) {
      auto found = states.find(client);
      return found == states.end() ? nullptr : &found->second;
    }

    const TributeLevel_Struct *tierOf(uint32 benefitId, uint32 tier) {
      auto found = tribute_list.find(benefitId);
      if (found == tribute_list.end() || found->second.is_guild || !EQ::isTrophyBenefit(benefitId) || tier >= found->second.tier_count) {
        return nullptr;
      }
      return &found->second.tiers[tier];
    }

    // The client lists the trophies placed on the character's plots and in the houses standing there, and leaves out what an
    // expired plot holds (0x5b1b50, 0x5b64c0).
    std::set<uint32> availableBenefits(uint32 characterId) {
      std::set<uint32> benefits;
      for (const auto &property : propertiesOwnedBy(characterId)) {
        if (property.upkeep_expired_time || definitionTypes(content_db, {property.definition_id}).at(property.definition_id) != plotType) {
          continue;
        }
        for (const auto &row : placedUnder(database, content_db, property).placedItems) {
          const EQ::ItemHousingTail *tail = EQ::placeableTail(row.item_id);
          if (tail && tail->trophyBenefitId >= 0) {
            benefits.insert(static_cast<uint32>(tail->trophyBenefitId));
          }
        }
      }
      return benefits;
    }

    void saveSlots(Client *client, const TrophyState &state) {
      std::vector<CharacterTributeRepository::CharacterTribute> rows;
      for (size_t index = 0; index < state.slots.size(); index++) {
        if (!state.slots[index].empty()) {
          auto row = CharacterTributeRepository::NewEntity();
          row.character_id = client->CharacterID();
          row.kind = trophyKind;
          row.slot = static_cast<uint8>(index);
          row.tribute = state.slots[index].benefitId;
          row.tier = static_cast<uint8>(state.slots[index].tier);
          rows.push_back(row);
        }
      }
      Transaction transaction(database);
      query(database, fmt::format("DELETE FROM character_tribute WHERE character_id = {} AND kind = {}", client->CharacterID(), trophyKind));
      if (!rows.empty() && CharacterTributeRepository::InsertMany(database, rows) != static_cast<int>(rows.size())) {
        throw std::runtime_error(fmt::format("the trophy benefits of character [{}] could not be written", client->CharacterID()));
      }
      transaction.commit();
    }

    void sendTrophyTimer(Client *client, const TrophyState &state) {
      sendMessage(client, OP_TrophyPersonalTimer, WireWriter().u32(state.active ? state.timer.GetRemainingTime() : static_cast<uint32>(Tribute_duration)));
    }

    // The slots changed: they are stored, the timer runs while any holds a benefit, and the client and its bonuses follow.
    void applySlots(Client *client, TrophyState &state) {
      if (!state.holdsAny()) {
        state.stop();
      }
      else if (!state.active) {
        state.start(Tribute_duration);
      }
      saveSlots(client, state);
      saveTrophyTime(client);
      sendTrophies(client);
      client->CalcBonuses();
    }

    // Slots whose trophy no longer stands on a plot of the character's, or whose benefit is defined no more, are emptied.
    bool dropUnavailable(Client *client, TrophyState &state) {
      if (!state.holdsAny()) {
        return false;
      }
      const auto available = availableBenefits(client->CharacterID());
      bool dropped = false;
      for (TrophySlot &slot : state.slots) {
        if (!slot.empty() && (!available.count(slot.benefitId) || !tierOf(slot.benefitId, slot.tier))) {
          LogHousing("[{}]'s trophy benefit [{}] ends: its trophy stands on none of their plots", client->GetCleanName(), slot.benefitId);
          slot = TrophySlot();
          dropped = true;
        }
      }
      return dropped;
    }

    uint32 activeCost(const TrophyState &state) {
      uint32 cost = 0;
      for (const TrophySlot &slot : state.slots) {
        if (!slot.empty()) {
          cost += tierOf(slot.benefitId, slot.tier)->cost;
        }
      }
      return cost;
    }

    void charge(Client *client, TrophyState &state) {
      const uint32 cost = activeCost(state);
      if (cost > client->GetPP().tribute_points) {
        LogHousing("[{}] has [{}] favor for trophy benefits costing [{}]; they end", client->GetCleanName(), client->GetPP().tribute_points, cost);
        state.slots.fill(TrophySlot());
        client->MessageString(Chat::Red, favorExhausted);
        applySlots(client, state);
        return;
      }
      client->AddTributePoints(-static_cast<int32>(cost));
      state.start(Tribute_duration);
      saveTrophyTime(client);
      sendTrophyTimer(client, state);
    }

    std::string refusal(Client *client, const TrophyState &state, uint32 index, uint32 benefitId, uint32 tier) {
      const TributeLevel_Struct *definition = tierOf(benefitId, tier);
      if (!definition) {
        return "no such personal trophy benefit or tier";
      }
      if (client->GetLevel() < definition->level) {
        return fmt::format("the tier needs level [{}]", definition->level);
      }
      for (size_t other = 0; other < state.slots.size(); other++) {
        if (other != index && state.slots[other].benefitId == benefitId) {
          return fmt::format("the benefit is active in slot [{}]", other);
        }
      }
      if (!availableBenefits(client->CharacterID()).count(benefitId)) {
        return "its trophy stands on none of their plots";
      }
      return {};
    }
  }

  void loadTrophies(Client *client) {
    states.erase(client);
    if (!RuleB(Housing, EnableTrophyTribute)) {
      return;
    }
    TrophyState &state = states[client];
    for (const auto &row : CharacterTributeRepository::GetWhere(database, fmt::format("character_id = {} AND kind = {}", client->CharacterID(), trophyKind))) {
      state.slots.at(row.slot) = TrophySlot{row.tribute, row.tier};
    }
    if (dropUnavailable(client, state)) {
      saveSlots(client, state);
    }
    if (!state.holdsAny()) {
      return;
    }
    auto result = query(database, fmt::format("SELECT trophy_tribute_time_remaining FROM character_data WHERE id = {}", client->CharacterID()));
    const uint32 remaining = result.RowCount() ? Strings::ToUnsignedInt(result.begin()[0]) : 0;
    state.start(remaining && remaining <= Tribute_duration ? remaining : static_cast<uint32>(Tribute_duration));
  }

  void saveTrophyTime(Client *client) {
    const TrophyState *state = stateOf(client);
    if (!state) {
      return;
    }
    query(database, fmt::format("UPDATE character_data SET trophy_tribute_active = {}, trophy_tribute_time_remaining = {} WHERE id = {}",
      state->active ? 1 : 0, state->active ? state->timer.GetRemainingTime() : 0, client->CharacterID()));
  }

  // 0x7697 empties the client's trophy slots of their items, so each active tier's item follows it.
  void sendTrophies(Client *client) {
    const TrophyState *state = stateOf(client);
    if (!state) {
      return;
    }
    WireWriter message;
    message.u32(state->active ? 1 : 0);
    for (const TrophySlot &slot : state->slots) {
      message.u32(slot.benefitId);
    }
    for (const TrophySlot &slot : state->slots) {
      message.u32(slot.tier);
    }
    sendMessage(client, OP_TrophyPersonalSlots, message);
    sendTrophyTimer(client, *state);
    for (size_t index = 0; index < state->slots.size(); index++) {
      const TrophySlot &slot = state->slots[index];
      if (slot.empty()) {
        continue;
      }
      const uint32 itemId = tierOf(slot.benefitId, slot.tier)->tribute_item_id;
      const std::unique_ptr<EQ::ItemInstance> item(database.CreateItem(itemId));
      if (!item) {
        LogError("Housing: trophy benefit [{}] tier [{}] names item [{}], which does not exist", slot.benefitId, slot.tier, itemId);
        continue;
      }
      client->SendItemPacket(static_cast<int16>(EQ::invslot::TROPHY_TRIBUTE_BEGIN + index), item.get(), ItemPacketTributeItem);
    }
  }

  std::vector<uint32> trophyBenefitItems(Client *client) {
    std::vector<uint32> items;
    if (const TrophyState *state = stateOf(client)) {
      for (const TrophySlot &slot : state->slots) {
        if (!slot.empty()) {
          items.push_back(tierOf(slot.benefitId, slot.tier)->tribute_item_id);
        }
      }
    }
    return items;
  }

  // The client has already changed its own slot, so a refusal sends the slots back as they stand.
  void handleTrophySlot(Client *client, WireReader &reader) {
    const uint32 index = reader.u32();
    const uint32 benefitId = reader.u32();
    const uint32 tier = reader.u32();
    TrophyState *state = stateOf(client);
    if (!state) {
      LogHousing("[{}] asks for trophy benefit [{}] with trophy tribute off", client->GetCleanName(), benefitId);
      return;
    }
    if (reader.failed() || reader.remaining() || index >= state->slots.size()) {
      LogHousing("[{}]'s trophy benefit request for slot [{}] is malformed", client->GetCleanName(), index);
      return;
    }
    TrophySlot &slot = state->slots[index];
    if (benefitId == TRIBUTE_NONE) {
      slot = TrophySlot();
      applySlots(client, *state);
      return;
    }
    const std::string reason = refusal(client, *state, index, benefitId, tier);
    if (!reason.empty()) {
      LogHousing("[{}] may not have trophy benefit [{}] tier [{}]: {}", client->GetCleanName(), benefitId, tier, reason);
      sendTrophies(client);
      return;
    }
    const auto held = std::count_if(state->slots.begin(), state->slots.end(), [](const TrophySlot &other) { return !other.empty(); });
    if (slot.empty() && held >= RuleI(Housing, PersonalTrophySlots)) {
      client->MessageString(Chat::Red, slotsFull);
      sendTrophies(client);
      return;
    }
    slot = TrophySlot{benefitId, tier};
    applySlots(client, *state);
    LogHousing("[{}]'s trophy slot [{}] holds benefit [{}] tier [{}]", client->GetCleanName(), index, benefitId, tier);
  }

  void recheckTrophies(const std::set<uint32> &propertyIds) {
    forEachSession([&](Client *client, Session &session) {
      TrophyState *state = stateOf(client);
      const bool concerned = state && std::any_of(propertyIds.begin(), propertyIds.end(), [&](uint32 id) { return session.properties.count(id) > 0; });
      if (concerned && dropUnavailable(client, *state)) {
        applySlots(client, *state);
      }
    });
  }

  void processTrophies() {
    for (auto &[client, state] : states) {
      if (state.active && state.timer.Check()) {
        charge(client, state);
      }
    }
  }

  void forgetTrophies(Client *client) {
    states.erase(client);
  }
}
