#ifndef EQEMU_COMMON_HOUSING_LEDGER_H
#define EQEMU_COMMON_HOUSING_LEDGER_H

#include "housingUpkeepMath.h"
#include "item_layer.h"
#include "item_location.h"
#include "mysql_request_result.h"
#include "repositories/real_estate_items_repository.h"
#include "repositories/real_estate_properties_repository.h"

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

class Database;
class SharedDatabase;

namespace EQ {
  class ItemInstance;
}

namespace housing {
  using PropertyRow = RealEstatePropertiesRepository::RealEstateProperties;
  using ItemRow = RealEstateItemsRepository::RealEstateItems;

  constexpr uint8 regularZoneType = 1;
  constexpr uint8 guildHallType = 2;
  constexpr uint8 playerHouseType = 3;
  constexpr uint8 plotType = 4;
  constexpr uint8 neighborhoodType = 5;
  constexpr uint8 movingCrateType = 7;
  constexpr uint8 guildPlotType = 8;
  constexpr int maximumPropertyDepth = 10;

  // A DBcore scope whose commit throws; raw START TRANSACTION here would commit under the item layer's own scopes.
  class Transaction {
  public:
    explicit Transaction(Database &database);
    void commit();

  private:
    DBcore::Transaction scope;
  };

  MySQLRequestResult query(Database &database, const std::string &statement);
  // A write that must touch exactly one row; the connection counts matched rows (CLIENT_FOUND_ROWS), so an unchanged row
  // counts too. A row another zone moved or removed first fails the act (AUD-32).
  void queryOneRow(Database &database, const std::string &statement);
  std::string idList(const std::set<uint32> &ids);
  std::string sqlAmount(double amount);
  std::vector<uint32> definitionList(const std::string &text, const char *ruleName);

  PropertyRow lockedProperty(Database &database, uint32 propertyId);
  // The properties whose own item a character holds: in the inventory, on the cursor or in the bank, loose or inside a bag.
  std::set<uint32> carriedPropertyIds(Database &database, uint32 characterId);
  // Whether the property's own item is anywhere but on a property.
  bool isCarried(Database &database, uint32 propertyId);
  // Whether items are stored or placed in the property or properties stand under it. A crate waiting for room in its
  // owner's inventory holds its own item with no real_estate_items row, and that item is not contents.
  bool holdsContents(Database &database, uint32 propertyId);

  // What a vacant plot still holds: escrow, item rows, and properties an item carries (a definition's fixed house carries none).
  struct PlotLeftovers {
    uint32 balances = 0;
    uint32 items = 0;
    uint32 carriedChildren = 0;
  };
  PlotLeftovers plotLeftovers(Database &database, uint32 plotId);
  void bumpRevision(Database &database, uint32 propertyId);

  // The properties whose access lists name the character.
  std::set<uint32> propertiesNaming(Database &database, const std::string &name);
  // A character's name entries follow it: a rename renames them and a deletion removes them, in the caller's transaction,
  // so a later character of the same name inherits no group (AUD-24).
  void renameAccessNames(Database &database, const std::string &oldName, const std::string &newName);
  void removeAccessNames(Database &database, const std::string &name);
  std::map<uint32, uint8> definitionTypes(Database &content, const std::set<uint32> &definitionIds);
  std::map<uint32, double> readBalances(Database &database, uint32 propertyId);
  void writeBalances(Database &database, uint32 propertyId, const std::map<uint32, double> &balances);

  // The placed items whose upkeep the plot pays: its own, and those of the houses and halls placed on it.
  struct PlotContents {
    std::vector<ItemRow> placedItems;
    std::set<uint32> placedHouseIds;
  };
  PlotContents placedUnder(Database &database, Database &content, const PropertyRow &plot);
  // An apartment's own home (X4): a house or hall under the plot that no item carries. It never leaves the plot.
  std::set<uint32> fixedHouses(Database &database, uint32 plotId);

