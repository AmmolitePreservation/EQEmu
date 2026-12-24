"""Tests sql/unsoldHouses.sql and sql/marketplaceVendor.sql against a local MariaDB (a `vendorTest` database, root without a password): the
housing schema and catalog, the interiors' zone rows (makeHousingZonesSql.py), EQEmu's npc_types, spawn tables and merchantlist as Peridot
defines them (the schema export), and an items table of the wares as Peridot has them with the two Domiciles' deeds. The 13 houses: each
deed, definition and zone template, copied from the Domicile of its size, with the exterior the client package loads. The vendor: one
spawn, the houses first, every ware at 100 platinum a Daybreak Cash of its share, and each refusal leaving nothing behind.

Usage: python testMarketplaceVendorSql.py <schema json>
"""
import json, os, re, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import itemInstancesTable
import makeHousingZonesSql
import makeMarketplaceVendorSql as generator
import makeNpcItemsSql as npcItems

schema = json.load(open(sys.argv[1]))
playerHousing = os.path.join(here, '..')
wareColumns = ('id', 'Name', 'price', 'nodrop', 'stackable', 'placeable', 'idfile', 'scriptfileid')
domiciles = ((61931, 'Cobbler Style Plaster Domicile, Stucco interior', 5000000, 'IT20017', 27), (61877, 'Zimel Style Stucco Domicile, Stucco interior', 10000000, 'IT20020', 15))


def read(*path):
  with open(os.path.join(playerHousing, *path), encoding='utf-8') as file:
    return file.read()


def definition(column):
  text = f"`{column['Field']}` {column['Type']}"
  text += ' NULL' if column['Null'] == 'YES' else ' NOT NULL'
  if column['Default'] is not None:
    default = column['Default']
    text += ' DEFAULT ' + (default if re.fullmatch(r'-?\d+(\.\d+)?', default) or 'current_timestamp' in default.lower() else "'" + default.replace("'", "''") + "'")
  if 'auto_increment' in column['Extra']:
    text += ' AUTO_INCREMENT'
  return text


def createTable(name):
  columns = schema[name]
  keys = [column['Field'] for column in columns if column['Key'] == 'PRI']
  return f"CREATE TABLE `{name}` ({', '.join(definition(c) for c in columns)}, PRIMARY KEY ({', '.join(f'`{k}`' for k in keys)})) ENGINE=InnoDB;"


def sql(text, expectError=False):
  result = subprocess.run(['mariadb', '-uroot', '-N', 'vendorTest'], input=text, capture_output=True, text=True)
  if (result.returncode != 0) != expectError:
    raise RuntimeError(f'unexpected result ({result.returncode}): {result.stderr[:500]}')
  return result.stderr if expectError else result.stdout.strip()


def equal(label, got, expected):
  if got != expected:
    raise AssertionError(f'{label}: expected {expected!r}, got {got!r}')
  print(f'{label}: {got!r}')


def check(label, query, expected):
  equal(label, sql(query), expected)


def quote(value):
  return "'" + str(value).replace("'", "''") + "'"


houses, vendor = read('sql', 'unsoldHouses.sql'), read('sql', 'marketplaceVendor.sql')
peridot = npcItems.readTsv(os.path.join(npcItems.exportsDirectory, 'marketplaceWares.tsv'), 'utf-8')


