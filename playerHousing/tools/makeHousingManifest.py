"""Generates the housing entries of common/database/database_update_manifest_custom.cpp from the tested SQL files.

Version 1 is the item tail (sql/itemHousingTail.sql, content database); version 2 the catalog tables of sql/housingSchema.sql;
version 3 the real_estate holder of item_instances (sql/realEstateHolder.sql) and then the schema's state tables, which refer
to item_instances; version 4 Live's item housing values (sql/itemHousingAdoption.sql, content database); each
version after them adds columns to one EQEmu table (columnFiles: the zone header fields RoF2 reads, the doors' RealEstateDoorID,
the safe return's property, the trophy tribute columns) and runs while the table lacks the first column it adds; a table file
creates one table; an enum file adds a value to a column's ENUM and runs while the column's type lacks it; a conversion file moves
data out of a column and drops it, and runs while the column is there; a table conversion file moves a table's rows
into another and drops it, and runs while the table is there; a column type file retypes a column and runs while the
column still has its old type. Each statement becomes its own raw string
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


# (version, description, SQL file, the table, the first column the file adds, content database)
columnFiles = [
  (5, '2026_10_20_zone_header_columns', 'zoneHeaderColumns.sql', 'zone', 'ceiling', 'true'),
  (6, '2026_10_23_doors_real_estate_door_id', 'doorColumns.sql', 'doors', 'real_estate_door_id', 'true'),
  (7, '2026_10_23_safe_return_property_id', 'safeReturnColumns.sql', 'character_instance_safereturns', 'property_id', 'false'),
  (8, '2026_10_23_character_tribute_trophy_columns', 'characterTributeColumns.sql', 'character_tribute', 'kind', 'false'),
  (9, '2026_10_23_character_data_trophy_columns', 'characterDataColumns.sql', 'character_data', 'trophy_tribute_active', 'false'),
  (10, '2026_10_23_guild_members_trophy_column', 'guildMembersColumns.sql', 'guild_members', 'trophy_tribute_enable', 'false'),
  (11, '2026_10_23_guild_tributes_trophy_columns', 'guildTributesColumns.sql', 'guild_tributes', 'trophy_id_1', 'false'),
]
# (version, description, SQL file, the table it creates, content database)
tableFiles = [
  (12, '2026_10_24_eq_str', 'eqStr.sql', 'eq_str', 'false'),
  (13, '2026_11_29_real_estate_item_spells', 'realEstateItemSpells.sql', 'real_estate_item_spells', 'true'),
]
# (version, description, SQL file, the table, the ENUM column, the value the file adds, content database)
enumFiles = [
  (14, '2026_11_30_item_instances_reissued', 'reissuedRetirement.sql', 'item_instances', 'retirement_state', 'reissued', 'false'),
  (15, '2026_12_05_item_instances_open_container', 'openContainerHolder.sql', 'item_instances', 'holder_type', 'open_container', 'false'),
]
# (version, description, SQL file, the table, the column the file empties and drops, content database)
conversionFiles = [
  (16, '2026_12_10_tradeskill_recipe_containers', 'recipeContainers.sql', 'tradeskill_recipe_entries', 'iscontainer', 'true'),
]
# (version, description, SQL file, the table the file empties into another and drops, content database)
tableConversionFiles = [
  (17, '2026_12_13_real_estate_item_actions', 'realEstateItemActions.sql', 'real_estate_item_spells', 'true'),
]
# (version, description, SQL file, the table, the column the file retypes, the type it replaces, content database)
columnTypeFiles = [
  (18, '2026_12_13_real_estate_properties_name_width', 'propertyNameWidth.sql', 'real_estate_properties', 'name', 'varchar(64)', 'false'),
]
# As columnFiles; a second list so the entries stay in version order.
laterColumnFiles = [
  (19, '2026_12_20_zone_new_engine_zone', 'zoneNewEngineColumn.sql', 'zone', 'new_engine_zone', 'true'),
  (20, '2026_12_21_tribute_levels_tier', 'tributeTierColumn.sql', 'tribute_levels', 'tier', 'true'),
  (21, '2026_12_22_npc_item_action_behavior', 'npcItemActionBehavior.sql', 'real_estate_npc_item_actions', 'behavior', 'true'),
]

# As tableFiles; a second list so the entries stay in version order.
laterTableFiles = [
  (22, '2026_12_22_real_estate_training_dummy_levels', 'trainingDummyLevels.sql', 'real_estate_training_dummy_levels', 'true'),
]
# As columnFiles; a third list so the entries stay in version order. The check reads the table the file alters last.
lastColumnFiles = [
  (23, '2026_12_22_forage_fishing_version', 'forageVersionColumns.sql', 'fishing', 'version', 'true'),
]
# As tableFiles; a third list so the entries stay in version order.
lastTableFiles = [
  (24, '2026_12_22_real_estate_npc_item_behavior_ends', 'npcItemBehaviorEnds.sql', 'real_estate_npc_item_behavior_ends', 'true'),
]

itemTail = statements(open(os.path.join(here, '..', 'sql', 'itemHousingTail.sql')).read())
itemAdoption = statements(open(os.path.join(here, '..', 'sql', 'itemHousingAdoption.sql')).read())
realEstateHolder = statements(open(os.path.join(here, '..', 'sql', 'realEstateHolder.sql')).read())
schema = tableStatements(open(os.path.join(here, '..', 'sql', 'housingSchema.sql')).read())
stateTables = [t for t in schema if t not in catalogTables]
if set(catalogTables) - set(schema):
  raise ValueError(f'catalog tables missing from the schema: {set(catalogTables) - set(schema)}')
print(entry(1, '2026_09_26_items_housing_tail', "SHOW COLUMNS FROM `items` LIKE 'UNK224'", 'not_empty', itemTail, 'true')
      + entry(2, '2026_09_26_real_estate_catalog', f"SHOW TABLES LIKE '{catalogTables[-1]}'", 'empty', [schema[t] for t in catalogTables], 'true')
      + entry(3, '2026_09_26_real_estate_state', f"SHOW TABLES LIKE '{stateTables[-1]}'", 'empty', realEstateHolder + [schema[t] for t in stateTables], 'false')
      + entry(4, '2026_10_19_items_housing_live_values', "SHOW TABLES LIKE 'items'", 'not_empty', itemAdoption, 'true')
      + ''.join(entry(version, description, f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'empty',
                      statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, column, content in columnFiles)
      + ''.join(entry(version, description, f"SHOW TABLES LIKE '{table}'", 'empty', statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, content in tableFiles)
      + ''.join(entry(version, description, f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'missing',
                      statements(open(os.path.join(here, '..', 'sql', file)).read()), content, f"'{value}'")
                for version, description, file, table, column, value, content in enumFiles)
      + ''.join(entry(version, description, f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'not_empty',
                      statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, column, content in conversionFiles)
      + ''.join(entry(version, description, f"SHOW TABLES LIKE '{table}'", 'not_empty',
                      statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, content in tableConversionFiles)
      + ''.join(entry(version, description, f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'contains',
                      statements(open(os.path.join(here, '..', 'sql', file)).read()), content, oldType)
                for version, description, file, table, column, oldType, content in columnTypeFiles)
      + ''.join(entry(version, description, f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'empty',
                      statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, column, content in laterColumnFiles)
      + ''.join(entry(version, description, f"SHOW TABLES LIKE '{table}'", 'empty', statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, content in laterTableFiles)
      + ''.join(entry(version, description, f"SHOW COLUMNS FROM `{table}` LIKE '{column}'", 'empty',
                      statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, column, content in lastColumnFiles)
      + ''.join(entry(version, description, f"SHOW TABLES LIKE '{table}'", 'empty', statements(open(os.path.join(here, '..', 'sql', file)).read()), content)
                for version, description, file, table, content in lastTableFiles), end='')
