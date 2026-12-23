"""Tests makeHousingDoorsSql.py on its data: regeneration, the RealEstateDoorID rows and values, Live's front doors per zone, the Palatial hall's interior doors, the SQL's guards and gate update, and each door rule refusing a bad input.

Usage: python testHousingDoors.py --live <livedumps clone>
"""
import argparse, copy, os, subprocess, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import makeHousingDoorsSql as generator

sqlPath = os.path.join(here, '..', 'sql', 'housingDoors.sql')
parser = argparse.ArgumentParser(description='Test makeHousingDoorsSql.py.')
parser.add_argument('--live', required=True, help='a livedumps clone')
liveClone = parser.parse_args().live


def check(label, actual, expected):
  if actual != expected:
    raise AssertionError(f'{label}: expected {expected!r}, got {actual!r}')
  print(f'{label}: {actual!r}')


def expectRaises(label, action, fragment):
  try:
    action()
  except ValueError as error:
    if fragment not in str(error):
      raise AssertionError(f'{label}: raised {error!r}, which lacks {fragment!r}')
    print(f'{label}: raises ({error})')
    return
  raise AssertionError(f'{label}: did not raise')


committed = open(sqlPath).read()
subprocess.run([sys.executable, os.path.join(here, 'makeHousingDoorsSql.py'), '--live', liveClone], capture_output=True, text=True, check=True)
check('the committed SQL equals a fresh generation', open(sqlPath).read() == committed, True)

liveDoors, lotIDs, doorRows, mapRows, added, changed = generator.generate(liveClone)
lotSquares = generator.readLotSquares()

neighborhoodRows = [row for row in mapRows if row[:2] == (712, 0)]
check('door map rows: 73 lot squares, 4 guild squares, the portal, the Guild Lobby gate, 25 front doors', len(mapRows), 104)
check('neighborhood and Guild Lobby map rows', len(neighborhoodRows) + sum(row[:2] == (344, 1) for row in mapRows), 79)
check('lot squares 1-73 map to plots 101-173', [row[3] for row in neighborhoodRows if row[2] <= 73], list(range(101, 174)))
check('guild squares map to plots 187-190', [(row[2], row[3]) for row in neighborhoodRows if 200 <= row[2] <= 255], [(226, 187), (227, 188), (228, 189), (229, 190)])
check('the void portal opens the neighborhood list', [row for row in neighborhoodRows if row[2] == 130], [(712, 0, 130, 1)])
check("the Guild Lobby gate opens the neighborhood list, in the lobby's version 1", [row for row in mapRows if row[0] == 344], [(344, 1, 38, 1)])
check('front doors map to 0', sorted(row for row in mapRows if row[3] == 0),
      [(345, 2, 3, 0), (714, 0, 1, 0), (715, 0, 1, 0), (716, 0, 1, 0), (717, 0, 1, 0), (718, 0, 1, 0), (719, 0, 1, 0), (720, 0, 1, 0), (723, 0, 1, 0),
       (737, 0, 1, 0), (738, 0, 2, 0)] + [(zoneID, 0, 1, 0) for zoneID in range(739, 751)] + [(751, 0, 2, 0), (766, 0, 1, 0)])

fronts = {(row['zone'], row['version']): (row['doorID'], row['name'], row['type'], row['x'], row['y'], row['z'], row['heading'], row['size'])
          for row in doorRows if row['type'] == 161 and row['zone'] not in generator.derivedFrontDoors}
