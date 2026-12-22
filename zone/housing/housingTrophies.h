#ifndef EQEMU_ZONE_HOUSING_HOUSING_TROPHIES_H
#define EQEMU_ZONE_HOUSING_HOUSING_TROPHIES_H

#include "housingWire.h"

#include <set>

class Client;

namespace housing {
  void sendTrophies(Client *client);
  void handleTrophySlot(Client *client, WireReader &reader);
  // Ends the active benefits of trophies that left the plots or houses named, or whose plot changed hands or expired.
  void recheckTrophies(const std::set<uint32> &propertyIds);
  void processTrophies();
  void forgetTrophies(Client *client);
}

#endif
