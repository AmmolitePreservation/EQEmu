#include "housingNpcItems.h"

#include "housingAugmentater.h"
#include "housingCatalog.h"
#include "housingInteriors.h"
#include "housingItemTail.h"
#include "housingMessages.h"
#include "housingSession.h"
#include "housingStore.h"
#include "housingWorldObjects.h"

#include "../../common/bodytypes.h"
#include "../../common/eqemu_logsys.h"
#include "../../common/strings.h"
#include "../../common/timer.h"
#include "../client.h"
#include "../common.h"
#include "../entity.h"
#include "../npc.h"
#include "../zone.h"
#include "../zonedb.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <optional>
#include <stdexcept>

extern EntityList entity_list;
extern Zone *zone;

namespace housing {
  namespace {
    constexpr uint32 npcNotFound = 42;
    constexpr uint8 noBodyType = 0;
    constexpr size_t bindingGuidLength = 0x14;

    // Live's pets walk to points anywhere on their plot, or anywhere in their house, with this wait at each (2026-12-22: 18 points in a
    // yard, 29 in a house), and a running one waits far less (13 points in a house).
    constexpr uint32 roamPauseMilliseconds = 24500;
    constexpr uint32 runPauseMilliseconds = 2500;
    // Live answers an action from further off with 5231 (26 units taken, 33 refused).
    constexpr float actionReach = 30.0f;
    constexpr uint32 tooFarFromItem = 5231;
    // Squared: a pet told to follow inside a house stops 13 to 14 units off.
    constexpr uint32 followDistanceSquared = 200;
    // How far off a pet's line is read; how far it carries on Live is unread.
    constexpr float lineDistance = 200.0f;
    // Live throws the kicker to this one point by the neighborhood's entrance, from wherever the gnome stands (six kicks, 2026-12-22).
    const glm::vec3 kickLanding{2030.4f, -2965.2f, 3.2f};
    constexpr float kickSpeed = 25.0f;
    constexpr std::array<const char *, 3> kickLines{
      "You charge the despicable little Gnome and attempt to side sweep it with your shin. Just as your leg makes contact with his forehead you are thrown backwards through the sky!",
      "The miserable little creature laughs at you as he kicks your shin with the force and fury of a thousand and one Gnomes!",
      "As you lean back and prepare to kick the Gnome straight in the mouth, you find yourself suddenly flying through the air! The Punter has become the Puntee!"
    };

    struct Roam {
      std::optional<RegionBox> yard;
      bool running;
      uint32 nextMoveAt;
    };

    struct Spawned {
      PlacedItem row;
      uint16 npcId = 0;
      uint16 mountId = 0;
      int64 respawnAt = 0;
      int64 mountRespawnAt = 0;
      std::optional<Roam> roam;
      // What it returns to when a run, a chase or a pose is over: walking around or staying put.
      PetBehavior ground = PetBehavior::stay;
      PetBehavior behavior = PetBehavior::stay;
      int64 endsAt = 0;
    };

    std::map<uint32, Spawned> spawned;
    bool spawnedAtBoot = false;
    Timer respawnTimer(1000);

    NPC *liveSpawn(uint16 entityId, uint32 recordId, bool mount) {
      if (!entityId) {
        return nullptr;
      }
      NPC *npc = entity_list.GetNPCByID(entityId);
      if (!npc || npc->GetDepop() || !npc->IsHousingSpawn() || npc->GetHP() <= 0) {
        return nullptr;
      }
      if (!mount && npc->GetHousingRecordID() != recordId) {
        return nullptr;
      }
      return npc;
    }

    const NPCType *npcType(uint32 npcTypeId) {
      const NPCType *type = content_db.LoadNPCTypesData(npcTypeId);
      if (!type) {
        throw std::runtime_error(fmt::format("NPC type [{}] does not exist", npcTypeId));
      }
      return type;
    }

    NPC *spawnAt(const PlacedItem &row, uint32 npcTypeId) {
      auto npc = new NPC(npcType(npcTypeId), nullptr, glm::vec4(row.x, row.y, row.z, row.heading), GravityBehavior::Water);
      return npc;
    }

