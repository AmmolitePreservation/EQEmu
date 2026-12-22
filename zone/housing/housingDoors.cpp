#include "housing.h"

#include "housingAccess.h"
#include "housingHandlers.h"
#include "housingInteriors.h"
#include "housingSession.h"

#include "../../common/eqemu_logsys.h"
#include "../../common/housingLedger.h"
#include "../client.h"
#include "../doors.h"
#include "../entity.h"

#include <stdexcept>
#include <string_view>

extern EntityList entity_list;

namespace housing {
  namespace {
    constexpr uint8 neighborhoodListDoor = 159;
    constexpr float neighborhoodListReach = 50.0f;
    constexpr float teleflingerReach = 50.0f;
    constexpr uint8 plotDoor = 160;
    constexpr uint8 frontDoor = 161;

    bool isTeleflinger(Doors *door) {
      return std::string_view(door->GetDoorName()) == "OBJ_PH_TELEFLINGER";
    }

    bool isInterior(const Property &property) {
      const DefinitionType type = typeOf(property);
      return type == DefinitionType::playerHouse || type == DefinitionType::guildHall;
    }

    const Property *hostedPlotOf(const Session &state, uint32 definitionId) {
      const Property *found = nullptr;
      for (uint32 id : state.hostedIds) {
        const Property &property = state.properties.at(id);
        const DefinitionType type = typeOf(property);
        if (property.definition_id != definitionId || (type != DefinitionType::plot && type != DefinitionType::guildPlot)) {
          continue;
        }
        if (found) {
          throw std::runtime_error(fmt::format("plots [{}] and [{}] here are both of definition [{}]", found->id, id, definitionId));
        }
        found = &property;
      }
      return found;
    }

    // An apartment (X4) is a plot with a fixed house: its entrance opens the Purchase window while vacant and enters the house once owned.
    void enterApartment(Client *client, const Property &plot) {
      const bool vacant = typeOf(plot) == DefinitionType::guildPlot ? !activeGuildId(plot) : !plot.owner_character_id;
      if (!vacant) {
        for (const auto &child : propertiesChildOf({plot.id})) {
          if (isInterior(child)) {
            enterProperty(client, child);
            return;
          }
        }
      }
      sendPropertyWindow(client, plot, true);
    }
  }

  bool nearTeleflinger(Client *client) {
    const glm::vec3 position(client->GetX(), client->GetY(), client->GetZ());
    for (const auto &entry : entity_list.GetDoorsList()) {
      if (isTeleflinger(entry.second) && Distance(position, glm::vec3(entry.second->GetPosition())) <= teleflingerReach) {
        return true;
      }
    }
    return false;
  }

  // Live takes the Neighborhood window's Go only near a neighborhood-list door: the Guild Lobby's gate switch or a neighborhood's
  // portal, not the gate back to the lobby (NBH-13).
  bool nearNeighborhoodListDoor(Client *client) {
    const glm::vec3 position(client->GetX(), client->GetY(), client->GetZ());
    for (const auto &entry : entity_list.GetDoorsList()) {
      Doors *door = entry.second;
      if (door->GetOpenType() == neighborhoodListDoor && Distance(position, glm::vec3(door->GetPosition())) <= neighborhoodListReach) {
        return true;
      }
    }
    return false;
  }

  // A click on 159-161 is a plain OP_ClickDoor with the door id alone (DOR-5), so the door's RealEstateDoorID, a column on EQEmu's
  // doors (DOR-19), says what it opens (DOR-3, EXT-27).
  bool handleDoorClick(Client *client, Doors *door) {
    if (isTeleflinger(door)) {
      if (Session *state = session(client)) {
        state->flingArmed = true;
      }
      return false;
    }
    const uint8 openType = door->GetOpenType();
    const uint32 realEstateDoorId = door->GetRealEstateDoorID();
    if (openType != neighborhoodListDoor && openType != plotDoor && openType != frontDoor && !realEstateDoorId) {
      return false;
    }
    Session *state = session(client);
    if (!housingActive() || !state) {
      LogHousing("[{}] clicked housing door [{}] with no housing session here", client->GetCleanName(), door->GetDoorID());
      return true;
    }
    try {
      switch (openType) {
        case neighborhoodListDoor:
          openNeighborhoodList(client);
          break;
        case plotDoor: {
          const Property *plot = hostedPlotOf(*state, realEstateDoorId);
          if (!plot) {
            LogHousing("[{}] clicked border door [{}] of plot definition [{}], which no plot here has", client->GetCleanName(), door->GetDoorID(), realEstateDoorId);
            break;
          }
          sendPropertyWindow(client, *plot, true);
          break;
        }
        default:
          if (openType == frontDoor && !realEstateDoorId) {
            if (hostsInterior()) {
              leaveForExitPoint(client);
            }
            else {
              LogHousing("[{}] clicked front door [{}] outside an interior", client->GetCleanName(), door->GetDoorID());
            }
            break;
          }
          if (const Property *plot = hostedPlotOf(*state, realEstateDoorId)) {
            enterApartment(client, *plot);
          }
          else {
            LogHousing("[{}] clicked entrance [{}] of plot definition [{}], which no plot here has", client->GetCleanName(), door->GetDoorID(), realEstateDoorId);
          }
      }
    }
    catch (const std::exception &error) {
      LogError("Housing: [{}]'s click on door [{}] failed: {}", client->GetCleanName(), door->GetDoorID(), error.what());
    }
    return true;
  }
}