def fresh():
  subprocess.run(['mariadb', '-uroot', '-e', 'DROP DATABASE IF EXISTS vendorTest; CREATE DATABASE vendorTest'], check=True)
  sql(itemInstancesTable.createSql() + itemInstancesTable.holderSql)
  sql(read('sql', 'housingSchema.sql'))
  sql(read('sql', 'housingCatalog.sql'))
  sql(''.join(createTable(name) for name in ('npc_types', 'spawngroup', 'spawnentry', 'spawn2', 'merchantlist')))
  rows = [(zoneId, name, version, *point) for zoneId, version, name, _, _, point in makeHousingZonesSql.housingZones if point]
  sql('CREATE TABLE zone (zoneidnumber INT NOT NULL, short_name VARCHAR(32) NOT NULL, version INT NOT NULL, safe_x FLOAT NOT NULL, safe_y FLOAT NOT NULL, safe_z FLOAT NOT NULL,'
      ' safe_heading FLOAT NOT NULL); INSERT INTO zone VALUES ' + ', '.join('(' + ', '.join(quote(value) for value in row) + ')' for row in rows) + ';')
  sql('CREATE TABLE items (id INT PRIMARY KEY, Name VARCHAR(64) NOT NULL, price INT NOT NULL, nodrop INT NOT NULL, stackable INT NOT NULL, placeable INT NOT NULL, idfile VARCHAR(30) NOT NULL,'
      " scriptfileid INT NOT NULL, lore VARCHAR(80) NOT NULL DEFAULT '', sellrate FLOAT NOT NULL DEFAULT 1, real_estate_definition_id INT NOT NULL DEFAULT 0) ENGINE=InnoDB;"
      f' INSERT INTO items ({", ".join(wareColumns)}) VALUES ' + ', '.join('(' + ', '.join(quote(row[name]) for name in wareColumns) + ')' for row in peridot) + ';'
      ' INSERT INTO items (id, Name, price, nodrop, stackable, placeable, idfile, scriptfileid, real_estate_definition_id) VALUES '
      + ', '.join(f"({item}, {quote(name)}, {price}, 1, 0, 8, '{model}', 0, {definitionId})" for item, name, price, model, definitionId in domiciles) + '; UPDATE items SET sellrate = 1.3 WHERE id = 107161;')


wares, left = generator.compose()
equal('sql/marketplaceVendor.sql is the generator\'s output', vendor == generator.renderSql(wares, left), True)

fresh()
sql(houses)
check('13 deeds, definitions and zone templates under one numbering', "SELECT COUNT(*) FROM items i JOIN real_estate_definitions d ON d.id = i.real_estate_definition_id AND d.id = i.id - 962000 JOIN real_estate_zone_templates t ON t.dz_id = d.dz_id AND t.zone_id = i.id - 970000", '13')
check('each is entered at its interior\'s safe point', 'SELECT COUNT(*) FROM real_estate_zone_templates t JOIN zone z ON z.zoneidnumber = t.zone_id AND z.version = t.zone_version WHERE t.dz_id > 90000 AND (t.zone_in_x, t.zone_in_y, t.zone_in_z, t.zone_in_heading) <> (z.safe_x, z.safe_y, z.safe_z, z.safe_heading)', '0')
check('price, caps, upkeep and segment by rooms are the Domiciles\'', "SELECT GROUP_CONCAT(DISTINCT CONCAT_WS(' ', RIGHT(i.Name, 6), i.price, d.max_items, d.max_non_real_estate_items, d.upkeep_definition_id, d.name_segment) ORDER BY i.price SEPARATOR '; ') FROM items i JOIN real_estate_definitions d ON d.id = i.real_estate_definition_id WHERE i.id > 970000",
      '1 room 5000000 300 250 24 One Room House; 3 rooms 10000000 500 300 20 Three Room House'.replace('3 rooms', ' rooms'))
check('the lore reads as Live\'s', 'SELECT lore FROM items WHERE id = 970748', 'A 3 room Teir`Dal Style Stone Domicile')
archives = {line.split('^')[1].split('.')[0]: line.split('^')[0] for line in read('content', 'onDemandPeridotModels.txt').split('\n') if '^IT' in line}
exteriors = dict(line.split('\t') for line in sql('SELECT i.idfile, z.short_name FROM items i JOIN zone z ON z.zoneidnumber = i.id - 970000 WHERE i.id > 970000').split('\n'))
equal('the client package loads each exterior and no other', sorted(archives) == sorted(exteriors), True)
equal('each exterior is the archive named as its interior, the dragon house\'s aside', [(model, interior, archives[model]) for model, interior in exteriors.items() if archives[model] != interior.replace('interior', 'exterior') + '.eqg'], [('IT20161', 'phinterior1b1', 'phexterior1d1.eqg')])
if 'already loaded' not in sql(houses, expectError=True):
  raise AssertionError('a second load of the houses was not refused')

