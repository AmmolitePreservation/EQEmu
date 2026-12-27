#include "housingTrophies.h"

#include "housing.h"
#include "housingAccess.h"
#include "housingEvents.h"
#include "housingSession.h"
#include "housingStore.h"

#include "../../common/eqemu_logsys.h"
#include "../../common/features.h"
#include "../../common/housingLedger.h"
#include "../../common/housingTrophies.h"
#include "../../common/itemHousingTail.h"
#include "../../common/item_instance.h"
#include "../../common/repositories/character_tribute_repository.h"
#include "../../common/rulesys.h"
#include "../../common/strings.h"
#include "../client.h"
#include "../entity.h"
#include "../guild_mgr.h"
#include "../string_ids.h"
#include "../zonedb.h"

#include <algorithm>
#include <array>
#include <memory>
#include <stdexcept>
#include <unordered_map>

extern std::map<uint32, TributeData> tribute_list;
extern EntityList entity_list;

namespace housing {
  namespace {
    constexpr uint8 trophyKind = 1;
    constexpr uint32 favorExhausted = 5253;
    constexpr uint32 slotsFull = 5254;
    constexpr uint32 optedOutBy = 756;
    constexpr uint32 cannotActivateLocked = 758;
    constexpr uint32 alreadyLocked = 759;
    constexpr uint32 noTrophyAccess = 760;
    constexpr uint32 mayNotModifyGuildTrophies = 5437;
    constexpr uint32 optInCommand = 0x2fb;

    struct TrophySlot {
      uint32 benefitId = TRIBUTE_NONE;
      uint32 tier = 0;
      bool empty() const { return benefitId == TRIBUTE_NONE; }
    };

    struct TrophyState {
      std::array<TrophySlot, EQ::invtype::TROPHY_TRIBUTE_SIZE> slots;
      bool active = false;
      Timer timer;
      bool guildOptedIn = false;
      bool editsGuildTrophies = false;
      uint32 editedGuildId = 0;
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

    // World's word on each guild's trophies, and its clock as of then.
    struct GuildView {
      GuildTrophies trophies;
      uint32 favor = 0;
      Timer timer;
    };
    std::unordered_map<uint32, GuildView> guildViews;

    TrophyState *stateOf(Client *client) {
      auto found = states.find(client);
      return found == states.end() ? nullptr : &found->second;
    }

    const TributeLevel_Struct *definedTier(uint32 benefitId, uint32 tier, bool ofGuild) {
      auto found = tribute_list.find(benefitId);
      if (found == tribute_list.end() || found->second.is_guild != ofGuild || !EQ::isTrophyBenefit(benefitId) || tier >= found->second.tier_count) {
        return nullptr;
      }
      return &found->second.tiers[tier];
    }

    const TributeLevel_Struct *tierOf(uint32 benefitId, uint32 tier) {
      return definedTier(benefitId, tier, false);
    }

