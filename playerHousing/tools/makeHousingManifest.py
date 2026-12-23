"""Generates the housing entries of common/database/database_update_manifest_custom.cpp from the tested SQL files.

Version 1 is the item tail (sql/itemHousingTail.sql, content database); version 2 the catalog tables of sql/housingSchema.sql;
version 3 the real_estate holder of item_instances (sql/realEstateHolder.sql) and then the schema's state tables, which refer
to item_instances; version 4 Live's item housing values (sql/itemHousingAdoption.sql, content database); each version after them is
one file (files): columns or a table it adds, a value it adds to an ENUM, or a column it empties and drops, and it runs while that
is still to do. The updater reads every check before it runs the first entry, so none may wait for a table an earlier one makes: such
a change goes into that table's own file while no database but the labs' has run it. Each statement becomes its own raw string
literal (MSVC limits one literal to about 16 KB). A schema migration checks for the last table it creates, so one stopped part
way runs again (every table is IF NOT EXISTS, and the holder's statements repeat safely); version 4 runs whenever it is pending, every statement in it repeatable.

Usage: python makeHousingManifest.py   (prints the entries)
"""
import os, re

here = os.path.dirname(os.path.abspath(__file__))
catalogTables = ['real_estate_definitions', 'real_estate_definition_children', 'real_estate_costs', 'real_estate_cost_options',
                 'real_estate_cost_items', 'real_estate_regions', 'real_estate_zone_templates',
                 'real_estate_neighborhood_words',
                 'real_estate_npc_items', 'real_estate_npc_item_actions', 'real_estate_auras']


def statements(sql):
  lines = [line for line in sql.splitlines() if not line.startswith('--')]
  return [s.strip().rstrip(';') + ';' for s in '\n'.join(lines).split(';\n') if s.strip()]


def tableStatements(sql):
  byTable = {}
  for statement in statements(sql):
    name = re.match(r'CREATE TABLE IF NOT EXISTS `(\w+)`', statement)
    if not name:
      raise ValueError(f'unexpected statement in the schema: {statement[:60]}')
    byTable[name.group(1)] = statement.rstrip(';').rstrip() + ';'
  return byTable


def literal(statement):
  if len(statement) > 16000:
    raise ValueError(f'a statement of {len(statement)} characters exceeds one literal')
  if ')"' in statement:
    raise ValueError('a statement contains the raw string terminator')
  return 'R"(' + statement + '\n)"'


def entry(version, description, check, condition, pieces, content, match=''):
  body = '\n'.join('\t\t\t' + literal(p) for p in pieces)
  return (f'\tManifestEntry{{\n\t\t.version = {version},\n\t\t.description = "{description}",\n\t\t.check = "{check}",\n'
          f'\t\t.condition = "{condition}",\n\t\t.match = "{match}",\n\t\t.sql =\n{body},\n\t\t.content_schema_update = {content},\n\t}},\n')


def lacksColumn(table, column):
  return f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'empty', ''


def lacksTable(table):
  return f"SHOW TABLES LIKE '{table}'", 'empty', ''


def lacksValue(table, column, value):
  return f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'missing', f"'{value}'"


def holdsColumn(table, column):
  return f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'not_empty', ''


