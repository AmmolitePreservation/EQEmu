"""Tests makeNeighborhoodCastSql.py on its data: the seven regulars with Live's looks and trades, each vendor's whole latest list in
Live's order less what Peridot has no item for, a source for every guild hall Live's vendors sell and for what goes into one, and
the refusal of a list that is not whole. The file itself loads in the install rehearsal (peridothousing.md).

Usage: python testNeighborhoodCast.py --live <livedumps clone>
"""
import argparse, os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import makeNeighborhoodCastSql as generator

parser = argparse.ArgumentParser(description='Test makeNeighborhoodCastSql.py.')
parser.add_argument('--live', required=True, help='a livedumps clone')
live = parser.parse_args().live


def check(label, actual, expected):
  if actual != expected:
    raise AssertionError(f'{label}: expected {expected!r}, got {actual!r}')
  print(f'{label}: {actual!r}')


regulars, sold, missing = generator.compose(live)
npcs = {npc['name']: npc for npc, _, _ in regulars}
with open(generator.sqlPath, encoding='ascii') as file:
  sql = file.read()
check("sql/neighborhoodCast.sql is the generator's output", sql == generator.renderSql(regulars, sold, missing), True)
check('race, gender, class and level', {name: (npc['race'], npc['gender'], npc['class'], npc['level']) for name, npc in npcs.items()},
      {'Tanya_Bekines': (1, 1, 41, 60), 'Brent_Harnak': (1, 0, 41, 60), 'Claire_Nybright': (7, 1, 41, 60), '#Kal`ture_Ashan': (695, 2, 41, 90),
       'Postmaster_Aric_Songfairer': (130, 0, 41, 90), 'Arwik_Nimbletune': (522, 1, 1, 20), 'Lysric_Loresinger': (1, 1, 1, 20)})
check('the postmaster alone takes parcels, and sells nothing', [(name, npc['merchant_id']) for name, npc in npcs.items() if npc['is_parcel_merchant']], [('Postmaster_Aric_Songfairer', 0)])
tanya, brent = sold[npcs['Tanya_Bekines']['id']], sold[npcs['Brent_Harnak']['id']]
check('Tanya Bekines opens with the Standard hall and closes with the Modest one and its package', (tanya[0], tanya[-2:]), (66618, [66660, 66661]))
check('every station, the pool, the device and the collections are hers', [item for item in [*range(66621, 66639), 66645, 66646, 66649, 66652, 66653, 66654, 66659] if item not in tanya], [])
check("the halls' people and the dummies Peridot has are Brent Harnak's", [item for item in [*range(66639, 66645), 66647, *range(66700, 66720)] if item not in brent], [])
check('what Peridot has no item for: the dummies of the expansions after The Darkened Sea', [item for _, item, _ in missing], list(range(66720, 66731)))
check('merchant rows in the file', len(re.findall(r'^    \(7120\d\d, \d+, \d+, -100,', sql, re.M)), sum(len(items) for items in sold.values()))
rows = [{'zone': 'neighborhood', 'vendor': 'A00', 'itemId': '1', 'itemName': 'one', 'index': '0', 'lastSeen': 'b'}, {'zone': 'neighborhood', 'vendor': 'A00', 'itemId': '2', 'itemName': 'two', 'index': '2', 'lastSeen': 'b'}]
try:
  generator.liveWares(rows, 'A')
except ValueError as error:
  print(f'a list with a hole is refused: {error}')
else:
  raise AssertionError('a list with a hole was taken')
check('an older list is not mixed in', generator.liveWares([rows[0], {**rows[1], 'lastSeen': 'a'}], 'A'), [(1, 'one')])
print('all neighborhood cast checks pass')
