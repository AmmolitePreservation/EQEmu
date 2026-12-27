#include "housingGuildTrophies.h"

#include "cliententry.h"
#include "clientlist.h"
#include "wguild_mgr.h"
#include "worlddb.h"
#include "zonelist.h"

#include "../common/eqemu_logsys.h"
#include "../common/features.h"
#include "../common/housingTrophies.h"
#include "../common/itemHousingTail.h"
#include "../common/rulesys.h"
#include "../common/servertalk.h"
#include "../common/strings.h"
#include "../common/timer.h"

#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>

extern std::map<uint32, TributeData> tribute_list;

namespace housing {
  namespace {
    constexpr uint32 saveMilliseconds = 60000;

    struct GuildState {
      GuildTrophies trophies;
      Timer timer;
      uint32 editorId = 0;
      std::string editorName;
    };

    std::map<uint32, GuildState> guilds;
    Timer passTimer(1000);
    Timer saveTimer(saveMilliseconds);

    GuildState &stateOf(uint32 guildId) {
      auto found = guilds.find(guildId);
      if (found != guilds.end()) {
        return found->second;
      }
      GuildState &state = guilds[guildId];
      state.trophies = readGuildTrophies(database, guildId);
      if (state.trophies.active) {
        const uint32 remaining = state.trophies.timeRemaining;
        state.timer.Start(remaining && remaining <= Tribute_duration ? remaining : static_cast<uint32>(Tribute_duration));
      }
      return state;
    }

    const TributeLevel_Struct *tierOf(uint32 benefitId, uint32 tier) {
      auto found = tribute_list.find(benefitId);
      if (found == tribute_list.end() || !found->second.is_guild || !EQ::isTrophyBenefit(benefitId) || tier >= found->second.tier_count) {
        return nullptr;
      }
      return &found->second.tiers[tier];
    }

    template <typename Payload> void sendToZones(EventType type, uint32 guildId, const Payload &payload) {
      auto pack = std::make_unique<ServerPacket>(ServerOP_Housing, static_cast<uint32>(sizeof(ServerHousingEvent_Struct) + sizeof(payload)));
      auto *event = reinterpret_cast<ServerHousingEvent_Struct *>(pack->pBuffer);
      event->event_type = static_cast<uint32>(type);
      event->target_kind = static_cast<uint32>(EventTarget::guild);
      event->target_id = guildId;
      event->payload_size = static_cast<uint32>(sizeof(payload));
      memcpy(event->payload, &payload, sizeof(payload));
      ZSList::Instance()->SendPacketToBootedZones(pack.get());
    }

    void announce(uint32 guildId, const GuildState &state, uint32 forCharacterId = 0) {
      const auto *guild = guild_mgr.GetGuildByGuildID(guildId);
      GuildTrophiesChangedPayload payload{};
      payload.guildId = guildId;
      payload.forCharacterId = forCharacterId;
      payload.favor = guild ? guild->tribute.favor : 0;
      payload.active = state.trophies.active ? 1 : 0;
      payload.timeRemaining = guildTrophyTime(guildId);
      for (size_t index = 0; index < guildTrophySlots; index++) {
        payload.benefitIds[index] = state.trophies.benefitIds[index];
        payload.tiers[index] = state.trophies.tiers[index];
      }
      sendToZones(EventType::guildTrophiesChanged, guildId, payload);
    }

    void store(uint32 guildId, GuildState &state) {
      state.trophies.timeRemaining = state.trophies.active ? state.timer.GetRemainingTime() : 0;
      writeGuildTrophies(database, guildId, state.trophies);
    }

    // The clock runs while any slot holds a benefit.
    void applySlots(uint32 guildId, GuildState &state) {
      const bool holds = state.trophies.holdsAny();
      if (holds && !state.trophies.active) {
        state.timer.Start(Tribute_duration);
      }
      if (!holds) {
        state.timer.Disable();
      }
      state.trophies.active = holds;
      store(guildId, state);
      announce(guildId, state);
    }