    // A dummy takes the first of Live's names no other dummy in the zone has, whatever its expansion (60 dummies captured in 13
    // halls and houses). Past the last name read, the list starts again.
    std::string dummyName() {
      static const std::vector<std::string> names{"Azia", "Beza", "Caza", "Dena", "Ena", "Fana", "Geza", "Heda", "Izah", "Jaka", "Kala", "Lena", "Meda",
        "Neza", "Ozah", "Paza", "Qela", "Rena", "Sana", "Taza", "Uzah"};
      std::map<std::string, size_t> taken;
      for (const auto &[recordId, entry] : spawned) {
        const NpcItem *npcItem = catalog().npcItem(entry.row.item_id);
        NPC *npc = npcItem && npcItem->trainingDummy ? liveSpawn(entry.npcId, recordId, false) : nullptr;
        if (npc) {
          taken[npc->GetCleanName()]++;
        }
      }
      const auto uses = [&](const std::string &name) {
        auto found = taken.find("Combat Dummy " + name);
        return found == taken.end() ? size_t{0} : found->second;
      };
      return "Combat_Dummy_" + *std::min_element(names.begin(), names.end(), [&](const std::string &left, const std::string &right) { return uses(left) < uses(right); });
    }

    // A re-skinned copy spawns from a private copy of its type carrying its look (NPC-19, pets' pattern).
    uint16 spawnRider(const PlacedItem &row, const NpcItem &npcItem) {
      const NPCType *base = npcType(npcItem.npcTypeId);
      auto looked = lookedNpcType(row, *base);
      if (npcItem.trainingDummy) {
        looked = looked ? std::move(looked) : std::make_unique<NPCType>(*base);
        strn0cpy(looked->name, dummyName().c_str(), sizeof(looked->name));
      }
      auto npc = new NPC(looked ? looked.get() : base, nullptr, glm::vec4(row.x, row.y, row.z, row.heading), GravityBehavior::Water);
      if (looked) {
        npc->GiveNPCTypeData(looked.release());
      }
      npc->SetHousingBinding(row.property_id, row.id, ItemGUIDText(row.guid));
      entity_list.AddNPC(npc, true, true);
      return npc->GetID();
    }

    uint16 spawnMount(const PlacedItem &row, const NpcItem &npcItem) {
      NPC *npc = spawnAt(row, npcItem.mountNpcTypeId);
      npc->MarkHousingSpawn();
      entity_list.AddNPC(npc, true, true);
      return npc->GetID();
    }

    // 0x21ea binds the item being placed to a spawn that appeared while it is edited (its respawn).
    void sendBindingToEditors(const PlacedItem &row, uint16 spawnId) {
      forEachSession([&](Client *client, Session &state) {
        if (!state.placement || !state.placement->editing || state.placement->sourceRecordId != row.id) {
          return;
        }
        WireWriter message;
        message.u32(spawnId).fixedString(ItemGUIDText(row.guid), bindingGuidLength).u32(row.property_id).u32(row.id);
        sendMessage(client, OP_RealEstateNpcItemBinding, message);
      });
    }

    uint32 respawnSeconds(uint32 itemId) {
      const EQ::ItemHousingTail *tail = EQ::placeableTail(itemId);
      if (!tail) {
        throw std::runtime_error(fmt::format("NPC item [{}] has no housing tail", itemId));
      }
      return tail->npcRespawnInterval;
    }

    // EQEmu walks a standing NPC back to the guard point it spawned with; a pet given an action keeps the place it takes it to.
    void endMovement(NPC *npc, Spawned &entry) {
      entry.roam.reset();
      npc->SetFollowID(0);
      npc->SaveGuardSpot(true);
      npc->StopNavigation();
    }

    void pose(NPC *npc, Spawned &entry, EmuAppearance appearance) {
      endMovement(npc, entry);
      npc->SetAppearance(appearance);
    }

    // A pet's line as Live prints it: %1 is its name, the first letter a capital.
    std::string petLine(NPC *npc, const std::string &line) {
      std::string name = npc->GetCleanName();
      name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
      return Strings::Replace(line, "%1", name);
    }

    // The plot the item stands on; none inside a house or a hall.
    std::optional<RegionBox> yardOf(const PlacedItem &row) {
      const auto holders = propertiesById({row.property_id});
      if (holders.size() != 1) {
        throw std::runtime_error(fmt::format("record [{}] stands in property [{}], which does not exist", row.id, row.property_id));
      }
      return catalog().regionBoxOf(holders.front().definition_id);
    }

    void startRoaming(NPC *npc, Spawned &entry, bool running) {
      endMovement(npc, entry);
      npc->SetAppearance(eaStanding);
      entry.roam = Roam{yardOf(entry.row), running, Timer::GetCurrentTime()};
    }