check("front doors at Live's positions", fronts, {
  ('phinterior3a1', 0): (1, 'OBJ_DOOR_PLHA', 161, 0.0, -19.2559, 0.0, 128.0, 100),
  ('phinterior3a2', 0): (1, 'OBJ_DOOR_PLHA', 161, 0.0, -19.2559, 0.0, 128.0, 100),
  ('phinterior3a3', 0): (1, 'OBJ_DOOR_PLHA', 161, 0.0, -19.2559, 0.0, 128.0, 100),
  ('phinterior1a1', 0): (1, 'OBJ_DOOR_PLHA', 161, 0.0, -19.3599, 0.0, 128.0, 100),
  ('phinterior1a2', 0): (1, 'OBJ_DOOR_PLHA', 161, 0.0, -19.3599, 0.0, 128.0, 100),
  ('phinterior1a3', 0): (1, 'OBJ_DOOR_PLHA', 161, 0.0, -19.3599, 0.0, 128.0, 100),
  ('phinterior1d1', 0): (1, 'OBJ_PH1D1_DOOR', 161, 0.0, -19.3599, 0.0, 128.0, 100),
  ('phinteriortree', 0): (1, 'OBJ_EVANTIL_PLYRHOUSE_DOOR', 161, -0.00308799, -5.42191, -0.173446, 128.0, 100),
  ('guildhall3', 0): (2, 'GUILDHALL_DOOR_SWITCH', 161, 265.698, 1.95192, -0.683093, 384.0, 100),
  ('guildhallsml', 0): (2, 'OBJ_GUILDHALL_SML_DOOR', 161, 265.698, 1.95192, -0.683093, 384.0, 100),
  ('guildhalllrg', 0): (1, 'OBJ_FRONTENTRANCE', 161, 88.0, 0.699999, 8.23681, 384.0, 100),
  ('guildhall', 2): (3, 'OBJ_GUILD_DOOR', 161, -3.4, -162.899, 6.9, 128.0, 100),
})
derived = {row['zone']: (row['doorID'], row['name'], row['type'], row['x'], row['y'], row['z'], row['heading'], row['size'])
           for row in doorRows if row['zone'] in generator.derivedFrontDoors}
check('front doors of the 13 interiors Live never sold', (len(derived), derived['phinterior1b1'], derived['plhogrinteriors3b1'], derived['plhdkeinteriors3a3']),
      (13, (1, 'OBJ_PINTERIOR1B_DOOR', 161, -15.0, -19.35, 0.07, 128.0, 100), (1, 'OBJ_DOORB', 161, -0.55, -7.24, 2.95, 128.0, 100),
       (1, 'OBJ_DARKELF_DOOR', 161, 0.0, -8.04, 0.06, 128.0, 95)))
interiorDoors = [row for row in doorRows if row['zone'] == 'guildhalllrg' and row['type'] != 161]
check('the Palatial hall has 26 interior doors, ids 2-27, all OBJ_INTDOOR of type 27',
      (len(interiorDoors), [row['doorID'] for row in interiorDoors], {(row['name'], row['type']) for row in interiorDoors}),
      (26, list(range(2, 28)), {('OBJ_INTDOOR', 27)}))
check("interior door 14 at Live's position", next((row['x'], row['y'], row['z'], row['heading']) for row in interiorDoors if row['doorID'] == 14), (-115.57, 3.31411, 21.0, 128.0))
check('door rows: 25 front doors and 26 interior doors', len(doorRows), 51)
check('no door row in a zone RoF2 lacks', sorted({row['zone'] for row in doorRows} & generator.zonesRoF2Lacks), [])
check('every door row is closed and does not remain open', {(row['state'], row['defaultState'], row['remainOpen']) for row in doorRows}, {(0, 0, 0)})
check("Live's -1 on the three-room interiors' doors is written as 0", sorted((row['zone'], row['realEstateDoorID']) for row in doorRows if row['realEstateDoorID'] != 0),
      [('phinterior3a1', -1), ('phinterior3a2', -1), ('phinterior3a3', -1)])

sql = open(sqlPath).read()
updates = [line.strip() for line in sql.splitlines() if line.lstrip().startswith('UPDATE')]
check('the gate update sets its open type and RealEstateDoorID at version 1', [line for line in updates if "'guildlobby'" in line],
      ["UPDATE doors SET opentype = 159, real_estate_door_id = 1 WHERE zone = 'guildlobby' AND version = 1 AND doorid = 38;"])
mapUpdates = [line for line in updates if 'real_estate_door_id' in line]
check('one RealEstateDoorID update per neighborhood square and the portal, and the gate', (len([line for line in mapUpdates if "'neighborhood'" in line]), len(mapUpdates)), (78, 79))
check("the portal moves to Live's position and takes its RealEstateDoorID; a guild square takes its plot",
      ("UPDATE doors SET pos_x = 1955.43, pos_y = -2900.76, pos_z = 3.24432, heading = 359.0, real_estate_door_id = 1 WHERE zone = 'neighborhood' AND version = 0 AND doorid = 130;" in updates,
       "UPDATE doors SET real_estate_door_id = 187 WHERE zone = 'neighborhood' AND version = 0 AND doorid = 226;" in updates), (True, True))