    // As an ordinary guild tribute: each opted-in member in the world costs the guild each tier the member's level meets.
    uint32 costOf(uint32 guildId, const GuildTrophies &trophies) {
      uint32 cost = 0;
      for (auto row : query(database, fmt::format("SELECT char_id FROM guild_members WHERE guild_id = {} AND trophy_tribute_enable = 1", guildId))) {
        auto *member = ClientList::Instance()->FindCLEByCharacterID(Strings::ToUnsignedInt(row[0]));
        if (!member || member->Online() < CLE_Status::Zoning) {
          continue;
        }
        for (size_t index = 0; index < guildTrophySlots; index++) {
          const TributeLevel_Struct *tier = trophies.benefitIds[index] ? tierOf(trophies.benefitIds[index], trophies.tiers[index]) : nullptr;
          if (tier && member->level() >= tier->level) {
            cost += tier->cost;
          }
        }
      }
      return cost;
    }

    void charge(uint32 guildId, GuildState &state) {
      auto *guild = guild_mgr.GetGuildByGuildID(guildId);
      if (!guild) {
        state.timer.Disable();
        state.trophies = GuildTrophies();
        return;
      }
      const uint32 cost = costOf(guildId, state.trophies);
      if (cost > guild->tribute.favor) {
        LogHousing("Guild [{}] has [{}] favor for trophy benefits costing [{}]; they end", guildId, guild->tribute.favor, cost);
        state.trophies.benefitIds.fill(0);
        state.trophies.tiers.fill(0);
        applySlots(guildId, state);
        return;
      }
      state.timer.Start(Tribute_duration);
      if (cost) {
        guild->tribute.favor -= cost;
        guild_mgr.UpdateDbGuildFavor(guildId, guild->tribute.favor);
        LogHousing("Guild [{}] pays [{}] favor for its trophy benefits and has [{}]", guildId, cost, guild->tribute.favor);
      }
      store(guildId, state);
      announce(guildId, state);
    }

    bool dropUnavailable(uint32 guildId, GuildState &state) {
      if (!state.trophies.holdsAny()) {
        return false;
      }
      const auto available = trophyBenefitsOn(database, content_db, guildPlotsOf(database, content_db, guildId));
      bool dropped = false;
      for (size_t index = 0; index < guildTrophySlots; index++) {
        if (state.trophies.benefitIds[index] && !available.count(state.trophies.benefitIds[index])) {
          LogHousing("Guild [{}]'s trophy benefit [{}] ends: its trophy stands on none of its plots", guildId, state.trophies.benefitIds[index]);
          state.trophies.benefitIds[index] = 0;
          state.trophies.tiers[index] = 0;
          dropped = true;
        }
      }
      return dropped;
    }

    bool editorIsHere(const GuildState &state) {
      auto *editor = state.editorId ? ClientList::Instance()->FindCLEByCharacterID(state.editorId) : nullptr;
      return editor && editor->Online() >= CLE_Status::Zoning;
    }

    void answerLock(const GuildTrophyRequestPayload &request, const GuildState &state, GuildTrophyLockAnswer answer) {
      GuildTrophyLockPayload payload{};
      payload.guildId = request.guildId;
      payload.characterId = request.characterId;
      payload.answer = static_cast<uint32>(answer);
      strn0cpy(payload.editorName, state.editorName.c_str(), sizeof(payload.editorName));
      sendToZones(EventType::guildTrophyLock, request.guildId, payload);
    }

    void save(const GuildTrophyRequestPayload &request, GuildState &state) {
      const auto available = trophyBenefitsOn(database, content_db, guildPlotsOf(database, content_db, request.guildId));
      GuildTrophies wanted = state.trophies;
      std::set<uint32> taken;
      for (size_t index = 0; index < guildTrophySlots; index++) {
        const uint32 benefitId = request.benefitIds[index];
        const bool held = benefitId && available.count(benefitId) && tierOf(benefitId, request.tiers[index]) && taken.insert(benefitId).second;
        if (benefitId && !held) {
          LogHousing("Guild [{}] may not have trophy benefit [{}] tier [{}]", request.guildId, benefitId, request.tiers[index]);
        }
        wanted.benefitIds[index] = held ? benefitId : 0;
        wanted.tiers[index] = held ? request.tiers[index] : 0;
      }
      state.trophies = wanted;
      applySlots(request.guildId, state);
      LogHousing("[{}] saved guild [{}]'s trophy benefits: [{}]", request.characterName, request.guildId, Strings::Join(std::vector<uint32>(wanted.benefitIds.begin(), wanted.benefitIds.end()), ", "));
    }
  }

