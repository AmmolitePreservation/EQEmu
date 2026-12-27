#ifndef EQEMU_ITEM_LAYER_H
#define EQEMU_ITEM_LAYER_H

#include "item_guid.h"
#include "item_instance.h"
#include "item_location.h"
#include "loot.h"
#include <ctime>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class Database;
class SharedDatabase;

// Whose items a client-sent GUID may select: the server decides the scope from the session, the GUID only picks one
// item within it.
struct ItemScope {
	enum class Kind : uint8 {
		ListedBy
	};

	Kind   kind;
	uint32 holder_id;

	// The current listings of a trader.
	static ItemScope ListedBy(uint32 trader_id) { return ItemScope{Kind::ListedBy, trader_id}; }

	std::string Text() const;
};

// The one path that issues, moves, updates and retires item instances in item_instances. Every holder loads and
// saves its items through it; nothing else writes the table.
class ItemLayer {
public:
	// The character an item lands with; its counter issues the item's GUID.
	struct Owner {
		uint32 character_id;
		uint16 origin_world_id;
	};

	struct Held {
		ItemLocation      location;
		EQ::ItemInstance *inst;
	};

	// Saves an item where it now is, with its augments and bag contents under it: an item without a GUID is issued
	// from the owner's counter, one with a GUID has its row's location and fields updated. A retired row is refused:
	// an item still in memory never brings back a row another process retired.
	static bool Save(SharedDatabase &db, EQ::ItemInstance &inst, const ItemLocation &location, const std::optional<Owner> &owner);

	// Updates the rows of an item and everything inside it where they now are; every one must already have a GUID and
	// be in play.
	static bool Update(Database &db, const EQ::ItemInstance &inst, const ItemLocation &location);

	// Moves a row in play whose instance is not in memory.
	static bool MoveRow(Database &db, const ItemGUID &guid, const ItemLocation &location);

	// Takes an item's row off the slot the item just left in memory (ItemLocation::Parked); an item without a GUID has none.
	static bool Park(Database &db, const EQ::ItemInstance &inst, uint32 character_id, uint16 place);

	struct RowMove {
		ItemGUID     guid;
		ItemLocation from;
		ItemLocation to;
	};

	// Moves a character's rows that may trade places (the contents of two bags swapped): a row waits while another of
	// them is still where it goes, and when none can move one steps aside to the in-transit slot.
	static bool MoveRows(Database &db, uint32 character_id, std::vector<RowMove> moves);

	// Puts an item retired for a reason, and everything retired inside it, back in play, for the callers that return a
	// retired item on purpose: a merchant's Recovery, and a reclaimed container's contents going back to the character
	// using it. The item waits in the character's in-transit slot, since its old place may be taken, and the caller lands
	// it. A row already in play stays as it is; a row retired for another reason, or unknown, is refused.
	static bool Unretire(Database &db, const EQ::ItemInstance &inst, ItemRetirement reason, uint32 character_id);

	// Retires an item and everything inside it; the row keeps its last location.
	static bool Retire(Database &db, const EQ::ItemInstance &inst, ItemRetirement reason);
	static bool RetireRow(Database &db, const ItemGUID &guid, ItemRetirement reason, time_t at = std::time(nullptr));

	// Retires every row in play that a holder filter matches, and everything inside those rows. Returns the count.
	static int RetireWhere(Database &db, const std::string &holder_filter, ItemRetirement reason);

	// Moves every row in play that a holder filter matches to another holder type (a pet's items when it is suspended).
	static int MoveHolder(Database &db, const std::string &holder_filter, ItemHolderType holder_type);

	// Copies every row in play that a holder filter matches, with everything inside, as new items issued from the
	// issuer's counter in a fixed order, held by new_holder_id (a copied character, a cloned bot), each with its
	// evolving record and parcel row. Runs inside the caller's transaction. Returns the count of item rows, or -1.
	static int CopyRows(Database &db, const std::string &holder_filter, const Owner &issuer, uint32 new_holder_id);

