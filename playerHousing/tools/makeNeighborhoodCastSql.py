"""Writes sql/neighborhoodCast.sql: the regulars of Live's neighborhood that ProjectEQ's rows lack (EQPOP-143).

ProjectEQ holds the neighborhood as it opened with House of Thule. Live's has had more vendors since guild halls came, and without
them nothing in the game sells a guild hall: Tanya Bekines (guild halls and their stations), Brent Harnak (the halls' NPCs and
the training dummies), Claire Nybright (paintings) and Kal`ture Ashan (Alaran furniture), the postmaster, who hands out parcels,
and the two who perform with them on the stage, Arwik Nimbletune and Lysric Loresinger (content/sunriseHillsNpcSchedule.md).
Each has Live's look, place and, for a vendor, Live's latest list in its order (livedumps master/vendorItems.tsv); a ware Peridot's
items lack (content/peridotExports/neighborhoodWares.tsv, from tools/exportNeighborhoodWares.sql) is left out and named in the file.
Prices are the items' own, which are Live's before a customer's standing. The SQL refuses existing rows and loads in one transaction.

Usage: python makeNeighborhoodCastSql.py --live <livedumps clone>
"""
import argparse, collections, os

import makeGuildServicesSql as guildServices
import makeNpcItemsSql as npcItems

here = os.path.dirname(os.path.abspath(__file__))
peridotWaresPath = os.path.join(npcItems.exportsDirectory, 'neighborhoodWares.tsv')
sqlPath = os.path.join(here, '..', 'sql', 'neighborhoodCast.sql')
liveZone, respawnSeconds, merchantClass = 'neighborhood', 640, 41

# The neighborhood's own ids run to Pagus Nonad's 712024. Where each stands when the show's cycle starts, and what is held then: both
# change during it, so neither can be the most captured one. (id, Live's spawn name, sells, parcels, (x, y, z, heading), (primary, secondary))
cast = [
  (712025, 'Tanya_Bekines', True, False, (2044.25, -2715.87, 2.95, 155.0), (0, 10603)),
  (712026, 'Brent_Harnak', True, False, (2048.0, -2707.5, 2.95, 170.0), (0, 10601)),
  (712027, 'Claire_Nybright', True, False, (2056.5, -2793.9, 3.2, 356.0), (500, 500)),
  (712028, '#Kal`ture_Ashan', True, False, (2088.8, -2751.4, 3.5, 328.0), (0, 0)),
  (712029, 'Postmaster_Aric_Songfairer', False, True, (2074.0, -2725.0, 4.0, 33.0), (0, 65)),
  (712030, 'Arwik_Nimbletune', False, False, (2089.87, -2697.0, 2.96, 293.0), (0, 0)),
  (712031, 'Lysric_Loresinger', False, False, (2087.12, -2695.75, 2.88, 291.0), (0, 0)),
]


def body(captures, name):
  """The one body every capture of a regular shows, whatever is in its hands."""
  rows = [row for row in captures.get(name, []) if npcItems.single(row, npcItems.actorPrefix + 'Race')]
  race = int(npcItems.mode(collections.Counter(npcItems.single(row, npcItems.actorPrefix + 'Race') for row in rows), name))
  playable = race in npcItems.playableRaces
  bodyColumns = len(npcItems.lookColumns) + npcItems.heldSlots[0]
  for row in rows:
    for slot in npcItems.heldSlots:
      row[f'{npcItems.actorPrefix}ActorEquipment.Item[{slot}].type'] = '0'
  if playable and len({npcItems.lookTuple(row, True)[:bodyColumns] for row in rows if npcItems.lookTuple(row, True)}) != 1:
    raise ValueError(f'{name} has more than one body among {len(rows)} captures')
  return npcItems.standardLook(rows, name), playable


def regular(captures, npcTypeId, name, sells, parcels, held):
  look, playable = body(captures, name)
  npc = npcItems.baseNpc(0, name, int(look['Level']), int(look['Race']), int(look['Gender']), 'merchant', npcItems.size(look['Height'], name))
  tint = npcItems.applyLook(npc, look, playable)
  npc.update({'id': npcTypeId, 'class': int(look['Class']), 'merchant_id': npcTypeId if sells else 0, 'special_abilities': npcItems.unkillable,
              'findable': 1, 'trackable': 1, 'runspeed': 1.25, 'd_melee_texture1': held[0], 'd_melee_texture2': held[1],
              'is_parcel_merchant': int(parcels)})
  if (sells or parcels) and npc['class'] != merchantClass:
    raise ValueError(f'{name} is class {npc["class"]} on Live, no merchant')
  if tint:
    tint['id'] = npc['armortint_id'] = npcTypeId
  return npc, tint


def liveWares(vendorRows, name):
  """(item, name) of the vendor's latest captured list, in its order."""
  rows = [row for row in vendorRows if row['zone'] == liveZone and row['vendor'].rstrip('0123456789') == name]
  if not rows:
    raise ValueError(f'no vendor capture of {name} in {liveZone}')
  latest = max(row['lastSeen'] for row in rows)
  rows = sorted((row for row in rows if row['lastSeen'] == latest), key=lambda row: int(row['index']))
  if [int(row['index']) for row in rows] != list(range(len(rows))):
    raise ValueError(f'the latest list of {name} ({latest}) is not whole: {[row["index"] for row in rows]}')
  return [(int(row['itemId']), row['itemName']) for row in rows]