  void startGuildTrophies() {
    if (!RuleB(Housing, EnableTrophyTribute)) {
      return;
    }
    for (auto row : query(database, "SELECT guild_id FROM guild_tributes WHERE trophy_enabled = 1")) {
      const uint32 guildId = Strings::ToUnsignedInt(row[0]);
      GuildState &state = stateOf(guildId);
      if (dropUnavailable(guildId, state)) {
        applySlots(guildId, state);
      }
    }
  }

  void processGuildTrophies() {
    if (!passTimer.Check()) {
      return;
    }
    const bool saves = saveTimer.Check();
    for (auto &[guildId, state] : guilds) {
      if (!state.trophies.active) {
        continue;
      }
      try {
        if (state.timer.Check()) {
          charge(guildId, state);
        }
        else if (saves) {
          store(guildId, state);
        }
      }
      catch (const std::exception &error) {
        LogError("Housing: guild [{}]'s trophies were not charged or saved: {}", guildId, error.what());
      }
    }
  }

  void onGuildTrophyRequest(const GuildTrophyRequestPayload &request) {
    if (!RuleB(Housing, EnableTrophyTribute) || !guild_mgr.GetGuildByGuildID(request.guildId)) {
      return;
    }
    GuildState &state = stateOf(request.guildId);
    if (state.editorId && !editorIsHere(state)) {
      state.editorId = 0;
      state.editorName.clear();
    }
    switch (static_cast<GuildTrophyAction>(request.action)) {
      case GuildTrophyAction::state:
        announce(request.guildId, state, request.characterId);
        break;
      case GuildTrophyAction::lock:
        if (state.editorId && state.editorId != request.characterId) {
          answerLock(request, state, GuildTrophyLockAnswer::heldByOther);
          break;
        }
        state.editorId = request.characterId;
        state.editorName = request.characterName;
        answerLock(request, state, GuildTrophyLockAnswer::granted);
        break;
      case GuildTrophyAction::unlock:
        if (state.editorId == request.characterId) {
          state.editorId = 0;
          state.editorName.clear();
          answerLock(request, state, GuildTrophyLockAnswer::released);
        }
        break;
      case GuildTrophyAction::save:
        if (state.editorId == request.characterId) {
          save(request, state);
          break;
        }
        if (state.editorId) {
          answerLock(request, state, GuildTrophyLockAnswer::saveRefused);
        }
        announce(request.guildId, state, request.characterId);
        break;
    }
  }

  void onTrophyItemsChanged(const std::vector<ItemListChangedRecord> &records) {
    const bool trophyMoved = std::any_of(records.begin(), records.end(), [](const ItemListChangedRecord &record) {
      const EQ::ItemHousingTail *tail = EQ::placeableTail(record.itemId);
      // A house or hall that leaves its plot takes the trophies inside with it.
      return tail && (tail->trophyBenefitId >= 0 || tail->realEstateDefinitionId > 0);
    });
    if (!trophyMoved) {
      return;
    }
    for (auto &[guildId, state] : guilds) {
      if (dropUnavailable(guildId, state)) {
        applySlots(guildId, state);
      }
    }
  }

  void onGuildPlotChanged(uint32 guildId) {
    auto found = guilds.find(guildId);
    if (found != guilds.end() && dropUnavailable(guildId, found->second)) {
      applySlots(guildId, found->second);
    }
  }

  uint32 guildTrophyTime(uint32 guildId) {
    auto found = guilds.find(guildId);
    return found != guilds.end() && found->second.trophies.active ? found->second.timer.GetRemainingTime() : 0;
  }
}