sql(vendor)
check('one merchant', 'SELECT id, name, lastname, race, `class`, merchant_id FROM npc_types', '712032\tTobbin_Farhaven\tRare Homes and Imports\t11\t41\t712032')
check('one spawn in the neighborhood, always him', 'SELECT s.zone, s.version, e.npcID, e.chance FROM spawn2 s JOIN spawnentry e ON e.spawngroupID = s.spawngroupID', 'neighborhood\t0\t712032\t100')
check('the slots run without a gap, the houses first', 'SELECT COUNT(*), MIN(slot), MAX(slot), (SELECT GROUP_CONCAT(item ORDER BY slot) FROM merchantlist WHERE slot <= 15) FROM merchantlist WHERE merchantid = 712032',
      f"{13 + len(wares)}\t1\t{13 + len(wares)}\t970720,970739,970740,970741,970742,970743,970744,970745,970746,970747,970748,970749,970750,54999,77407")
asked = {row['id']: (row['Name'], int(row['price'])) for row in ({'id': line.split('\t')[0], 'Name': line.split('\t')[1], 'price': line.split('\t')[2]} for line in sql('SELECT i.id, i.Name, i.price FROM items i JOIN merchantlist m ON m.item = i.id AND m.slot > 15').split('\n'))}
rates = {}
for row in generator.marketplaceRows():
  rates.setdefault(row['name'].lower(), []).append(int(row['cash']) / int(row['units']))
equal('wares not at 100 platinum a Daybreak Cash of their share', [(item, name, price) for item, (name, price) in asked.items() if price != max(rates[name.lower()]) * 100000], [])
check('the shop asks a ware\'s price and no other rate', 'SELECT COUNT(*) FROM items i JOIN merchantlist m ON m.item = i.id WHERE i.sellrate <> 1', '0')
check('the houses keep their own price', 'SELECT GROUP_CONCAT(DISTINCT price ORDER BY price) FROM items WHERE id > 970000', '5000000,10000000')
gaps = generator.lacking()
equal('wares RoF2 cannot show', [item for item in asked if item in gaps], [])
equal('the packages Live names that he sells all have a script file', [name for item, (name, _) in asked.items() if name.split(' - ')[0].endswith(('Package', 'Set')) and next(row for row in peridot if row['id'] == item)['scriptfileid'] == '0'], [])


def refused(label, change, reason):
  fresh()
  if label != 'without the houses':
    sql(houses)
  sql(change)
  error = sql(vendor, expectError=True)
  if reason not in error:
    raise AssertionError(f'{label} was not refused for its reason: {error[:300]}')
  check(f'{label} is refused and leaves nothing', 'SELECT (SELECT COUNT(*) FROM npc_types WHERE id = 712032) + (SELECT COUNT(*) FROM merchantlist WHERE merchantid = 712032) + (SELECT COUNT(*) FROM spawn2)', '0')


if 'already has rows' not in sql(vendor, expectError=True):
  raise AssertionError('a second load of the vendor was not refused')
refused('without the houses', 'SELECT 1', 'load unsoldHouses.sql first')
refused('a ware with another price', 'UPDATE items SET price = 5 WHERE id = 57546', 'its price changed')
refused('a missing ware', 'DELETE FROM items WHERE id = 57546', 'not in items')
refused('a ware on another merchant\'s list', "INSERT INTO npc_types (id, name, `class`, merchant_id) VALUES (1, 'other', 41, 1); INSERT INTO merchantlist (merchantid, slot, item) VALUES (1, 1, 57546)", "another merchant's list")
fresh()
sql("DELETE FROM zone WHERE short_name = 'plhogrinteriors3b2'")
if 'has no zone row' not in sql(houses, expectError=True):
  raise AssertionError('an interior without a zone row was not refused')
subprocess.run(['mariadb', '-uroot', '-e', 'DROP DATABASE vendorTest'], check=True)
print('all marketplace vendor checks passed')