    void stepRoam(NPC *npc, Roam &roam) {
      const uint32 now = Timer::GetCurrentTime();
      const uint32 pause = roam.running ? runPauseMilliseconds : roamPauseMilliseconds;
      if (npc->IsMoving()) {
        roam.nextMoveAt = now + pause;
        return;
      }
      if (now < roam.nextMoveAt) {
        return;
      }
      glm::vec3 goal{0.0f};
      if (roam.yard) {
        const auto [x, y] = regionPoint(*roam.yard, zone->random.Real(-0.5, 0.5), zone->random.Real(-0.5, 0.5));
        goal = {x, y, npc->GetZ()};
      }
      else {
        goal = zone->pathing->GetRandomLocation(glm::vec3(npc->GetX(), npc->GetY(), npc->GetZ()));
        if (goal == glm::vec3(0.0f)) {
          LogError("Housing: [{}] stands off the zone's navigation mesh, or the zone has none; it cannot walk around", npc->GetCleanName());
        }
      }
      if (goal != glm::vec3(0.0f)) {
        roam.running ? npc->RunTo(goal.x, goal.y, goal.z) : npc->WalkTo(goal.x, goal.y, goal.z);
      }
      roam.nextMoveAt = now + pause;
    }

    void behave(NPC *npc, Spawned &entry, const NpcItem &npcItem, PetBehavior behavior) {
      switch (behavior) {
        case PetBehavior::stay:
          endMovement(npc, entry);
          entry.ground = behavior;
          break;
        case PetBehavior::walkAround:
          startRoaming(npc, entry, false);
          entry.ground = behavior;
          break;
        case PetBehavior::runAround:
          startRoaming(npc, entry, true);
          break;
        case PetBehavior::playDead:
        case PetBehavior::nap:
          pose(npc, entry, eaDead);
          break;
        case PetBehavior::sitDown:
          pose(npc, entry, eaSitting);
          break;
        default:
          break;
      }
      entry.behavior = behavior;
      const auto end = npcItem.behaviorEnds.find(behavior);
      entry.endsAt = end == npcItem.behaviorEnds.end() ? 0 : currentTime() + end->second.seconds;
    }

    // It tires of what it was told: it says so, naps after a run, and goes back to walking around or staying put.
    void endBehavior(NPC *npc, Spawned &entry, const NpcItem &npcItem) {
      const PetBehavior ended = entry.behavior;
      entity_list.MessageClose(npc, false, lineDistance, Chat::White, "%s", petLine(npc, npcItem.behaviorEnds.at(ended).line).c_str());
      if (ended == PetBehavior::runAround && npcItem.behaviorEnds.count(PetBehavior::nap)) {
        behave(npc, entry, npcItem, PetBehavior::nap);
        return;
      }
      endMovement(npc, entry);
      npc->SetAppearance(eaStanding);
      behave(npc, entry, npcItem, ended == PetBehavior::stay ? PetBehavior::walkAround : entry.ground);
    }

    bool walksAround(const NpcItem &npcItem) {
      return std::any_of(npcItem.actions.begin(), npcItem.actions.end(), [](const NpcItemAction &entry) { return entry.behavior == PetBehavior::walkAround; });
    }

    void kick(Client *client) {
      client->Message(Chat::Yellow, kickLines[zone->random.Int(0, static_cast<int>(kickLines.size()) - 1)]);
      client->Fling(kickSpeed, kickLanding.x, kickLanding.y, kickLanding.z, true, true, false);
    }

    // The lines are Live's (2026-12-21, a Pre-Planes of Power dummy); none has a string id.
    void dummyLine(Client *client, const std::string &line) {
      client->Message(Chat::White, line.c_str());
    }

    std::string bodyTypeLine(NPC *npc) {
      const std::string name = npc->GetCleanName();
      switch (npc->GetBodyType()) {
        case BodyType::Animal:
          return name + " has the bodytype of an animal.";
        case BodyType::Construct:
          return name + " has the bodytype of a construct.";
        case BodyType::Humanoid:
          return name + " has the bodytype of a humanoid.";
        case BodyType::Plant:
          return name + " has the bodytype of a plant.";
        case BodyType::Undead:
          return name + " has the bodytype of an undead creature.";
        default:
          return name + " has no bodytype.";
      }
    }

    void changeBodyType(Client *client, NPC *npc, uint8 bodyType) {
      npc->SetBodyType(bodyType, false);
      if (bodyType) {
        dummyLine(client, bodyTypeLine(npc));
      }
    }

