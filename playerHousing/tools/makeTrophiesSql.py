"""Writes sql/trophies.sql: the trophy benefits (TRO-5) as rows of EQEmu's own tribute tables.

A trophy is a tribute: a definition with up to ten tiers, each a hidden item its bearer wears while it is active, with a level
and a favor cost (the Live client's definitions, livedumps master/tributeDefinitions.tsv). The trophies written are those a
placeable item of Peridot's names (content/peridotExports/trophyItems.tsv, from tools/exportTrophyItems.sql) that Live defines;
an item whose trophy Live does not define stays without a benefit, as there. Personal or guild is the trophy item's placement
mask: house and yard, or guild hall and guild yard. Names and descriptions are Live's dbstr_us.txt, categories 48 and 49.
The tier items Peridot lacks (those not in content/peridotExports/trophyTierItems.tsv, from tools/exportTrophyTierItems.sql)
come from the Live item list (items.sodeq.org) by difference: one tier item both hold is the template, and each column in which
Live's item differs from Live's template is set on a copy of Peridot's. A difference in a column with no Peridot counterpart
stops the run. Live has since turned the damage shields of trophy 212 into heroic strength; Peridot's RoF2 item of its last tier
still is the shield, and each tier item's name gives its size. Tiers keep Live's order, which is not always the levels'
(tribute_levels.tier). The SQL refuses existing rows and loads in one transaction.

Usage: python makeTrophiesSql.py --live <livedumps clone> --items <items.sqlite> --dbstr <Live's dbstr_us.txt>
"""
import argparse, collections, csv, os, re, sqlite3

here = os.path.dirname(os.path.abspath(__file__))
exportPath = os.path.join(here, '..', 'content', 'peridotExports', 'trophyItems.tsv')
heldTiersPath = os.path.join(here, '..', 'content', 'peridotExports', 'trophyTierItems.tsv')
sqlPath = os.path.join(here, '..', 'sql', 'trophies.sql')
nameCategory, descriptionCategory = 48, 49
maximumTiers = 10
personalMask, guildMask = 4 | 8, 2 | 128
templateItem = 52999
# Live's column names where Peridot's differ, and the columns that say who collected a Live row and when.
renamed = {'endurance': 'endur', 'attunable': 'attuneable', 'name': 'Name'}
# Two spellings of nothing: no list, and a list of one zero.
emptyLists = {'UNKNOWN63': {'0', '1^000'}}
collectorColumns = {'id', 'updated', 'created', 'submitter', 'verified', 'verifiedby', 'collectversion'}

Trophy = collections.namedtuple('Trophy', 'id isGuild name description tiers')
Tier = collections.namedtuple('Tier', 'level cost itemId')


def readTsv(path, encoding):
  with open(path, encoding=encoding, newline='') as file:
    return list(csv.DictReader(file, delimiter='\t', quoting=csv.QUOTE_NONE))


def databaseStrings(path, category):
  strings = {}
  with open(path, encoding='latin-1') as file:
    for line in file:
      fields = line.rstrip('\r\n').split('^')
      if len(fields) > 2 and fields[1] == str(category):
        strings[int(fields[0])] = fields[2]
  return strings


def trophyKinds(items):
  """Trophy id -> whether it is a guild's, from the items naming it."""
  kinds = {}
  for item in items:
    trophyId, mask = int(item['trophy_benefit_id']), int(item['placeable'])
    if bool(mask & personalMask) == bool(mask & guildMask):
      raise ValueError(f"trophy item {item['id']} ({item['Name']}): placement mask {mask} is neither a personal nor a guild trophy's")
    isGuild = bool(mask & guildMask)
    if kinds.setdefault(trophyId, isGuild) != isGuild:
      raise ValueError(f'trophy {trophyId} is named by personal and guild items')
  return kinds


def trophies(live, dbstrPath):
  kinds = trophyKinds(readTsv(exportPath, 'latin-1'))
  definitions = {int(row['id']): row for row in readTsv(os.path.join(live, 'master', 'tributeDefinitions.tsv'), 'utf-8')}
  names, descriptions = databaseStrings(dbstrPath, nameCategory), databaseStrings(dbstrPath, descriptionCategory)
  result = []
  for trophyId in sorted(set(kinds) & set(definitions)):
    row = definitions[trophyId]
    columns = [[int(value) for value in row[column].split(' | ')] for column in ('minimumLevels', 'costs', 'spellIds')]
    if len({len(column) for column in columns} | {int(row['tiers'])}) != 1 or not 0 < int(row['tiers']) <= maximumTiers:
      raise ValueError(f'trophy {trophyId}: the definition does not hold {row["tiers"]} whole tiers')
    result.append(Trophy(trophyId, kinds[trophyId], names[trophyId], descriptions[trophyId], [Tier(*tier) for tier in zip(*columns)]))
  return result, sorted(set(kinds) - set(definitions))


def liveItems(path, ids):
  database = sqlite3.connect(f'file:{path}?mode=ro', uri=True)
  database.row_factory = sqlite3.Row
  rows = {row['id']: dict(row) for row in database.execute(f"SELECT * FROM items WHERE id IN ({', '.join(str(itemId) for itemId in ids)})")}
  missing = set(ids) - set(rows)
  if missing:
    raise ValueError(f'the Live item list lacks {sorted(missing)}')
  return rows