# (description, SQL file, when it runs, content database), the versions after 4 in order. A column file's check names the first column
# it adds; the forage file's reads the table it alters last.
files = [
  ('2026_10_20_zone_header_columns', 'zoneHeaderColumns.sql', lacksColumn('zone', 'ceiling'), 'true'),
  ('2026_10_23_doors_real_estate_door_id', 'doorColumns.sql', lacksColumn('doors', 'real_estate_door_id'), 'true'),
  ('2026_10_23_safe_return_property_id', 'safeReturnColumns.sql', lacksColumn('character_instance_safereturns', 'property_id'), 'false'),
  ('2026_10_23_character_tribute_trophy_columns', 'characterTributeColumns.sql', lacksColumn('character_tribute', 'kind'), 'false'),
  ('2026_10_23_character_data_trophy_columns', 'characterDataColumns.sql', lacksColumn('character_data', 'trophy_tribute_active'), 'false'),
  ('2026_10_23_guild_members_trophy_column', 'guildMembersColumns.sql', lacksColumn('guild_members', 'trophy_tribute_enable'), 'false'),
  ('2026_10_23_guild_tributes_trophy_columns', 'guildTributesColumns.sql', lacksColumn('guild_tributes', 'trophy_id_1'), 'false'),
  ('2026_10_24_eq_str', 'eqStr.sql', lacksTable('eq_str'), 'false'),
  ('2026_12_13_real_estate_item_actions', 'realEstateItemActions.sql', lacksTable('real_estate_item_actions'), 'true'),
  ('2026_11_30_item_instances_reissued', 'reissuedRetirement.sql', lacksValue('item_instances', 'retirement_state', 'reissued'), 'false'),
  ('2026_12_05_item_instances_open_container', 'openContainerHolder.sql', lacksValue('item_instances', 'holder_type', 'open_container'), 'false'),
  ('2026_12_10_tradeskill_recipe_containers', 'recipeContainers.sql', holdsColumn('tradeskill_recipe_entries', 'iscontainer'), 'true'),
  ('2026_12_20_zone_new_engine_zone', 'zoneNewEngineColumn.sql', lacksColumn('zone', 'new_engine_zone'), 'true'),
  ('2026_12_21_tribute_levels_tier', 'tributeTierColumn.sql', lacksColumn('tribute_levels', 'tier'), 'true'),
  ('2026_12_22_npc_item_action_behavior', 'npcItemActionBehavior.sql', lacksColumn('real_estate_npc_item_actions', 'behavior'), 'true'),
  ('2026_12_22_real_estate_training_dummy_levels', 'trainingDummyLevels.sql', lacksTable('real_estate_training_dummy_levels'), 'true'),
  ('2026_12_22_forage_fishing_version', 'forageVersionColumns.sql', lacksColumn('fishing', 'version'), 'true'),
  ('2026_12_22_real_estate_npc_item_behavior_ends', 'npcItemBehaviorEnds.sql', lacksTable('real_estate_npc_item_behavior_ends'), 'true'),
]


def refuseSkippedMigrations(entries):
  """The updater reads every check before it runs anything, so on a fresh database an entry waiting for a table an earlier entry makes is skipped."""
  made = {}
  for version, _, (check, condition, _), pieces, _ in entries:
    table = re.search(r"(?:FROM `|LIKE ')(\w+)", check).group(1)
    if condition in ('not_empty', 'contains') and table in made:
      raise ValueError(f'version {version} runs only when {table} is there, which version {made[table]} makes; a fresh database would skip it')
    for piece in pieces:
      made.update((name, version) for name in re.findall(r'CREATE TABLE IF NOT EXISTS `(\w+)`', piece))


itemTail = statements(open(os.path.join(here, '..', 'sql', 'itemHousingTail.sql')).read())
itemAdoption = statements(open(os.path.join(here, '..', 'sql', 'itemHousingAdoption.sql')).read())
realEstateHolder = statements(open(os.path.join(here, '..', 'sql', 'realEstateHolder.sql')).read())
schema = tableStatements(open(os.path.join(here, '..', 'sql', 'housingSchema.sql')).read())
stateTables = [t for t in schema if t not in catalogTables]
if set(catalogTables) - set(schema):
  raise ValueError(f'catalog tables missing from the schema: {set(catalogTables) - set(schema)}')
entries = [
  (1, '2026_09_26_items_housing_tail', holdsColumn('items', 'UNK224'), itemTail, 'true'),
  (2, '2026_09_26_real_estate_catalog', lacksTable(catalogTables[-1]), [schema[t] for t in catalogTables], 'true'),
  (3, '2026_09_26_real_estate_state', lacksTable(stateTables[-1]), realEstateHolder + [schema[t] for t in stateTables], 'false'),
  (4, '2026_10_19_items_housing_live_values', ("SHOW TABLES LIKE 'items'", 'not_empty', ''), itemAdoption, 'true'),
]
for version, (description, file, runsWhen, content) in enumerate(files, 5):
  entries.append((version, description, runsWhen, statements(open(os.path.join(here, '..', 'sql', file)).read()), content))
refuseSkippedMigrations(entries)
print(''.join(entry(version, description, check, condition, pieces, content, match)
              for version, description, (check, condition, match), pieces, content in entries), end='')