    int64 armorClassOf(NPC *npc) {
      return static_cast<int64>(npc->GetNPCStat("ac"));
    }

    void setArmorClass(NPC *npc, int64 armorClass) {
      npc->ModifyNPCStat("ac", std::to_string(armorClass));
    }

    // A step is a percentage of the armor class of the dummy's own level.
    void stepArmorClass(Client *client, NPC *npc, const TrainingDummy &dummy, int percent) {
      setArmorClass(npc, armorClassOf(npc) + dummy.armorClassAt(npc->GetLevel()) * percent / 100);
      dummyLine(client, fmt::format("{} has had its armor class changed to {}.", npc->GetCleanName(), armorClassOf(npc)));
    }

    void resetArmorClass(Client *client, NPC *npc, const TrainingDummy &dummy) {
      setArmorClass(npc, dummy.armorClassAt(npc->GetLevel()));
      dummyLine(client, fmt::format("{} has had its armor class reset to {}.", npc->GetCleanName(), armorClassOf(npc)));
    }

    // Live refuses a step up from level 200 and takes one from below it past 200; a step down to 0 lands on the base level, and one
    // below 0 is told as that number, which no NPC can hold: the dummy goes to its base level.
    void changeLevel(Client *client, NPC *npc, const NPCType &type, const TrainingDummy &dummy, int step) {
      constexpr int highestLevel = 200;
      if (step > 0 && npc->GetLevel() >= highestLevel) {
        dummyLine(client, fmt::format("{} cannot go above level {}.", npc->GetCleanName(), highestLevel));
        return;
      }
      const int stepped = npc->GetLevel() + step;
      const int level = step && stepped > 0 ? stepped : type.level;
      npc->SetLevel(static_cast<uint8>(level));
      setArmorClass(npc, dummy.armorClassAt(static_cast<uint8>(level)));
      npc->SetBodyType(noBodyType, false);
      dummyLine(client, fmt::format("{} has had its level {} to {}. Its armor class has reset to {} and it has been reset to have no bodytype.",
        npc->GetCleanName(), step > 0 ? "increased" : step < 0 ? "decreased" : "reset", step && stepped < 0 ? stepped : level, armorClassOf(npc)));
    }

    void setHitPoints(Client *client, NPC *npc, int64 hitPoints, bool reset) {
      npc->ModifyNPCStat("max_hp", std::to_string(hitPoints));
      npc->SetHP(npc->GetMaxHP());
      dummyLine(client, reset ? fmt::format("{} has had its HP reset to {}.", npc->GetCleanName(), hitPoints)
        : fmt::format("{} has had its health increased to {}.", npc->GetCleanName(), hitPoints));
    }

    void reportStatistics(Client *client, NPC *npc) {
      dummyLine(client, fmt::format("{} {} is currently level {}, has {} AC, and max HP of {}.", bodyTypeLine(npc), npc->GetCleanName(), npc->GetLevel(),
        armorClassOf(npc), npc->GetMaxHP()));
    }

    // Live's dummy actions by their b codes: body type, armor class, level and hit points, and a report.
    bool isTrainingDummyAction(uint32 action) {
      return (action >= 31447 && action <= 31461) || (action >= 44113 && action <= 44120);
    }

    void trainingDummyAction(Client *client, NPC *npc, const NPCType &type, const TrainingDummy &dummy, uint32 action) {
      switch (action) {
        case 31447: changeBodyType(client, npc, noBodyType); break;
        case 31448: changeBodyType(client, npc, BodyType::Animal); break;
        case 31449: changeBodyType(client, npc, BodyType::Construct); break;
        case 31450: changeBodyType(client, npc, BodyType::Humanoid); break;
        case 31451: changeBodyType(client, npc, BodyType::Plant); break;
        case 31452: changeBodyType(client, npc, BodyType::Undead); break;
        case 31453: resetArmorClass(client, npc, dummy); break;
        case 31454: stepArmorClass(client, npc, dummy, -10); break;
        case 31455: stepArmorClass(client, npc, dummy, -5); break;
        case 31456: stepArmorClass(client, npc, dummy, 5); break;
        case 31457: stepArmorClass(client, npc, dummy, 10); break;
        case 31458: reportStatistics(client, npc); return;
        case 31459: changeLevel(client, npc, type, dummy, 0); break;
        case 31460: changeLevel(client, npc, type, dummy, -1); break;
        case 31461: changeLevel(client, npc, type, dummy, 1); break;
        case 44113: changeLevel(client, npc, type, dummy, -5); break;
        case 44114: changeLevel(client, npc, type, dummy, 5); break;
        case 44115: changeLevel(client, npc, type, dummy, -10); break;
        case 44116: changeLevel(client, npc, type, dummy, 10); break;
        case 44117: setHitPoints(client, npc, type.max_hp, true); break;
        case 44118: setHitPoints(client, npc, type.max_hp * 10, false); break;
        case 44119: setHitPoints(client, npc, type.max_hp * 100, false); break;
        case 44120: setHitPoints(client, npc, type.max_hp * 1000, false); break;
        default:
          throw std::logic_error(fmt::format("[{}] is not a training dummy action", action));
      }
      LogHousing("[{}] used training dummy action [{}] on [{}]", client->GetCleanName(), action, npc->GetCleanName());
    }