def peridotItemColumns():
  path = os.path.join(here, '..', '..', 'common', 'repositories', 'base', 'base_items_repository.h')
  if not os.path.exists(path):
    raise ValueError(f'{path} is missing')
  with open(path, encoding='utf-8') as file:
    text = file.read()
  body = text[text.index('static std::vector<std::string> Columns()'):]
  return {line.strip().strip('",`') for line in body[:body.index('};')].split('\n') if line.strip().startswith('"')}


def itemDifferences(item, template, columns):
  """Peridot column -> value for each column in which Live's item differs from Live's template."""
  differences = {}
  shield = re.fullmatch(r'Trophy: Damage Shield (\d+)', item['name'])
  if shield:
    item = dict(item, heroic_str=template['heroic_str'])
    differences['damageshield'] = int(shield.group(1))
  for column, value in item.items():
    if column in collectorColumns or value == template[column] or {value, template[column]} == emptyLists.get(column):
      continue
    name = renamed.get(column, column)
    if name not in columns:
      raise ValueError(f"item {item['id']} ({item['name']}): Live's {column} is {value!r}, the template's {template[column]!r}, and Peridot's items has no such column")
    differences[name] = value
  return differences


def quote(value):
  if isinstance(value, (int, float)):
    return repr(value)
  return "'" + str(value or '').replace('\\', '\\\\').replace("'", "''") + "'"


def renderSql(benefits, items):
  tierIds = sorted({tier.itemId for trophy in benefits for tier in trophy.tiers})
  heldIds = sorted((set(tierIds) | {templateItem}) - set(items))
  trophyIds = ', '.join(str(trophy.id) for trophy in benefits)
  out = [
    '-- Generated by playerHousing/tools/makeTrophiesSql.py: the trophy benefits, as tributes with their tiers, and the hidden tier items',
    "-- Peridot lacks. Loads once, after the housing migrations (tribute_levels.tier).",
    'DELIMITER //',
    'BEGIN NOT ATOMIC',
    '  DECLARE EXIT HANDLER FOR SQLEXCEPTION BEGIN ROLLBACK; RESIGNAL; END;',
    '  START TRANSACTION;',
    f'  IF EXISTS (SELECT 1 FROM tributes WHERE id IN ({trophyIds})) OR EXISTS (SELECT 1 FROM tribute_levels WHERE tribute_id IN ({trophyIds})) THEN',
    "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a trophy benefit is already in tributes or tribute_levels';",
    '  END IF;',
    f"  IF (SELECT COUNT(*) FROM items WHERE id IN ({', '.join(map(str, heldIds))})) <> {len(heldIds)} THEN",
    "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a trophy tier item Peridot is recorded to hold is missing';",
    '  END IF;',
    f"  IF EXISTS (SELECT 1 FROM items WHERE id IN ({', '.join(map(str, sorted(items)))})) THEN",
    "    SIGNAL SQLSTATE '45000' SET MESSAGE_TEXT = 'a trophy tier item Peridot is recorded to lack is there';",
    '  END IF;',
  ]
  for itemId in sorted(items):
    assignments = ', '.join(f'`{column}` = {quote(value)}' for column, value in items[itemId].items())
    out += [f'  CREATE OR REPLACE TEMPORARY TABLE trophyTierItem AS SELECT * FROM items WHERE id = {templateItem};',
            f'  UPDATE trophyTierItem SET id = {itemId}{", " + assignments if assignments else ""};',
            '  INSERT INTO items SELECT * FROM trophyTierItem;']
  out += ['  DROP TEMPORARY TABLE IF EXISTS trophyTierItem;',
          '  INSERT INTO tributes (id, `unknown`, name, descr, isguild) VALUES',
          ',\n'.join(f'    ({trophy.id}, {len(trophy.tiers)}, {quote(trophy.name)}, {quote(trophy.description)}, {int(trophy.isGuild)})' for trophy in benefits) + ';',
          '  INSERT INTO tribute_levels (tribute_id, tier, level, cost, item_id) VALUES',
          ',\n'.join(f'    ({trophy.id}, {index}, {tier.level}, {tier.cost}, {tier.itemId})' for trophy in benefits for index, tier in enumerate(trophy.tiers)) + ';',
          '  COMMIT;', 'END //', 'DELIMITER ;', '']
  return '\n'.join(out)


def main():
  parser = argparse.ArgumentParser(description='Write sql/trophies.sql.')
  parser.add_argument('--live', required=True, help='a livedumps clone')
  parser.add_argument('--items', required=True, help="the Live item list as SQLite (items.sodeq.org's items.txt)")
  parser.add_argument('--dbstr', required=True, help="Live's dbstr_us.txt")
  arguments = parser.parse_args()
  benefits, undefined = trophies(arguments.live, arguments.dbstr)
  tierIds = {tier.itemId for trophy in benefits for tier in trophy.tiers}
  rows = liveItems(arguments.items, tierIds | {templateItem})
  columns = peridotItemColumns()
  held = {int(row['id']) for row in readTsv(heldTiersPath, 'latin-1')}
  if templateItem not in held:
    raise ValueError(f'{heldTiersPath} lacks the template tier item {templateItem}')
  items = {itemId: itemDifferences(rows[itemId], rows[templateItem], columns) for itemId in tierIds - held}
  with open(sqlPath, 'w', newline='\n', encoding='utf-8') as file:
    file.write(renderSql(benefits, items))
  print(f'wrote {sqlPath}: {len(benefits)} trophies ({sum(trophy.isGuild for trophy in benefits)} guild), {sum(len(trophy.tiers) for trophy in benefits)} tiers, '
        f'{len(tierIds)} tier items, {len(items)} of them new; items naming a trophy Live does not define: {undefined}')


if __name__ == '__main__':
  main()