def renderSql(regulars, sold, missing):
  ids = ', '.join(str(npc['id']) for npc, _, _ in regulars)
  groups = ', '.join(guildServices.quote(f'{liveZone}_{npc["name"].lstrip("#")}') for npc, _, _ in regulars)
  wares = sorted({item for items in sold.values() for item in items})
  out = ["-- Generated by playerHousing/tools/makeNeighborhoodCastSql.py: the regulars of Live's neighborhood ProjectEQ's rows lack (EQPOP-143).",
         '-- Wares of theirs that Peridot has no item for:', *(f'--   {item} {name} ({vendor})' for vendor, item, name in missing),
         'DELIMITER //', 'BEGIN NOT ATOMIC', '  DECLARE spawnGroupId INT;', '  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;',
         f'  IF EXISTS (SELECT 1 FROM npc_types WHERE id IN ({ids})) OR EXISTS (SELECT 1 FROM merchantlist WHERE merchantid IN ({ids}))',
         f'    OR EXISTS (SELECT 1 FROM npc_types_tint WHERE id IN ({ids})) OR EXISTS (SELECT 1 FROM spawngroup WHERE name IN ({groups})) THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a regular of the neighborhood already has rows';", '  END IF;',
         f'  IF (SELECT COUNT(*) FROM items WHERE id IN ({", ".join(map(str, wares))}) AND price > 0) <> {len(wares)} THEN',
         "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a ware the neighborhood sells is not in items, or has no price';", '  END IF;',
         '  START TRANSACTION;',
         f'  INSERT INTO npc_types ({", ".join(f"`{column}`" for column in npcItems.npcTypeColumns)}) VALUES',
         ',\n'.join('    (' + ', '.join(npcItems.sqlValue(npc[column]) for column in npcItems.npcTypeColumns) + ')' for npc, _, _ in regulars) + ';']
  tints = [tint for _, tint, _ in regulars if tint]
  columns = ['id', 'tint_set_name'] + [f'{channel}{slot}' for slot in npcItems.tintColumns for channel in ('red', 'grn', 'blu')]
  out += [f'  INSERT INTO npc_types_tint ({", ".join(f"`{column}`" for column in columns)}) VALUES',
          ',\n'.join(f'    ({tint["id"]}, {guildServices.quote(tint["tint_set_name"])}, {", ".join(str(channel) for color in tint["colors"] for channel in color)})' for tint in tints) + ';']
  for npc, _, (x, y, z, heading) in regulars:
    out += [f'  INSERT INTO spawngroup (name) VALUES ({guildServices.quote(liveZone + "_" + npc["name"].lstrip("#"))});', '  SET spawnGroupId = LAST_INSERT_ID();',
            f'  INSERT INTO spawnentry (spawngroupID, npcID, chance) VALUES (spawnGroupId, {npc["id"]}, 100);',
            '  INSERT INTO spawn2 (spawngroupID, zone, version, x, y, z, heading, respawntime, variance, pathgrid) VALUES',
            f"    (spawnGroupId, '{liveZone}', 0, {x!r}, {y!r}, {z!r}, {heading!r}, {respawnSeconds}, 0, 0);"]
  out += ['  INSERT INTO merchantlist (merchantid, slot, item, faction_required, level_required, min_status, max_status, alt_currency_cost, '
          'classes_required, probability, min_expansion, max_expansion) VALUES',
          ',\n'.join(f'    ({merchant}, {slot}, {item}, -100, 0, 0, 255, 0, 65535, 100, -1, -1)' for merchant, items in sold.items() for slot, item in enumerate(items, 1)) + ';',
          "  -- Gebsle Nogflop's rounds are his script's (projecteqquests neighborhood/#Gebsle_Nogflop.lua), not ProjectEQ's grid.",
          f"  UPDATE spawn2 s JOIN spawnentry e ON e.spawngroupID = s.spawngroupID JOIN npc_types n ON n.id = e.npcID SET s.pathgrid = 0 WHERE s.zone = '{liveZone}' AND n.name = '#Gebsle_Nogflop';",
          '  COMMIT;', 'END //', 'DELIMITER ;', '']
  return '\n'.join(out)


def compose(live):
  captures = npcItems.spawnCaptures(live)
  vendorRows = npcItems.readTsv(os.path.join(live, 'master', 'vendorItems.tsv'), 'utf-8')
  held = {int(row['id']) for row in npcItems.readTsv(peridotWaresPath, 'utf-8')}
  regulars, sold, missing = [], {}, []
  for npcTypeId, name, sells, parcels, point, hands in cast:
    npc, tint = regular(captures, npcTypeId, name, sells, parcels, hands)
    regulars.append((npc, tint, point))
    if sells:
      wares = liveWares(vendorRows, name)
      sold[npcTypeId] = [item for item, _ in wares if item in held]
      missing += [(npc['name'], item, itemName) for item, itemName in wares if item not in held]
  return regulars, sold, missing


if __name__ == '__main__':
  parser = argparse.ArgumentParser()
  parser.add_argument('--live', required=True, help='a livedumps clone')
  live = parser.parse_args().live
  if not os.path.isdir(os.path.join(live, 'master')):
    raise SystemExit(f'{live} is not a livedumps clone with master tables')
  regulars, sold, missing = compose(live)
  with open(sqlPath, 'w', newline='\n', encoding='ascii') as file:
    file.write(renderSql(regulars, sold, missing))
  print(f'{len(regulars)} regulars, wares {({npc["name"]: len(sold[npc["id"]]) for npc, _, _ in regulars if npc["id"] in sold})}, {len(missing)} wares Peridot lacks; wrote {os.path.basename(sqlPath)}')