    void spawnNpcItem(const PlacedItem &row) {
      const NpcItem *npcItem = catalog().npcItem(row.item_id);
      if (!npcItem) {
        throw std::runtime_error(fmt::format("NPC item [{}] of record [{}] has no real_estate_npc_items row", row.item_id, row.id));
      }
      despawnNpcItem(row.id);
      Spawned entry;
      entry.row = row;
      if (npcItem->mountNpcTypeId) {
        entry.mountId = spawnMount(row, *npcItem);
      }
      entry.npcId = spawnRider(row, *npcItem);
      spawned[row.id] = entry;
      LogHousing("Spawned NPC item record [{}] (item [{}]) of property [{}] as spawn [{}]", row.id, row.item_id, row.property_id, entry.npcId);
    }
  }

  bool isNpcItemId(uint32 itemId) {
    const EQ::ItemHousingTail *tail = EQ::placeableTail(itemId);
    return tail && isNpcItem(tail->housepetFileName, tail->interactiveObject != 0);
  }

  void despawnNpcItem(uint32 recordId) {
    auto found = spawned.find(recordId);
    if (found == spawned.end()) {
      return;
    }
    const Spawned entry = found->second;
    spawned.erase(found);
    if (NPC *npc = liveSpawn(entry.npcId, recordId, false)) {
      npc->Depop(false);
    }
    if (NPC *mount = liveSpawn(entry.mountId, recordId, true)) {
      mount->Depop(false);
    }
  }

  NPC *npcItemSpawn(uint32 recordId) {
    auto found = spawned.find(recordId);
    return found == spawned.end() ? nullptr : liveSpawn(found->second.npcId, recordId, false);
  }

  void forEachNpcItemSpawn(const std::function<void(const PlacedItem &, NPC *)> &visit) {
    for (const auto &[recordId, entry] : spawned) {
      if (NPC *npc = liveSpawn(entry.npcId, recordId, false)) {
        visit(entry.row, npc);
      }
    }
  }

  void spawnShownNpcItems() {
    for (const auto &row : itemsOf(propertiesShownInZone())) {
      if (!row.placed || !isNpcItemId(row.item_id)) {
        continue;
      }
      try {
        spawnNpcItem(row);
      }
      catch (const std::exception &error) {
        LogError("Housing: NPC item record [{}] (item [{}]) of property [{}] could not spawn: {}", row.id, row.item_id, row.property_id, error.what());
      }
    }
  }

  void resetNpcItems() {
    spawned.clear();
    spawnedAtBoot = false;
  }

  void processNpcItems() {
    if (!spawnedAtBoot) {
      spawnedAtBoot = true;
      spawnShownNpcItems();
    }
    if (!respawnTimer.Check()) {
      return;
    }
    const int64 now = currentTime();
    for (auto current = spawned.begin(); current != spawned.end();) {
      const uint32 recordId = current->first;
      Spawned &entry = current->second;
      const NpcItem *npcItem = catalog().npcItem(entry.row.item_id);
      if (!npcItem) {
        LogError("Housing: NPC item [{}] of record [{}] has no real_estate_npc_items row since the catalog reloaded; it no longer respawns", entry.row.item_id, recordId);
        current = spawned.erase(current);
        continue;
      }
      ++current;
      NPC *npc = liveSpawn(entry.npcId, recordId, false);
      if (entry.npcId && !npc) {
        entry.npcId = 0;
        entry.roam.reset();
        entry.endsAt = 0;
        entry.respawnAt = now + respawnSeconds(entry.row.item_id);
      }
      if (npc && entry.endsAt && now >= entry.endsAt) {
        endBehavior(npc, entry, *npcItem);
      }
      if (npc && entry.roam) {
        stepRoam(npc, *entry.roam);
      }
      if (entry.mountId && !liveSpawn(entry.mountId, recordId, true)) {
        entry.mountId = 0;
        entry.mountRespawnAt = now + respawnSeconds(entry.row.item_id);
      }
      if (!entry.npcId && now >= entry.respawnAt) {
        entry.npcId = spawnRider(entry.row, *npcItem);
        sendBindingToEditors(entry.row, entry.npcId);
        LogHousing("Respawned NPC item record [{}] as spawn [{}]", recordId, entry.npcId);
      }
      if (npcItem->mountNpcTypeId && !entry.mountId && now >= entry.mountRespawnAt) {
        entry.mountId = spawnMount(entry.row, *npcItem);
      }
    }
  }