  struct UpkeepCost {
    uint32 currency;
    int64 amount;
  };
  std::map<uint32, std::vector<UpkeepCost>> enabledCostOptions(Database &content);
  std::map<uint32, int32> itemUpkeepIds(Database &content, const std::set<uint32> &itemIds);
  std::map<uint32, int32> chargedUpkeepIds(Database &content, const std::set<uint32> &itemIds);
  std::map<uint32, uint32> itemDefinitionIds(Database &content, const std::set<uint32> &itemIds);
  std::vector<std::pair<uint32, int64>> upkeepCostItems(Database &database, Database &content, const PropertyRow &plot, const PlotContents &contents);
  int upkeepPercent(Database &database, Database &content, uint32 hostZoneId);

  uint32 ownedPlotCount(Database &database, Database &content, uint32 characterId);
  uint32 guildPlotCount(Database &database, Database &content, uint32 guildId);
  // The properties under a root, its children and theirs, read before a change moves or deletes them.
  std::set<uint32> descendants(Database &database, uint32 rootId);
  // Removes a property and all under it, retiring the items they hold for the reason given: what becomes of a carried house or
  // crate whose own item leaves play (REC-21).
  void dropPropertyTree(Database &database, uint32 propertyId, ItemRetirement reason);
  // Returns the plot's rows that stood placed, which leave the world.
  std::vector<ItemRow> packPlotInto(Database &database, uint32 plotId, uint32 crateId);

  // A plot's own moving crate: its property, its item's row, and the house on the plot it is in, 0 for the yard.
  struct PlotCrate {
    PropertyRow property;
    ItemRow row;
    uint32 houseId = 0;
  };
  std::optional<PlotCrate> crateOfPlot(Database &database, Database &content, uint32 plotId, bool placedOnly);

  // What the plot's own crate would take in, against its caps. Without a crate only the rows count.
  struct PackingLoad {
    size_t rows = 0;
    bool overItemCap = false;
    bool overHouseCap = false;
  };
  PackingLoad packingLoad(Database &database, Database &content, uint32 plotId, const std::optional<PlotCrate> &crate);

  // The plot's own crate off the plot with all the plot held, the new owner's; its item waits for the place it goes to.
  struct PackedCrate {
    PackedCrate();
    ~PackedCrate();
    PackedCrate(PackedCrate &&) noexcept;

    std::unique_ptr<EQ::ItemInstance> item;
    bool carriesProperty = false;
    std::vector<ItemRow> placed;
    std::set<uint32> emptiedHouses;
  };
  // Item data comes from the items database: a zone and world load it into different ones.
  PackedCrate packIntoOwnCrate(Database &database, Database &content, SharedDatabase &items, uint32 plotId, const PlotCrate &crate, uint32 ownerId, const std::string &plotName);

  // A new item for a crate's property. It is No Trade and No Drop for as long as it carries the property (Live, STT-6).
  std::unique_ptr<EQ::ItemInstance> newCrateItem(Database &content, SharedDatabase &items, uint32 definitionId, uint32 crateId);
  // Issues that item where it goes and names it as the property's own.
  void issueCrateItem(SharedDatabase &database, EQ::ItemInstance &item, uint32 crateId, const ItemLocation &location, const ItemLayer::Owner &owner);
  // The parcel of an item whose row already lies in the recipient's parcels.
  void writeItemParcel(Database &database, uint32 recipientId, int slot, const ItemGUID &guid, const std::string &from, const std::string &note);
  void releasePlot(Database &database, uint32 plotId);
  void writeAccessList(Database &database, uint32 propertyId, const std::array<uint32, 7> &masks, const std::vector<std::pair<std::string, uint8>> &names);
  void writeDefaultAccessList(Database &database, uint32 propertyId, bool guildPlot);

  UpkeepCharge settleUpkeep(Database &database, Database &content, const PropertyRow &plot, int64 now);
  // Returns the placed houses whose stamp it cleared, whose records clients hold stamped (AUD-38).
  std::set<uint32> clearPlacedUpkeepStamps(Database &database, const PropertyRow &plot, const PlotContents &contents);
  void clearPlotUpkeepStamp(Database &database, const PropertyRow &plot);
}

#endif
