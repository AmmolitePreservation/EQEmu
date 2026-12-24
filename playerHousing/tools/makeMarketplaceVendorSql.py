"""Writes sql/marketplaceVendor.sql: Tobbin Farhaven, who sells for coin what Live sells for Daybreak Cash (EQPOP-145, EQPOP-147).

He is Peridot's own (the owner, 2026-12-23): Live has no such vendor. He stands in Sunrise Hills' meeting hall beside the house sellers and
asks 100 platinum for each Daybreak Cash of Live's price. content/marketplaceHousing.tsv is the whole Housing category of Live's
Marketplace window as it stood on 2026-12-24 UTC: the price is a purchase's, and a purchase may hold several of the item, so one
costs its share. The item column is Live's own number where the window's Inspect button gave it. content/peridotExports/marketplaceWares.tsv
is every item of those names in a database that holds the housing content up to neighborhoodCast.sql (--export prints its query).

He sells each ware that Peridot has, whose model or pet RoF2 has and that nobody else sells. A ware sold already keeps its price and
seller: Pagus Nonad's Manors are the Marketplace's, the same houses under other numbers. Two purchases of one item (10 or 25 building
stones) are one ware at the smaller purchase's rate. His houses come first: the 13 of sql/unsoldHouses.sql at their deeds' own price, then the
two special houses. Hermit's Hideaway was in the Marketplace for 500 in March 2014 (Allakhazam's page for it); Evantil's Abode was only
ever sold in a bundle and takes the same price. EQEmu prices a ware by its item (its price times its sell rate), so both are written to it. The
SQL refuses a ware whose item changed since the export, one another merchant lists and a second run, and loads in one transaction.

Usage: python makeMarketplaceVendorSql.py            writes the SQL
       python makeMarketplaceVendorSql.py --export   prints the query for content/peridotExports/marketplaceWares.tsv
"""
import collections, os, sys

import makeGuildServicesSql as guildServices
import makeNpcItemsSql as npcItems

here = os.path.dirname(os.path.abspath(__file__))
content = os.path.join(here, '..', 'content')
sqlPath = os.path.join(here, '..', 'sql', 'marketplaceVendor.sql')

npcTypeId, vendorName, vendorTitle = 712032, 'Tobbin_Farhaven', 'Rare Homes and Imports'
zoneName, standingPoint, respawnSeconds = 'neighborhood', (2068.0, -2810.0, 3.0, 256.0), 640
merchantClass, halfling, male, level, halflingSize = 41, 11, 0, 50, 3.5
copperPerCash = 100 * 1000
unsoldHouseDefinitions = (8720, 8750)
unsoldHouseCount = 13
# Houses Live's Marketplace held once and holds no more: item, Daybreak Cash.
specialHouses = ((54999, 500), (77407, 500))
categoryOrder = ('Houses', 'Special', 'Bundles', 'Pets', 'Paintings', 'Furniture', 'Building Blocks', 'Seasonal')
notSold = {'Door to No Where Package': 'its doors have no travel between houses yet (EQPOP-148)'}


def exportQuery():
  names = sorted({row['name'] for row in marketplaceRows()})
  special = ', '.join(str(item) for item, _ in specialHouses)
  return ("SELECT i.id, i.Name, i.price, i.nodrop, i.stackable, i.placeable, i.idfile, i.scriptfileid,\n"
          "  COALESCE((SELECT GROUP_CONCAT(DISTINCT n.name ORDER BY n.name SEPARATOR ', ') FROM merchantlist m JOIN npc_types n ON n.merchant_id = m.merchantid\n"
          f"    AND n.`class` = {merchantClass} WHERE m.item = i.id), '') AS merchants\n"
          f"  FROM items i WHERE i.id IN ({special}) OR i.Name IN ({', '.join(guildServices.quote(name) for name in names)}) ORDER BY i.id;")


def marketplaceRows():
  return npcItems.readTsv(os.path.join(content, 'marketplaceHousing.tsv'), 'utf-8')