    std::set<uint32> availableBenefits(uint32 characterId) {
      std::vector<Property> plots;
      for (const auto &property : propertiesOwnedBy(characterId)) {
        if (definitionTypes(content_db, {property.definition_id}).at(property.definition_id) == plotType) {
          plots.push_back(property);
        }
      }
      return trophyBenefitsOn(database, content_db, plots);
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

    void sendTierItem(Client *client, int slot, uint32 benefitId, uint32 tier, uint32 itemId) {
      const std::unique_ptr<EQ::ItemInstance> item(database.CreateItem(itemId));
      if (!item) {
        LogError("Housing: trophy benefit [{}] tier [{}] names item [{}], which does not exist", benefitId, tier, itemId);
        return;
      }
      client->SendItemPacket(static_cast<int16>(slot), item.get(), ItemPacketTributeItem);
    }

    GuildView &guildView(uint32 guildId) {
      auto found = guildViews.find(guildId);
      if (found != guildViews.end()) {
        return found->second;
      }
      GuildView &view = guildViews[guildId];
      view.trophies = readGuildTrophies(database, guildId);
      view.timer.Disable();
      return view;
    }

    // The guild benefits a member has: opted in, the guild's trophies active, and the tier within the member's level.
    std::vector<std::pair<size_t, uint32>> guildTierItems(Client *client) {
      std::vector<std::pair<size_t, uint32>> items;
      const TrophyState *state = stateOf(client);
      if (!state || !state->guildOptedIn || !client->IsInAGuild()) {
        return items;
      }
      const GuildTrophies &trophies = guildView(client->GuildID()).trophies;
      if (!trophies.active) {
        return items;
      }
      for (size_t index = 0; index < guildTrophySlots; index++) {
        const TributeLevel_Struct *tier = trophies.benefitIds[index] ? definedTier(trophies.benefitIds[index], trophies.tiers[index], true) : nullptr;
        if (tier && client->GetLevel() >= tier->level) {
          items.emplace_back(index, tier->tribute_item_id);
        }
      }
      return items;
    }

    // 0x7dd2 empties the client's four guild trophy slots of their items, as 0x7697 does the character's.
    void sendGuildTrophies(Client *client) {
      const bool inGuild = client->IsInAGuild();
      GuildTrophies trophies;
      uint32 favor = 0;
      if (inGuild) {
        trophies = guildView(client->GuildID()).trophies;
        const auto *guild = guild_mgr.GetGuildByGuildID(client->GuildID());
        favor = guild ? guild->tribute.favor : 0;
      }
      WireWriter slots;
      slots.u32(inGuild ? client->GuildID() : 0).u32(favor).u32(inGuild ? guildTrophyTime(client->GuildID()) : 0).u32(trophies.active ? 1 : 0).u32(0);
      for (uint32 benefitId : trophies.benefitIds) {
        slots.u32(benefitId ? benefitId : TRIBUTE_NONE);
      }
      for (uint32 tier : trophies.tiers) {
        slots.u32(tier);
      }
      sendMessage(client, OP_TrophyGuildSlots, slots);
      for (const auto &[index, itemId] : guildTierItems(client)) {
        sendTierItem(client, EQ::invslot::GUILD_TROPHY_TRIBUTE_BEGIN + static_cast<int>(index), trophies.benefitIds[index], trophies.tiers[index], itemId);
      }
      std::set<uint32> available;
      if (inGuild) {
        for (uint32 benefitId : trophyBenefitsOn(database, content_db, guildPlotsOf(database, content_db, client->GuildID()))) {
          if (definedTier(benefitId, 0, true)) {
            available.insert(benefitId);
          }
        }
      }
      WireWriter list;
      list.u32(0).u32(static_cast<uint32>(available.size()));
      for (uint32 benefitId : available) {
        list.u32(benefitId);
      }
      sendMessage(client, OP_TrophyGuildAvailable, list);
    }

    template <typename Payload> std::string payloadBytes(const Payload &payload) {
      return std::string(reinterpret_cast<const char *>(&payload), sizeof(payload));
    }

    GuildTrophyRequestPayload guildRequest(Client *client, GuildTrophyAction action) {
      GuildTrophyRequestPayload request{};
      request.guildId = client->GuildID();
      request.characterId = client->CharacterID();
      request.action = static_cast<uint32>(action);
      strn0cpy(request.characterName, client->GetCleanName(), sizeof(request.characterName));
      return request;
    }

    void askWorld(const GuildTrophyRequestPayload &request) {
      sendEvent(EventType::guildTrophyRequest, EventTarget::guild, request.guildId, 0, payloadBytes(request));
    }

    void sendEditLock(Client *client, bool held) {
      sendMessage(client, OP_TrophyGuildEditLock, WireWriter().u8(held ? 1 : 0));
    }

    bool mayEditGuildTrophies(Client *client) {
      if (!client->IsInAGuild()) {
        return false;
      }
      return client->GetGM() || guild_mgr.CheckPermission(client->GuildID(), client->GuildRank(), GUILD_ACTION_TROPHY_TRIBUTE_CHANGE_ACTIVE_BENEFIT);
    }
  }

