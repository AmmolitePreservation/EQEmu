"""Tests sql/loyaltyMerchant.sql against a local MariaDB: EQEmu's npc_types, npc_types_tint, spawngroup, spawnentry, spawn2 and
merchantlist as Peridot defines them (the schema export) and an items table holding the wares as Peridot has them. The content
loads once: the merchant, his spawn, his wares in Live's order at ten platinum a crown; a second run, a missing ware, a tradable
one and one on another merchant's list are refused whole.

Usage: python testLoyaltyMerchantSql.py <schema json> <loyaltyMerchant.sql> <loyaltyWares.tsv> <loyaltyMerchantWares.tsv>   (a local
MariaDB with a `peq` database, root without a password)
"""
import csv, json, re, subprocess, sys

schemaPath, contentPath, peridotWaresPath, liveWaresPath = sys.argv[1:5]
schema = json.load(open(schemaPath))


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
  return f"DROP TABLE IF EXISTS `{name}`; CREATE TABLE `{name}` ({', '.join(definition(c) for c in columns)}, PRIMARY KEY ({', '.join(f'`{k}`' for k in keys)})) ENGINE=InnoDB;"


def sql(text, expectError=False):
  result = subprocess.run(['mariadb', '-uroot', '-N', 'peq'], input=text, capture_output=True, text=True)
  if (result.returncode != 0) != expectError:
    raise RuntimeError(f'unexpected result ({result.returncode}): {result.stderr[:500]}')
  return result.stderr if expectError else result.stdout.strip()


def check(label, query, expected):
  got = sql(query)
  if got != expected:
    raise AssertionError(f'{label}: expected {expected!r}, got {got!r}')
  print(f'{label}: {got!r}')


def rows(path):
  with open(path, encoding='utf-8', newline='') as file:
    return list(csv.DictReader(file, delimiter='\t', quoting=csv.QUOTE_NONE))


wares = rows(peridotWaresPath)
crowns = {row['item']: int(row['crowns']) for row in rows(liveWaresPath)}
content = open(contentPath, encoding='utf-8').read()


def fresh():
  sql(''.join(createTable(name) for name in ('npc_types', 'npc_types_tint', 'spawngroup', 'spawnentry', 'spawn2', 'merchantlist')))
  columns = list(wares[0])
  sql('DROP TABLE IF EXISTS items; CREATE TABLE items (' + ', '.join(f'`{name}` VARCHAR(80) NOT NULL' if name in ('Name', 'merchants') else f'`{name}` BIGINT NOT NULL' for name in columns)
      + ') ENGINE=InnoDB; INSERT INTO items VALUES ' + ', '.join('(' + ', '.join("'" + row[name].replace("'", "''") + "'" for name in columns) + ')' for row in wares) + ';')


fresh()
sql(content)
sold = sql('SELECT item FROM merchantlist WHERE merchantid = 712024 ORDER BY slot').split('\n')
check('one merchant of the ordinary class', 'SELECT id, name, lastname, `class`, merchant_id FROM npc_types', '712024\tPagus_Nonad\tNew Tanaan Tax Authority\t41\t712024')
check('one spawn in the neighborhood, always him', "SELECT s.zone, e.npcID, e.chance, COUNT(*) FROM spawn2 s JOIN spawnentry e ON e.spawngroupID = s.spawngroupID GROUP BY s.zone, e.npcID, e.chance", 'neighborhood\t712024\t100\t1')
assert [item for item in crowns if item in set(sold)] == sold, 'the wares are not in Live\'s order'
print(f"{len(sold)} wares in Live's order")
prices = dict(line.split('\t') for line in sql('SELECT id, price FROM items WHERE id IN (' + ', '.join(sold) + ')').split('\n'))
wrong = [(item, prices[item], crowns[item]) for item in sold if int(prices[item]) != crowns[item] * 10000]
assert not wrong, f'wares not at ten platinum a crown: {wrong}'
print('every ware costs ten platinum a crown')
error = sql(content, expectError=True)
assert 'already has rows' in error, f'a second run was not refused: {error[:300]}'
fresh()
sql(f'DELETE FROM items WHERE id = {sold[0]}')
error = sql(content, expectError=True)
assert 'is not in items' in error, f'a missing ware was not refused: {error[:300]}'
fresh()
sql(f'UPDATE items SET nodrop = 1 WHERE id = {sold[0]}')
error = sql(content, expectError=True)
assert 'tradable or has a price' in error, f'a tradable ware was not refused: {error[:300]}'
check('a refused load leaves nothing', 'SELECT (SELECT COUNT(*) FROM npc_types) + (SELECT COUNT(*) FROM merchantlist) + (SELECT COUNT(*) FROM spawn2)', '0')
print('all loyalty merchant SQL checks passed')
