"""Writes sql/loyaltyMerchant.sql: Pagus Nonad, Live's loyalty merchant in the neighborhood (AUD-41).

On Live Pagus Nonad (New Tanaan Tax Authority) walks the neighborhood's arrival square and sells for Loyalty Crowns. His look is
Live's captures of him, and his wares are content/loyaltyMerchantWares.tsv: Live's list in its order with the crown prices
(livedumps master/vendorItems.tsv; each run rewrites the file).
His body is the same on every Live server and the tools he holds differ from server to server, so the held ones are Bristlebane's.
Peridot has no Crowns yet, so he is an ordinary merchant and a crown costs 10 platinum (the owner, 2026-12-17 and 2026-12-18).
EQEmu prices a ware by its item, so a ware's price is written to the item, which any merchant would then pay for it; he
therefore sells the wares Peridot's items hold (content/peridotExports/loyaltyWares.tsv, from tools/exportLoyaltyWares.sql)
that are NO TRADE, which no merchant buys, with no price of their own and on no ordinary merchant's list. The others wait for
Crowns, and the SQL refuses a ware that no longer fits. He stands where Live's first capture found him: his rounds are not
captured. The SQL refuses existing rows and loads in one transaction.

Usage: python makeLoyaltyMerchantSql.py --live <livedumps clone>
"""
import argparse, csv, os

import makeGuildServicesSql as guildServices
import makeNpcItemsSql as npcItems

here = os.path.dirname(os.path.abspath(__file__))
waresPath = os.path.join(here, '..', 'content', 'loyaltyMerchantWares.tsv')
peridotWaresPath = os.path.join(npcItems.exportsDirectory, 'loyaltyWares.tsv')
sqlPath = os.path.join(here, '..', 'sql', 'loyaltyMerchant.sql')

liveZone, liveName, heldItemsServer = 'neighborhood', 'Pagus_Nonad', 'bristle'
# The neighborhood's merchants are ProjectEQ's 712011 to 712023.
npcTypeId = 712024
merchantClass = 41
respawnSeconds = 640
copperPerPlatinum, platinumPerCrown = 1000, 10
waresColumns = ('item', 'name', 'liveIndex', 'crowns', 'lastSeen')


def liveWares(live):
  rows = [row for row in npcItems.readTsv(os.path.join(live, 'master', 'vendorItems.tsv'), 'utf-8')
          if row['zone'] == liveZone and row['vendor'].rstrip('0123456789') == liveName]
  if not rows:
    raise ValueError(f'{live} has no vendor capture of {liveName} in {liveZone}')
  return sorted(rows, key=lambda row: (int(row['index']), int(row['itemId'])))


def writeWares(live):
  wares = [{'item': row['itemId'], 'name': row['itemName'], 'liveIndex': row['index'], 'crowns': row['price'], 'lastSeen': row['lastSeen'][:8]}
           for row in liveWares(live)]
  with open(waresPath, 'w', newline='\n', encoding='utf-8') as file:
    writer = csv.DictWriter(file, waresColumns, delimiter='\t', quoting=csv.QUOTE_NONE, lineterminator='\n')
    writer.writeheader()
    writer.writerows(wares)
  return wares


def soldWares(wares):
  """(item, copper) for each ware he sells, and (item, name, reason) for each Peridot holds and he does not."""
  peridot = {row['id']: row for row in npcItems.readTsv(peridotWaresPath, 'utf-8')}
  sold, held = [], []
  for ware in wares:
    row = peridot.get(ware['item'])
    if row is None:
      continue
    reason = ('tradable' if row['nodrop'] != '0' else '') or ('priced' if row['price'] != '0' else '') or ('sold by ' + row['merchants'] if row['merchants'] else '')
    if reason:
      held.append((int(ware['item']), ware['name'], reason))
    else:
      sold.append((int(ware['item']), int(ware['crowns']) * platinumPerCrown * copperPerPlatinum))
  return sold, held


def merchant(live):
  captures = npcItems.spawnCaptures(live)[liveName]
  bodyColumns = len(npcItems.lookColumns) + npcItems.heldSlots[0]
  bodies = {npcItems.lookTuple(row, True)[:bodyColumns] for row in captures}
  if len(bodies) != 1 or None in bodies:
    raise ValueError(f'{liveName} has {len(bodies)} bodies among {len(captures)} captures')
  look = npcItems.standardLook([row for row in captures if row['server'] == heldItemsServer], liveName)
  race, gender = int(look['Race']), int(look['Gender'])
  npc = npcItems.baseNpc(0, liveName, int(look['Level']), race, gender, 'merchant', npcItems.size(look['Height'], liveName))
  tint = npcItems.applyLook(npc, look, race in npcItems.playableRaces)
  npc.update({'id': npcTypeId, 'class': merchantClass, 'merchant_id': npcTypeId, 'special_abilities': '', 'findable': 1, 'trackable': 1,
              'runspeed': 1.25})
  if tint:
    tint['id'] = npc['armortint_id'] = npcTypeId
  return npc, tint