  void loadTrophies(Client *client) {
    states.erase(client);
    if (!RuleB(Housing, EnableTrophyTribute)) {
      return;
    }
    TrophyState &state = states[client];
    for (auto row : query(database, fmt::format("SELECT trophy_tribute_enable FROM guild_members WHERE char_id = {}", client->CharacterID()))) {
      state.guildOptedIn = Strings::ToUnsignedInt(row[0]) != 0;
    }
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
    // Every save of every character comes through here, outside any request: a database out of reach must not take the zone with it.
    const auto saved = database.QueryDatabase(fmt::format("UPDATE character_data SET trophy_tribute_active = {}, trophy_tribute_time_remaining = {} WHERE id = {}",
      state->active ? 1 : 0, state->active ? state->timer.GetRemainingTime() : 0, client->CharacterID()));
    if (!saved.Success()) {
      LogError("Character [{}]'s trophy time was not saved: {}", client->CharacterID(), saved.ErrorMessage());
    }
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
      sendTierItem(client, EQ::invslot::TROPHY_TRIBUTE_BEGIN + static_cast<int>(index), slot.benefitId, slot.tier, tierOf(slot.benefitId, slot.tier)->tribute_item_id);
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
      for (const auto &[index, itemId] : guildTierItems(client)) {
        items.push_back(itemId);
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
    const TrophyState *state = stateOf(client);
    if (state && state->editsGuildTrophies && client->IsInAGuild()) {
      askWorld(guildRequest(client, GuildTrophyAction::unlock));
    }
    states.erase(client);
  }

  void showTrophies(Client *client) {
    if (!stateOf(client)) {
      return;
    }
    sendTrophies(client);
    sendGuildTrophies(client);
    if (client->IsInAGuild()) {
      askWorld(guildRequest(client, GuildTrophyAction::state));
    }
  }

  uint32 guildTrophyTime(uint32 guildId) {
    auto found = guildViews.find(guildId);
    return found != guildViews.end() && found->second.trophies.active && found->second.timer.Enabled() ? found->second.timer.GetRemainingTime() : 0;
  }

  bool guildTrophiesOptedIn(Client *client) {
    const TrophyState *state = stateOf(client);
    return state && state->guildOptedIn;
  }

  // A new membership starts opted out, as guild_members' row does.
  void onGuildChanged(Client *client) {
    TrophyState *state = stateOf(client);
    if (!state) {
      return;
    }
    // The old guild's edit lock would hold its other officers off until this character logs out.
    if (state->editsGuildTrophies) {
      GuildTrophyRequestPayload release = guildRequest(client, GuildTrophyAction::unlock);
      release.guildId = state->editedGuildId;
      askWorld(release);
      state->editsGuildTrophies = false;
    }
    state->guildOptedIn = false;
    sendGuildTrophies(client);
    client->CalcBonuses();
  }

  void handleGuildTrophyLock(Client *client, WireReader &reader) {
    const bool wanted = reader.u8() != 0;
    if (reader.failed() || !stateOf(client)) {
      return;
    }
    if (!wanted) {
      if (client->IsInAGuild()) {
        askWorld(guildRequest(client, GuildTrophyAction::unlock));
      }
      return;
    }
    if (!mayEditGuildTrophies(client)) {
      client->MessageString(Chat::Red, noTrophyAccess);
      sendEditLock(client, false);
      return;
    }
    if (!(client->GetPP().expansions & veilOfAlaris)) {
      client->MessageString(Chat::Red, mayNotModifyGuildTrophies);
      sendEditLock(client, false);
      return;
    }
    askWorld(guildRequest(client, GuildTrophyAction::lock));
  }

  // 0x7c1d and 0x7a41 carry the edited set at the same offsets; every other byte is the client's stack.
  void handleGuildTrophySave(Client *client, WireReader &reader) {
    GuildTrophyRequestPayload request = guildRequest(client, GuildTrophyAction::save);
    reader.skip(0x14);
    for (uint32 &benefitId : request.benefitIds) {
      const uint32 sent = reader.u32();
      benefitId = sent == TRIBUTE_NONE ? 0 : sent;
    }
    for (uint32 &tier : request.tiers) {
      tier = reader.u32();
    }
    if (reader.failed() || !stateOf(client)) {
      LogHousing("[{}]'s guild trophy save is malformed", client->GetCleanName());
      return;
    }
    if (!mayEditGuildTrophies(client)) {
      client->MessageString(Chat::Red, noTrophyAccess);
      sendGuildTrophies(client);
      return;
    }
    askWorld(request);
  }

  // Live takes a member's own choice anywhere, though RoF2 enables the checkbox only in a hall zone or under the guild's plot
  // (TRO-7), and of the ways to opt out another member only the leader's works, with a line for the member alone (TRO-2).
  void handleGuildTrophyOptIn(Client *client, WireReader &reader) {
    reader.skip(4);
    const bool optedIn = reader.u32() != 0;
    const std::string name = reader.fixedString(64);
    if (reader.failed() || !stateOf(client) || !client->IsInAGuild()) {
      return;
    }
    const bool own = strcasecmp(name.c_str(), client->GetCleanName()) == 0;
    if (!own && (optedIn || client->GuildRank() != GUILD_LEADER)) {
      LogHousing("[{}] may not change [{}]'s guild trophy choice", client->GetCleanName(), name);
      return;
    }
    CharGuildInfo member;
    if (!guild_mgr.GetCharInfo(name.c_str(), member) || member.guild_id != client->GuildID()) {
      LogHousing("[{}] is no member of [{}]'s guild", name, client->GetCleanName());
      return;
    }
    queryOneRow(database, fmt::format("UPDATE guild_members SET trophy_tribute_enable = {} WHERE char_id = {} AND guild_id = {}", optedIn ? 1 : 0, member.char_id, client->GuildID()));
    GuildTrophyOptInPayload choice{};
    choice.guildId = client->GuildID();
    choice.characterId = member.char_id;
    choice.optedIn = optedIn ? 1 : 0;
    choice.byCharacterId = client->CharacterID();
    strn0cpy(choice.byName, client->GetCleanName(), sizeof(choice.byName));
    sendEvent(EventType::guildTrophyOptIn, EventTarget::guild, choice.guildId, 0, payloadBytes(choice));
  }

  void onGuildTrophiesChanged(const GuildTrophiesChangedPayload &changed) {
    GuildView &view = guildViews[changed.guildId];
    view.trophies = GuildTrophies();
    view.trophies.active = changed.active != 0;
    for (size_t index = 0; index < guildTrophySlots; index++) {
      view.trophies.benefitIds[index] = changed.benefitIds[index];
      view.trophies.tiers[index] = changed.tiers[index];
    }
    if (view.trophies.active) {
      view.timer.Start(changed.timeRemaining);
    }
    else {
      view.timer.Disable();
    }
    if (auto *guild = guild_mgr.GetGuildByGuildID(changed.guildId)) {
      guild->tribute.favor = changed.favor;
    }
    for (auto &[client, state] : states) {
      if (client->GuildID() == changed.guildId && (!changed.forCharacterId || client->CharacterID() == changed.forCharacterId)) {
        sendGuildTrophies(client);
        client->CalcBonuses();
      }
    }
  }

  void onGuildTrophyLock(const GuildTrophyLockPayload &lock) {
    Client *client = entity_list.GetClientByCharID(lock.characterId);
    TrophyState *state = client ? stateOf(client) : nullptr;
    if (!state) {
      return;
    }
    state->editsGuildTrophies = static_cast<GuildTrophyLockAnswer>(lock.answer) == GuildTrophyLockAnswer::granted;
    state->editedGuildId = lock.guildId;
    switch (static_cast<GuildTrophyLockAnswer>(lock.answer)) {
      case GuildTrophyLockAnswer::granted:
        sendEditLock(client, true);
        break;
      case GuildTrophyLockAnswer::released:
        sendEditLock(client, false);
        break;
      case GuildTrophyLockAnswer::heldByOther:
        client->MessageString(Chat::Red, alreadyLocked, lock.editorName);
        sendEditLock(client, false);
        break;
      case GuildTrophyLockAnswer::saveRefused:
        client->MessageString(Chat::Red, cannotActivateLocked, lock.editorName);
        sendEditLock(client, false);
        break;
    }
  }

  void onGuildTrophyOptIn(const GuildTrophyOptInPayload &choice) {
    CharGuildInfo member;
    if (!guild_mgr.GetCharInfo(choice.characterId, member) || member.guild_id != choice.guildId) {
      return;
    }
    EQApplicationPacket packet(OP_GuildOptInOut, sizeof(GuildTributeOptInOutReply_Struct));
    auto *reply = reinterpret_cast<GuildTributeOptInOutReply_Struct *>(packet.pBuffer);
    reply->guild_id = choice.guildId;
    strn0cpy(reply->player_name, member.char_name.c_str(), sizeof(reply->player_name));
    reply->tribute_toggle = member.tribute_enable ? 1 : 0;
    reply->tribute_trophy_toggle = choice.optedIn;
    reply->no_donations = member.total_tribute;
    reply->time = member.last_tribute;
    reply->command = optInCommand;
    entity_list.QueueClientsGuild(&packet, choice.guildId);
    Client *client = entity_list.GetClientByCharID(choice.characterId);
    TrophyState *state = client ? stateOf(client) : nullptr;
    if (!state) {
      return;
    }
    state->guildOptedIn = choice.optedIn != 0;
    if (choice.byCharacterId != choice.characterId) {
      client->MessageString(Chat::Yellow, optedOutBy, choice.byName);
    }
    sendGuildTrophies(client);
    client->CalcBonuses();
  }
}