check("the SQL requires the portal as a closed void portal anywhere and the gate at Live's position in version 1",
      ("doorid = 130 AND name = 'OBJ_VOIDPORTAL'\n      AND opentype = 159 AND doorisopen = 0 AND invert_state = 0) THEN" in sql,
       "zone = 'guildlobby' AND version = 1 AND doorid = 38 AND name = 'OBJ_IRONGATESWITCH'\n      AND doorisopen = 0 AND invert_state = 0 AND ABS(pos_x - (293.331)) <= 1.0" in sql), (True, True))
check('the SQL refuses doors that already carry a RealEstateDoorID', "IF EXISTS (SELECT 1 FROM doors WHERE real_estate_door_id <> 0) THEN" in sql, True)
check('every door row is inserted with RealEstateDoorID 0', sql.count("`content_flags_disabled`, 0 FROM doors WHERE id = templateId;"), 51)
check('one insert per door row and per added decoration', sql.count('INSERT INTO doors '), 91)
check('the 345 version 2 door row', "SELECT 3, 'guildhall', 2, 'OBJ_GUILD_DOOR', -162.899, -3.4, 6.9, 128.0, 161," in sql, True)
check('every door row and added decoration is written closed and uninverted', sql.count(", 0, `door_param`,") == 91 and sql.count('`dest_heading`, 0, `incline`') == 91, True)

check("Live's neighborhood decorations PEQ lacks: 40, ids 199-225 and 230-242", [row['doorID'] for row in added], list(range(199, 226)) + list(range(230, 243)))
check('each added decoration is of open type 0 or 55', {row['type'] for row in added}, {0, 55})
check("decoration 199 at Live's values", next((row['name'], row['type'], row['x'], row['y'], row['z'], row['heading'], row['size']) for row in added if row['doorID'] == 199),
      ('IT20129', 55, 2120.21, -2801.67, 0.229999, 502.0, 135))
check("the decorations PEQ holds otherwise than Live: 153 and 181 moved, 182 and 183 other models", [(peq['id'], peq['name'], live['name']) for peq, live in changed],
      [(153, 'IT20028', 'IT20028'), (181, 'IT11618', 'IT11618'), (182, 'IT11679', 'IT11059'), (183, 'IT11679', 'IT11073')])
check('each added decoration copies a PEQ decoration', sql.count('FROM doors WHERE id = decorationTemplateId;'), 40)
check("decoration 182 takes Live's model, place, heading and size",
      "UPDATE doors SET name = 'IT11059', opentype = 55, pos_x = 2080.84, pos_y = -2845.39, pos_z = 4.62999, heading = 181.0, size = 150 WHERE zone = 'neighborhood' AND version = 0 AND doorid = 182;" in updates, True)
check('the SQL refuses a taken decoration id and decorations not as PEQ ships them',
      ("a door id of Live''s neighborhood decorations is taken; load guildBorderDoors.sql first" in sql, "that differ from Live''s are not as PEQ ships them" in sql), (True, True))
peqDoors = generator.readPeqNeighborhoodDoors()
strayDecoration = {**peqDoors, 250: dict(peqDoors[143], id=250)}
expectRaises("a PEQ decoration Live lacks", lambda: generator.neighborhoodDecorations(liveDoors, strayDecoration), 'are not among')