def lacking():
  """RoF2's gaps: item number to what the client has not."""
  missing = {row['item']: f"RoF2 has no model {row['model']}" for row in npcItems.readTsv(os.path.join(content, 'placeableModelsRoF2Lacks.tsv'), 'utf-8')}
  missing.update({row['item']: 'RoF2 has no such creature' for row in npcItems.readTsv(os.path.join(content, 'npcItemRacesRoF2Lacks.tsv'), 'utf-8')})
  missing.update({row['item_id']: 'no source gives its look' for row in npcItems.readTsv(os.path.join(content, 'npcItemGaps.tsv'), 'utf-8')})
  return missing


def ware(name, purchases, items):
  """The Peridot item a Marketplace name is, or None: Live's own number, else the one placeable or packaged item of that name."""
  read = {row['item'] for row in purchases if row['item']}
  if len(read) > 1:
    raise ValueError(f'Live gives {name} the numbers {sorted(read)}')
  if read:
    item = items.get(read.pop())
    if item is None or item['Name'].lower() != name.lower():
      raise ValueError(f"Peridot's item of Live's number for {name} is {item and item['Name']!r}")
    return item
  named = [item for item in items.values() if item['Name'].lower() == name.lower() and (item['placeable'] != '0' or item['scriptfileid'] != '0')]
  unsold = [item for item in named if not item['merchants']]
  twins = {(item['idfile'], item['placeable']) for item in named}
  if len(named) > 1 and len(twins) > 1:
    raise ValueError(f"{name} is {[item['id'] for item in named]} in Peridot, and Live's number was not read")
  if len(unsold) < len(named):
    return next(item for item in named if item['merchants'])
  return named[0] if named else None


def compose():
  items = {row['id']: row for row in npcItems.readTsv(os.path.join(npcItems.exportsDirectory, 'marketplaceWares.tsv'), 'utf-8')}
  missing = lacking()
  byName = collections.defaultdict(list)
  for row in marketplaceRows():
    byName[row['name']].append(row)
  sold, left = [], []
  for name, purchases in byName.items():
    item = ware(name, purchases, items)
    reason = ('Peridot has no such item' if item is None else notSold.get(name) or missing.get(item['id'])
              or (f"sold by {item['merchants']}" if item['merchants'] else None))
    if reason:
      left.append((name, reason))
      continue
    purchase = min(purchases, key=lambda row: int(row['units']))
    copper, rest = divmod(int(purchase['cash']) * copperPerCash, int(purchase['units']))
    if rest:
      raise ValueError(f"{name}: {purchase['cash']} for {purchase['units']} is no whole price")
    if int(purchase['units']) > 1 and item['stackable'] != '1':
      print(f"note: {name} comes {purchase['units']} to a purchase and does not stack")
    sold.append((categoryOrder.index(purchase['category']), name, int(item['id']), copper, int(item['price'])))
  sold.sort()
  special = [(int(items[str(item)]['id']), cash * copperPerCash, int(items[str(item)]['price'])) for item, cash in specialHouses]
  wares = special + [(item, copper, price) for _, _, item, copper, price in sold]
  if len({item for item, _, _ in wares}) != len(wares):
    raise ValueError('a ware is sold twice')
  return wares, left


def vendor():
  npc = npcItems.baseNpc(0, vendorName, level, halfling, male, 'merchant', halflingSize)
  npc.update({'id': npcTypeId, 'lastname': vendorTitle, 'class': merchantClass, 'merchant_id': npcTypeId, 'findable': 1, 'trackable': 1, 'runspeed': 1.25,
              'texture': 1, 'face': 3, 'luclin_hairstyle': 2, 'luclin_haircolor': 5, 'luclin_eyecolor': 4, 'luclin_eyecolor2': 4})
  return npc