	// The items a holder filter matches, each with its augments and bag contents attached and its GUID set; the rows
	// come from db, the item data from content_db (the same database in a zone, the content database in world).
	static std::vector<Held> Load(Database &db, SharedDatabase &content_db, const std::string &holder_filter);

	struct Recoverable {
		ItemGUID          guid;
		ItemRetirement    state;
		time_t            retired_at;
		EQ::ItemInstance *inst;
	};

	// A character's retired items a merchant's Recovery tab lists: those in the states named, oldest retirement
	// first, each with the augments and bag contents retired in the same act. A row naming an item content lacks
	// is logged and left out with everything under it. The caller owns the instances.
	static std::vector<Recoverable> LoadRecoverable(Database &db, SharedDatabase &content_db, uint32 character_id, const std::vector<ItemRetirement> &states, const std::optional<ItemGUID> &only = std::nullopt);
	static std::string HolderFilter(ItemHolderType holder_type, uint32 holder_id);
	static std::string GUIDFilter(const ItemGUID &guid);
	static EQ::ItemInstance *LoadOne(Database &db, SharedDatabase &content_db, const ItemGUID &guid);
	static bool SetCharges(Database &db, const ItemGUID &guid, int16 charges);
	static std::optional<Owner> OwnerOf(Database &db, uint32 character_id);
	static bool RestoreSnapshot(Database &db, uint32 character_id, uint32 time_index);

	// Gives an item in play a new GUID where it is, as Live does for a stored housing item that does not stack when it is
	// placed: the old row retires `reissued`, the item is issued from the owner's counter at the location, and its
	// augments, bag contents and evolving record follow it. Runs inside the caller's transaction.
	static bool Reissue(SharedDatabase &db, EQ::ItemInstance &inst, const ItemLocation &location, const Owner &owner);

	// The same item in a new instance: an evolving item's next level, a bag replaced by its disenchanted kind.
	static void CarryGUID(const EQ::ItemInstance &from, EQ::ItemInstance &to);

	// An instance rebuilt from a corpse's loot entry takes the entry's GUIDs, its augments included.
	static void AssignLootGUIDs(EQ::ItemInstance &inst, const LootItem &loot_item);

	// A copy that becomes a new item, such as a split piece or a script's clone, is issued afresh when it lands, with
	// its augments and contents.
	static void ClearGUID(EQ::ItemInstance &inst);

	// An instance rebuilt from a side table takes the GUID of the row held at its location.
	static void AssignGUID(EQ::ItemInstance &inst, const ItemGUID &guid);
	static std::optional<ItemGUID> FindGUID(Database &db, const ItemLocation &location);

	// The item a client-sent GUID selects within a scope, with its augments and bag contents, or nothing: a GUID the
	// scope does not hold, or one with a zero first word (the all-zero text, a placeholder, text that failed to
	// decode), is refused and logged at Warning with the requester, the GUID and the scope. A listed item carries its
	// listing's row id as merchant slot and its price.
	static std::unique_ptr<EQ::ItemInstance> Lookup(Database &db, SharedDatabase &content_db, const ItemScope &scope, const ItemGUID &guid, std::string_view requester);

	// The same refusal, logged by a handler that resolves a client-sent GUID among items already in memory.
	static void LogRefusal(std::string_view requester, const ItemScope &scope, const ItemGUID &guid);

private:
	static bool Issue(SharedDatabase &db, EQ::ItemInstance &inst, const ItemLocation &location, const Owner &owner);
	static bool SaveChildren(SharedDatabase &db, EQ::ItemInstance &inst, const std::optional<Owner> &owner);
	static bool UnretireTree(Database &db, const EQ::ItemInstance &inst, ItemRetirement reason, const std::optional<ItemLocation> &location);
	// Everything retired in one act carries one time, by which Recovery finds what was inside.
	static bool RetireTree(Database &db, const EQ::ItemInstance &inst, ItemRetirement reason, time_t at);
	static bool HasChildren(const EQ::ItemInstance &inst);
};

#endif //EQEMU_ITEM_LAYER_H