def standingPoint(live):
  rows = [row for row in npcItems.readTsv(os.path.join(live, 'master', 'vendors.tsv'), 'utf-8')
          if row['zone'] == liveZone and row['name'].rstrip('0123456789') == liveName]
  if len(rows) != 1:
    raise ValueError(f'{len(rows)} vendor rows name {liveName} in {liveZone}')
  x, y, z, heading = (float(value) for value in rows[0]['positions'].split(' | ')[0].split(','))
  return x, y, z, heading


def renderSql(npc, tint, point, sold, held):
  if not sold:
    raise ValueError('he would sell nothing')
  soldIds = ', '.join(str(item) for item, _ in sold)
  spawnGroup = f'{liveZone}_{liveName}'
  x, y, z, heading = point
  out = ['-- Generated by playerHousing/tools/makeLoyaltyMerchantSql.py: Pagus Nonad, the loyalty merchant, selling Live\'s wares of',
         f'-- content/loyaltyMerchantWares.tsv at {platinumPerCrown} platinum a crown (AUD-41). Held back until Crowns, as items with a use for their own price:',
         *(f'--   {item} {name} ({reason})' for item, name, reason in held),
         'DELIMITER //', 'BEGIN NOT ATOMIC', '  DECLARE spawnGroupId INT;', '  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;',
         f'  IF EXISTS (SELECT 1 FROM npc_types WHERE id = {npcTypeId}) OR EXISTS (SELECT 1 FROM merchantlist WHERE merchantid = {npcTypeId})',
         f"    OR EXISTS (SELECT 1 FROM npc_types_tint WHERE id = {npcTypeId}) OR EXISTS (SELECT 1 FROM spawngroup WHERE name = '{spawnGroup}') THEN",
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'the loyalty merchant already has rows';", '  END IF;',
         f'  IF (SELECT COUNT(*) FROM items WHERE id IN ({soldIds})) <> {len(sold)} THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a ware the loyalty merchant sells is not in items';", '  END IF;',
         f'  IF EXISTS (SELECT 1 FROM items WHERE id IN ({soldIds}) AND (price <> 0 OR nodrop <> 0)) THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a ware the loyalty merchant sells is tradable or has a price of its own';", '  END IF;',
         f'  IF EXISTS (SELECT 1 FROM merchantlist m JOIN npc_types n ON n.merchant_id = m.merchantid AND n.`class` = {merchantClass} WHERE m.item IN ({soldIds})) THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a ware the loyalty merchant sells is on another merchant''s list';", '  END IF;',
         '  START TRANSACTION;',
         f'  INSERT INTO npc_types ({", ".join(f"`{column}`" for column in npcItems.npcTypeColumns)}) VALUES',
         f'    ({", ".join(npcItems.sqlValue(npc[column]) for column in npcItems.npcTypeColumns)});']
  if tint:
    columns = ['id', 'tint_set_name'] + [f'{channel}{slot}' for slot in npcItems.tintColumns for channel in ('red', 'grn', 'blu')]
    out += [f'  INSERT INTO npc_types_tint ({", ".join(f"`{column}`" for column in columns)}) VALUES',
            f'    ({tint["id"]}, {guildServices.quote(tint["tint_set_name"])}, {", ".join(str(channel) for color in tint["colors"] for channel in color)});']
  out += [f"  INSERT INTO spawngroup (name) VALUES ('{spawnGroup}');", '  SET spawnGroupId = LAST_INSERT_ID();',
          f'  INSERT INTO spawnentry (spawngroupID, npcID, chance) VALUES (spawnGroupId, {npcTypeId}, 100);',
          '  INSERT INTO spawn2 (spawngroupID, zone, version, x, y, z, heading, respawntime, variance, pathgrid) VALUES',
          f"    (spawnGroupId, '{liveZone}', 0, {x!r}, {y!r}, {z!r}, {heading!r}, {respawnSeconds}, 0, 0);",
          '  INSERT INTO merchantlist (merchantid, slot, item, faction_required, level_required, min_status, max_status, alt_currency_cost, '
          'classes_required, probability, min_expansion, max_expansion) VALUES',
          ',\n'.join(f'    ({npcTypeId}, {slot}, {item}, -100, 0, 0, 255, 0, 65535, 100, -1, -1)' for slot, (item, _) in enumerate(sold, 1)) + ';']
  out += [f'  UPDATE items SET price = {price} WHERE id = {item};' for item, price in sold]
  out += ['  COMMIT;', 'END //', 'DELIMITER ;', '']
  return '\n'.join(out)


if __name__ == '__main__':
  parser = argparse.ArgumentParser()
  parser.add_argument('--live', required=True, help='a livedumps clone')
  live = parser.parse_args().live
  if not os.path.isdir(os.path.join(live, 'master')):
    raise SystemExit(f'{live} is not a livedumps clone with master tables')
  wares = writeWares(live)
  sold, held = soldWares(wares)
  npc, tint = merchant(live)
  with open(sqlPath, 'w', newline='\n', encoding='ascii') as file:
    file.write(renderSql(npc, tint, standingPoint(live), sold, held))
  print(f'{len(wares)} wares on Live, {len(sold)} sold at {platinumPerCrown} platinum a crown, {len(held)} held back; wrote {os.path.basename(sqlPath)}')