  // A pet a player sets down, or moves, starts walking around by itself after a pause (Live, 2026-12-22); one a zone spawns as it boots
  // stands where it was placed.
  void spawnPlacedNpcItem(const PlacedItem &row) {
    spawnNpcItem(row);
    Spawned &entry = spawned.at(row.id);
    NPC *npc = liveSpawn(entry.npcId, row.id, false);
    const NpcItem &npcItem = *catalog().npcItem(row.item_id);
    if (npc && walksAround(npcItem)) {
      behave(npc, entry, npcItem, PetBehavior::walkAround);
      entry.roam->nextMoveAt += roamPauseMilliseconds;
    }
  }

  void performNpcItemAction(Client *client, const PlacedItem &row, uint32 action) {
    const NpcItem *npcItem = catalog().npcItem(row.item_id);
    if (!npcItem) {
      throw std::runtime_error(fmt::format("record [{}] holds item [{}], which is not an NPC item", row.id, row.item_id));
    }
    NPC *npc = npcItemSpawn(row.id);
    if (!npc) {
      WireWriter message;
      message.u32(npcNotFound);
      sendMessage(client, OP_RealEstateItemResult, message);
      return;
    }
    if (DistanceSquared(client->GetPosition(), npc->GetPosition()) > actionReach * actionReach) {
      client->MessageString(Chat::Red, tooFarFromItem);
      return;
    }
    if (npcItem->trainingDummy && isTrainingDummyAction(action)) {
      trainingDummyAction(client, npc, *npcType(npcItem->npcTypeId), *npcItem->trainingDummy, action);
      return;
    }
    const auto offered = std::find_if(npcItem->actions.begin(), npcItem->actions.end(), [&](const NpcItemAction &entry) { return entry.action == action; });
    if (offered == npcItem->actions.end()) {
      LogHousing("[{}] asked NPC item record [{}] for action [{}], which its menu does not offer", client->GetCleanName(), row.id, action);
      return;
    }
    Spawned &entry = spawned.at(row.id);
    // Live keeps a pet's action in the zone's memory only (NPC-45): nothing here is saved, and a booted zone spawns the pet as placed.
    switch (offered->behavior) {
      case PetBehavior::stay:
      case PetBehavior::walkAround:
      case PetBehavior::runAround:
      case PetBehavior::playDead:
      case PetBehavior::sitDown:
        behave(npc, entry, *npcItem, offered->behavior);
        break;
      case PetBehavior::followMe:
        if (yardOf(row)) {
          client->Message(Chat::White, "%s", petLine(npc, "%1  is far too busy enjoying the freedom of your yard to follow you around right now.").c_str());
          break;
        }
        endMovement(npc, entry);
        behave(npc, entry, *npcItem, PetBehavior::followMe);
        npc->SetAppearance(eaStanding);
        npc->SetFollowDistance(followDistanceSquared);
        npc->SetFollowCanRun(false);
        npc->SetFollowID(client->GetID());
        break;
      case PetBehavior::sitOrStand:
        pose(npc, entry, npc->GetAppearance() == eaSitting ? eaStanding : eaSitting);
        break;
      case PetBehavior::crouch:
        pose(npc, entry, eaCrouching);
        break;
      case PetBehavior::stand:
        pose(npc, entry, eaStanding);
        break;
      case PetBehavior::kickTheGnome:
        kick(client);
        break;
      case PetBehavior::petTheBear:
        client->Message(Chat::White, "You reach down to pet the tiny bear and suddenly music fills your ears!");
        break;
      case PetBehavior::nothing:
      case PetBehavior::nap:
        break;
    }
    LogHousing("[{}] used pet action [{}] on NPC item record [{}]", client->GetCleanName(), action, row.id);
  }
}
