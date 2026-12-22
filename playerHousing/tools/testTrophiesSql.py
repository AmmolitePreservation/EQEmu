"""Tests sql/trophies.sql against a local MariaDB: EQEmu's items, tributes and tribute_levels as Peridot defines them (the schema
export) after the tier migration, with the tier items Peridot is recorded to hold as copies of its template item. The content
loads once, every benefit and tier lands, the new tier items carry their own values over the template's, a second run changes
nothing, and a missing or unexpected tier item stops the load.

Usage: python testTrophiesSql.py <schema json> <template item tsv> <sql folder> <trophyTierItems.tsv>   (a local MariaDB with a
`peq` database, root without a password; the template tsv is Peridot's row of item 52999 with a header)
"""
import csv, json, os, re, subprocess, sys

schemaPath, templatePath, sqlFolder, heldPath = sys.argv[1:5]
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


def value(text):
  return 'NULL' if text == 'NULL' else "'" + text.replace('\\', '\\\\').replace("'", "''") + "'"


def fresh():
  sql(createTable('items') + createTable('tributes') + createTable('tribute_levels'))
  if 'tier' not in {column['Field'] for column in schema['tribute_levels']}:
    sql(open(os.path.join(sqlFolder, 'tributeTierColumn.sql'), encoding='utf-8').read())
  with open(templatePath, encoding='latin-1', newline='') as file:
    names, template = list(csv.reader(file, delimiter='\t', quoting=csv.QUOTE_NONE))
  sql(f"SET NAMES latin1; INSERT INTO items ({', '.join(f'`{name}`' for name in names)}) VALUES ({', '.join(value(text) for text in template)});")
  with open(heldPath, encoding='latin-1', newline='') as file:
    held = [row for row in csv.DictReader(file, delimiter='\t', quoting=csv.QUOTE_NONE) if row['id'] != '52999']
  for row in held:
    sql(f"CREATE TEMPORARY TABLE copied AS SELECT * FROM items WHERE id = 52999; UPDATE copied SET id = {row['id']}, `Name` = {value(row['Name'])}; INSERT INTO items SELECT * FROM copied;")
  return len(held) + 1


heldCount = fresh()
content = open(os.path.join(sqlFolder, 'trophies.sql'), encoding='utf-8').read()
sql(content)
check('106 trophies, 2 of them guild', 'SELECT COUNT(*), SUM(isguild) FROM tributes', '106\t2')
check('201 tiers', 'SELECT COUNT(*) FROM tribute_levels', '201')
check('151 new tier items beside the held ones', 'SELECT COUNT(*) FROM items', str(heldCount + 151))
check('every tier names an item', 'SELECT COUNT(*) FROM tribute_levels l LEFT JOIN items i ON i.id = l.item_id WHERE i.id IS NULL', '0')
check("each trophy's tier count is the client's", 'SELECT COUNT(*) FROM tributes t WHERE t.`unknown` <> (SELECT COUNT(*) FROM tribute_levels l WHERE l.tribute_id = t.id)', '0')
check('tiers run from 0 without a gap', 'SELECT COUNT(*) FROM (SELECT tribute_id FROM tribute_levels GROUP BY tribute_id HAVING MIN(tier) <> 0 OR MAX(tier) + 1 <> COUNT(*)) broken', '0')
check("the first tier of Severilous's essence", 'SELECT t.name, l.level, l.cost, i.hp, i.mana, i.endur FROM tributes t JOIN tribute_levels l ON l.tribute_id = t.id JOIN items i ON i.id = l.item_id WHERE t.id = 100 AND l.tier = 0',
      'Essence of Severilous\t10\t1\t10\t10\t10')
check('the brewer trophies cost less as they improve', 'SELECT GROUP_CONCAT(l.cost ORDER BY l.tribute_id) FROM tribute_levels l WHERE l.tribute_id BETWEEN 314 AND 320', '6,5,4,3,2,1,0')
check("the beginner brewer's modifier", 'SELECT i.skillmodtype, i.skillmodvalue, i.skillmodmax, i.hp FROM tribute_levels l JOIN items i ON i.id = l.item_id WHERE l.tribute_id = 314', '65\t1\t3\t0')
error = sql(content, expectError=True)
assert 'a trophy benefit is already in tributes' in error, f'a second run was not refused by the guard: {error[:300]}'
check('a second run is refused and changes nothing', 'SELECT COUNT(*) FROM tribute_levels', '201')
fresh()
sql('DELETE FROM items WHERE id = 52999')
error = sql(content, expectError=True)
assert 'recorded to hold is missing' in error, f'a missing held item was not refused: {error[:300]}'
fresh()
sql("CREATE TEMPORARY TABLE copied AS SELECT * FROM items WHERE id = 52999; UPDATE copied SET id = 52991; INSERT INTO items SELECT * FROM copied;")
error = sql(content, expectError=True)
assert 'recorded to lack is there' in error, f'an unexpected tier item was not refused: {error[:300]}'
check('a refused load leaves nothing behind', 'SELECT COUNT(*) FROM tributes', '0')
print('all trophy SQL checks passed')