good = next(row for row in doorRows if row['zone'] == 'phinterior1a1')
variant = lambda **changes: [dict(good, **changes)]
generator.checkDoorRules(variant())
expectRaises('door id 256', lambda: generator.checkDoorRules(variant(doorID=256)), 'door id outside 0-255')
expectRaises('door id -1', lambda: generator.checkDoorRules(variant(doorID=-1)), 'door id outside 0-255')
generator.checkDoorRules([dict(good, doorID=i % 256, version=i // 256) for i in range(500)])
expectRaises('501 doors in one zone version', lambda: generator.checkDoorRules([dict(good, doorID=i % 256, name=f'OBJ_DOOR_{i}') for i in range(501)]), 'more than 500')
expectRaises('two doors with one id', lambda: generator.checkDoorRules(variant() + variant()), 'share a (zone, version, door id)')
expectRaises('a three-character name', lambda: generator.checkDoorRules(variant(name='OBJ')), 'upper case and longer than 3')
expectRaises('a lower case name', lambda: generator.checkDoorRules(variant(name='OBJ_door_plhA')), 'upper case and longer than 3')
for doorType in (159, 160, 161):
  expectRaises(f'type {doorType} with state 1', lambda: generator.checkDoorRules(variant(type=doorType, state=1)), 'not 0')
  expectRaises(f'type {doorType} with default state 1', lambda: generator.checkDoorRules(variant(type=doorType, defaultState=1)), 'not 0')
generator.checkDoorRules(variant(type=27, state=1))
expectRaises('a door that remains open', lambda: generator.checkDoorRules(variant(remainOpen=1)), 'remains open')
expectRaises('a heading of 512', lambda: generator.checkDoorRules(variant(heading=512.0)), 'outside [0, 512)')


def withLiveChange(key, **fields):
  changed = copy.deepcopy(liveDoors)
  changed[key]['fields'].update(fields)
  return changed


expectRaises("a lot square whose RealEstateDoorID is not its id plus 100", lambda: generator.realEstateDoorRows(withLiveChange(('neighborhood', 5), realEstateDoorID=999), lotSquares, doorRows), 'RealEstateDoorID 999')
expectRaises("a guild square mapped to the wrong plot", lambda: generator.realEstateDoorRows(withLiveChange(('neighborhood', 227), realEstateDoorID=187), lotSquares, doorRows), 'RealEstateDoorID 187')
expectRaises("the portal not mapped to 1", lambda: generator.realEstateDoorRows(withLiveChange(('neighborhood', 130), realEstateDoorID=0), lotSquares, doorRows), 'RealEstateDoorID 0')
expectRaises("the gate not mapped to 1", lambda: generator.realEstateDoorRows(withLiveChange(('guildlobby', 38), realEstateDoorID=0), lotSquares, doorRows), 'RealEstateDoorID 0')
badFront = [dict(row, realEstateDoorID=5) if row['zone'] == 'guildhall' else row for row in doorRows]
expectRaises("a front door not mapped to 0", lambda: generator.realEstateDoorRows(liveDoors, lotSquares, badFront), 'RealEstateDoorID 5')
moved = {**lotSquares, 12: (lotSquares[12][0] + 1.5, lotSquares[12][1], lotSquares[12][2])}
expectRaises("a PEQ lot square 1.5 units from Live's", lambda: generator.realEstateDoorRows(liveDoors, moved, doorRows), "lot square 12: PEQ's is 1.50 units")
missing = {doorID: position for doorID, position in lotSquares.items() if doorID != 40}
expectRaises("a lot square PEQ lacks", lambda: generator.realEstateDoorRows(liveDoors, missing, doorRows), 'are not PEQ')
stray = copy.deepcopy(liveDoors)
stray[('qeynos', 250)] = dict(stray[('phinterior1a1', 1)], zone='qeynos', id=250)
expectRaises("a Live front door in a zone not handled", lambda: generator.housingDoorRows(stray), "('qeynos', 250)")
extra = copy.deepcopy(liveDoors)
extra[('guildhall3_int', 7)] = dict(extra[('guildhalllrg_int', 2)], zone='guildhall3_int', id=7)
expectRaises("a hall with a door besides its front door", lambda: generator.housingDoorRows(extra), 'besides its front door')
underived = dict(generator.derivedFrontDoors)
generator.derivedFrontDoors.pop('phinterior1b1')
expectRaises('an interior Live never sold with no front door', lambda: generator.housingDoorRows(liveDoors), 'phinterior1b1')
generator.derivedFrontDoors.update(underived)
renamed = copy.deepcopy(liveDoors)
renamed[('phinterior1d1', 1)]['name'] = 'OBJ_DOOR_PLHA'
expectRaises("a front door with another zone's model", lambda: generator.housingDoorRows(renamed), 'expected one OBJ_PH1D1_DOOR')
print('all housing door checks passed')