def renderSql(wares, left):
  npc = vendor()
  x, y, z, heading = standingPoint
  spawnGroup = f'{zoneName}_{vendorName}'
  reasons = collections.Counter(reason.split(' IT')[0] if reason.startswith('RoF2 has no model') else reason for _, reason in left)
  first, last = unsoldHouseDefinitions
  ids = ', '.join(str(item) for item, _, _ in wares)
  expected = ', '.join(f'({item}, {price}, {copper})' for item, copper, price in wares)
  out = ["-- Generated by playerHousing/tools/makeMarketplaceVendorSql.py: Tobbin Farhaven sells Live's Marketplace housing at 100 platinum a",
         f'-- Daybreak Cash, and the {unsoldHouseCount} houses of unsoldHouses.sql, which load first. {len(wares)} wares; of the names on Live he leaves out:',
         *(f'--   {count} {reason}' for reason, count in sorted(reasons.items())),
         'DELIMITER //', 'BEGIN NOT ATOMIC', '  DECLARE spawnGroupId INT;', '  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;',
         f'  IF EXISTS (SELECT 1 FROM npc_types WHERE id = {npcTypeId}) OR EXISTS (SELECT 1 FROM merchantlist WHERE merchantid = {npcTypeId})',
         f"    OR EXISTS (SELECT 1 FROM spawngroup WHERE name = '{spawnGroup}') THEN",
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the marketplace vendor already has rows';", '  END IF;',
         f'  IF (SELECT COUNT(*) FROM items WHERE real_estate_definition_id BETWEEN {first} AND {last}) <> {unsoldHouseCount} THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the unsold houses are not in: load unsoldHouses.sql first';", '  END IF;',
         '  CREATE TEMPORARY TABLE marketplace_ware (slot INT AUTO_INCREMENT PRIMARY KEY, item INT NOT NULL UNIQUE, held INT NOT NULL, copper INT NOT NULL);',
         f'  INSERT INTO marketplace_ware (item, held, copper) VALUES {expected};',
         '  IF EXISTS (SELECT 1 FROM marketplace_ware w LEFT JOIN items i ON i.id = w.item WHERE i.id IS NULL OR i.price <> w.held) THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a ware of the marketplace vendor is not in items, or its price changed';", '  END IF;',
         f'  IF EXISTS (SELECT 1 FROM merchantlist m JOIN npc_types n ON n.merchant_id = m.merchantid AND n.`class` = {merchantClass} WHERE m.item IN ({ids})) THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a ware of the marketplace vendor is on another merchant\\'s list';", '  END IF;',
         '  START TRANSACTION;',
         f'  INSERT INTO npc_types ({", ".join(f"`{column}`" for column in npcItems.npcTypeColumns)}) VALUES',
         f'    ({", ".join(npcItems.sqlValue(npc[column]) for column in npcItems.npcTypeColumns)});',
         f"  INSERT INTO spawngroup (name) VALUES ('{spawnGroup}');", '  SET spawnGroupId = LAST_INSERT_ID();',
         f'  INSERT INTO spawnentry (spawngroupID, npcID, chance) VALUES (spawnGroupId, {npcTypeId}, 100);',
         '  INSERT INTO spawn2 (spawngroupID, zone, version, x, y, z, heading, respawntime, variance, pathgrid) VALUES',
         f"    (spawnGroupId, '{zoneName}', 0, {x!r}, {y!r}, {z!r}, {heading!r}, {respawnSeconds}, 0, 0);",
         f'  INSERT INTO merchantlist (merchantid, slot, item) SELECT {npcTypeId}, ROW_NUMBER() OVER (ORDER BY id), id FROM items',
         f'    WHERE real_estate_definition_id BETWEEN {first} AND {last};',
         f'  INSERT INTO merchantlist (merchantid, slot, item) SELECT {npcTypeId}, {unsoldHouseCount} + slot, item FROM marketplace_ware;',
         '  UPDATE items i JOIN marketplace_ware w ON w.item = i.id SET i.price = w.copper, i.sellrate = 1;',
         '  COMMIT;', '  DROP TEMPORARY TABLE marketplace_ware;', 'END //', 'DELIMITER ;', '']
  return '\n'.join(out)


if __name__ == '__main__':
  if sys.argv[1:] == ['--export']:
    print(exportQuery())
  elif sys.argv[1:]:
    raise SystemExit(__doc__.strip().splitlines()[-1])
  else:
    wares, left = compose()
    with open(sqlPath, 'w', newline='\n', encoding='ascii') as file:
      file.write(renderSql(wares, left))
    print(f'{len(wares)} wares and {unsoldHouseCount} unsold houses; {len(left)} names left out; wrote {os.path.basename(sqlPath)}')
