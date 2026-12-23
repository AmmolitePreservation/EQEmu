"""Tests makeNpcItemsSql.py on its data: the NPC item set, each look source, the owner's section 1 and 4 decisions, the looks worked out in section 5, the dummies'
surnames, skins, hit points, armor classes by level and item names, when the pets tire, the merchant lists, the actions, the race tags, the tints, the house-pet names, and the refusals.

Usage: python testNpcItems.py --live <livedumps clone>
"""
import argparse, collections, os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, here)
import makeNpcItemsSql as generator

parser = argparse.ArgumentParser(description='Test makeNpcItemsSql.py.')
parser.add_argument('--live', required=True, help='a livedumps clone')
live = parser.parse_args().live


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
    print(f'{label}: raises ({str(error)[:90]})')
    return
  raise AssertionError(f'{label}: did not raise')


rows, report, notes, gaps = generator.compose(live)
npcs = {npc['id'] - generator.npcTypeBase: npc for npc in rows['npcTypes']}
tags = {itemId: (tag, dummy) for itemId, _, tag, dummy in rows['npcItems']}
actions = collections.defaultdict(list)
labels = {}
for itemId, code, label, behavior in rows['actions']:
  actions[itemId].append(code)
  labels[itemId, code] = (label, behavior)
merchants = collections.defaultdict(list)
for merchant, slot, sold in rows['merchants']:
  merchants[merchant].append((slot, sold))

with open(generator.sqlPath, encoding='utf-8') as file:
  sql = file.read()
check("sql/npcItems.sql is the generator's output", sql == generator.renderSql(rows), True)
check('570 NPC items in the migrated table: 9 services, 20 dummies, 539 pets and mounts with a look, 2 gaps', (report['NPC items'], report['service'], report['dummy'], len(npcs), len(gaps)),
      (570, 9, 20, 568, 2))
check('the pets by look source', (report['pet from Live'], report['pet from familiar, named by Live'], report['pet from horse, named by Live'],
                                  report['pet from horse, named by a Live analogue'], report['pet from horse, named by section 4'],
                                  report["pet worked out from Live's data (section 5)"]), (283, 58, 172, 2, 2, 22))
workedOut = generator.workedOutLooks()
check('every look section 5 works out is used', [itemId for itemId, look in workedOut.items() if (npcs[itemId]['race'], npcs[itemId]['texture'], npcs[itemId]['size']) != (look['race'], look['texture'], look['size'])], [])
clickSpells = {int(row['id']): row['teleport_zone'] for row in generator.readTsv(os.path.join(generator.exportsDirectory, 'clickSpells.tsv'), 'utf-8')}
mountSpells = {itemId: re.fullmatch(r'Sum([A-Z]{3})m?(\d+)(?:Run2|Gen)', clickSpells.get(item['clickEffect'], '')) for itemId, item in generator.peridotNpcItems(live).items()}
check('the mounts among them wear the model and texture their spell names', [itemId for itemId in workedOut if mountSpells[itemId]
      and (tags[itemId][0], npcs[itemId]['texture']) != (mountSpells[itemId].group(1), int(mountSpells[itemId].group(2)))], [])
check('eleven hands, two wolves and a worg have such a spell', sum(1 for itemId in workedOut if mountSpells[itemId]), 14)
check("captured mounts wear the texture their spell names, but the firescale wrulon", [itemId for itemId, spell in mountSpells.items() if spell and itemId in npcs and itemId not in workedOut
      and npcs[itemId]['texture'] != int(spell.group(2))], [60945])
gapIds = [gap['itemId'] for gap in gaps]
check('no gap item gets a row, and the gaps are the items without a look', (any(itemId in npcs for itemId in gapIds), gapIds), (False, [39657, 107386]))
check('a gap says why: a familiar with no spell and no capture', gaps[0]['reason'], 'no section 1 or 5 entry, no summoning spell Peridot has and no Live capture to take a look from')
check('no dummy is a gap', [gap['itemId'] for gap in gaps if gap['itemId'] in generator.trainingDummies], [])
check("content/npcItemGaps.tsv is the generator's output", open(generator.gapsPath, encoding='utf-8').read() == generator.renderGaps(gaps), True)
check('the gaps file names every gap once with its house-pet name', [line.split('\t')[:3] for line in open(generator.gapsPath, encoding='utf-8').read().split('\n')[1:3]],
      [['39657', 'Automated Clockwork Bag Compressor', 'a_familiar_compressor'], ['107386', 'Curious Box', 'a_frog']])
check('every NPC type id is 3000000 + its item id', all(npc['id'] == generator.npcTypeId(itemId) for itemId, npc in npcs.items()), True)
check('every name fits the client', all(1 <= len(npc['name']) <= generator.nameLimit and ' ' not in npc['name'] for npc in npcs.values()), True)
check('every race tag is three upper-case characters', all(len(tag) == 3 and tag == tag.upper() for tag, _ in tags.values()), True)
check('the npc_types rows carry every column in order', all(list(npc) == list(generator.npcTypeColumns) for npc in npcs.values()), True)

merchant = npcs[66639]
check("the General Supply Merchant is the owner's Dark Elf woman, Live's standard look",
      (merchant['name'], merchant['lastname'], merchant['race'], merchant['gender'], merchant['class'], merchant['level'], merchant['size'],
       merchant['face'], merchant['luclin_hairstyle'], merchant['luclin_haircolor'], (merchant['armortint_red'], merchant['armortint_green'], merchant['armortint_blue'])),
      ('General_Supply_Merchant', 'General Supplies', 6, 1, 41, 70, 5.0, 1, 1, 18, (128, 128, 128)))
wares = merchants[merchant['id']]
check("she sells Live's 24 items, each once, in slots 1 to 24", (merchant['merchant_id'], [slot for slot, _ in wares], len({sold for _, sold in wares}), {47018, 13006} <= {sold for _, sold in wares}),
      (merchant['id'], list(range(1, 25)), 24, True))
check('services are unkillable, stand still and show their name', (merchant['special_abilities'], merchant['runspeed'], merchant['show_name'], merchant['findable']),
      (generator.unkillable, 0, 1, 0))
assistant = npcs[66640]
keys = [sold for _, sold in merchants[assistant['id']]]
check("the Teleportation Assistant is Live's gnome, named for his script", (assistant['name'], assistant['race'], assistant['gender'], assistant['class'], tags[66640]),
      ('Teleportation_Assistant', 12, 0, 41, ('GNM', 0)))
check('he has his merchant list here and sells nothing from this file (sql/guildServices.sql writes his keys)',
      (assistant['merchant_id'], len(keys)), (assistant['id'], 0))
banker = npcs[66641]
check("the personal banker wears Live's green helmet", (banker['name'], banker['class'], banker['level'], banker['race'], banker['gender'], banker['helmtexture'], banker['texture'],
                                                        (banker['armortint_red'], banker['armortint_green'], banker['armortint_blue']), banker['lastname']),
      ('a_personal_banker', 40, 99, 3, 0, 3, 3, (0, 128, 0), 'Banker'))
check("the Personal-Tribute Master takes RoF2's class 63 for Live's 74", (npcs[66644]['class'], npcs[66644]['name']), (63, 'Personal_Tribute_Master'))
check('the Guild Banker and Guild Tribute Master keep their classes', (npcs[66642]['class'], npcs[66643]['class']), (66, 64))
check("the Guild Tribute Master's green chest alone is a per-slot tint", (npcs[66643]['armortint_id'], [t['id'] for t in rows['tints']]),
      (npcs[66643]['id'], [3057388, 3066643, 3107350]))
check('the Device is race 706 on the I28 model, named for its script', (npcs[66646]['name'], npcs[66646]['race'], npcs[66646]['class'], tags[66646]),
      ('Teleportation_Device', 706, 1, ('I28', 0)))
check('the two parcel merchants are flagged', (npcs[66647]['is_parcel_merchant'], npcs[66648]['is_parcel_merchant'], npcs[66647]['class'], npcs[66639]['is_parcel_merchant']),
      (1, 1, 41, 0))
dummy = npcs[66700]
check("a training dummy: Peridot's sequence name, Live's kind as surname and skin, the owner's level, attackable",
      (dummy['name'], dummy['lastname'], dummy['texture'], dummy['level'], dummy['race'], dummy['gender'], dummy['special_abilities'], tags[66700], actions[66700]),
      ('Combat_Dummy_Azia', 'Type - Pre-Planes of Power', 0, 50, 608, 2, generator.unaggressive, ('MUD', 1), []))
check("the last dummy's kind, skin, hit points and armor class", (npcs[66719]['name'], npcs[66719]['lastname'], npcs[66719]['texture'], npcs[66719]['level'], npcs[66719]['hp'], npcs[66719]['AC']),
      ('Combat_Dummy_Taza', 'Type - The Darkened Sea', 9, 105, 90000000000, 612))
curves = collections.defaultdict(dict)
for itemId, level, armorClass in rows['dummyLevels']:
  curves[itemId][level] = armorClass
check('every dummy has its armor class by level, from level 1', (sorted(curves) == list(generator.trainingDummies), all(1 in curve for curve in curves.values())), (True, True))
check("The Planes of Power's is constant from level 40, Seeds of Destruction's still rises at 200",
      (max(curves[66701]), curves[66701][40], max(curves[66712].values()) == curves[66712][max(curves[66712])], max(curves[66712]) > 190), (40, 120, True, True))
check('a dummy without a row for its own level takes the nearest below', (npcs[66702]['level'], npcs[66702]['AC']), (60, 120))
check("the dummies' items take Live's names", (len(rows['itemNames']), rows['itemNames'][0], rows['itemNames'][-1]),
      (20, (66700, 'Decorative Dummy: Azia', 'Training Dummy: Pre-Planes of Power'), (66719, 'Decorative Dummy: Taza', 'Training Dummy: The Darkened Sea')))
ends = collections.defaultdict(dict)
for itemId, behavior, seconds, line in rows['behaviorEnds']:
  ends[itemId][behavior] = (seconds, line)
check('eleven pets tire, each running one with its nap', (len(ends), all(generator.behaviors['nap'] in end for end in ends.values())), (11, True))
check("a worg pup's Stay and an icerat, which stays put for good", (ends[107157][generator.behaviors['stay']], generator.behaviors['stay'] in ends[107137]),
      ((43, '%1  gets bored of waiting around and runs around looking for something to do.'), False))
check("the pets' body types: a familiar unless Live showed another", (npcs[7867]['bodytype'], npcs[67890]['bodytype'], npcs[107350]['bodytype'], npcs[66646]['bodytype'], npcs[66700]['bodytype']), (31, 21, 1, 1, 0))
check('names that end in digits of their own: the two guards by sex, two dolls by dress, a horse by its missing apostrophe',
      ((npcs[107389]['name'], npcs[107389]['gender']), (npcs[107390]['name'], npcs[107390]['gender']), npcs[106643]['texture'], npcs[106645]['texture'], npcs[67892]['name']),
      (('Guard', 0), ('Guard', 1), 0, 2, 'Rhyans_Horse'))
check("content/npcItemAssumedMenus.tsv is the generator's output", open(generator.assumedMenusPath, encoding='utf-8').read() == generator.renderAssumedMenus(rows['assumedMenus']), True)
horse = npcs[7867]
check("a bridle spawns Peridot's horse row with Live's name, level and size, under RoF2's tag for that race and gender",
      (horse['name'], horse['race'], horse['gender'], horse['texture'], horse['level'], horse['size'], horse['bodytype'], horse['runspeed'], tags[7867]),
      ('black_horse', 216, 0, 2, 30, 6.0, 31, 1.25, ('HSM', 0)))
rof2Tags = generator.rof2RaceTable.readTable()
check("every tag is RoF2's for the spawned race and gender wherever RoF2 registers one",
      [itemId for itemId, npc in npcs.items() if (npc['race'], npc['gender']) in rof2Tags and tags[itemId][0] != rof2Tags[(npc['race'], npc['gender'])]], [])
check('the races RoF2 does not register keep a tag from Live, and the report counts their items',
      (sorted({npc['race'] for npc in npcs.values() if (npc['race'], npc['gender']) not in rof2Tags}),
       report['race tags from Live (RoF2 registers no such race and gender)']),
      ([734, 751, 752, 753, 754, 757, 774, 780, 781, 794, 825, 835, 836], 35))
check("RoF2's table: 859 entries, the old horse by gender, the newer horse and the two kinds of cat",
      (len(rof2Tags), rof2Tags[(216, 0)], rof2Tags[(216, 1)], rof2Tags[(492, 2)], rof2Tags[(713, 2)], (825, 2) in rof2Tags), (859, 'HSM', 'HSF', 'HRS', 'CAT', False))
check('a pet with no captured menu gets the four movement actions', actions[7867], list(generator.movementActions))
check("the Skeleton Pet's captured actions add Play Dead", actions[55445], [16175, 16176, 16177, 16178, 16179])
check('the Punting Gnome only gets kicked', actions[107350], [16394])
check('495 pets took the default, 14 their own labels, the rest their captured menu',
      (report['pets given the movement actions (no captured menu)'], report['pets with actions of their own labels'], len(rows['actions'])), (495, 14, 495 * 4 + 46 + 129))
check("a movement action's label is its code", labels[7867, 16176], (16176, generator.behaviors['walkAround']))
check("the Decorative Polar Bear's menu is Live's", [(code, *labels[107216, code]) for code in actions[107216]],
      [(16499, 10721600, 11), (16847, 10721601, 9), (16849, 10721602, 5), (18216, 10721603, 12)])
check("Kerrias Figurine poses, by its own labels", [(code, *labels[57133, code]) for code in actions[57133]],
      [(5713300, 5713300, 7), (5713301, 5713301, 8), (5713302, 5713302, 5)])
check('Walking Death spawns as the Banshee', (npcs[52198]['name'], npcs[52198]['race'], npcs[52198]['gender'], npcs[52198]['texture'], npcs[52198]['size'], tags[52198]),
      ('a_familiar_visage_of_death', 487, 1, 0, 3.0, ('BSE', 0)))
check("a mount Live never named takes its creature's Live name", (npcs[43541]['name'], npcs[61948]['name'], npcs[67890]['name']), ('shiny_roboboar', 'a_shadow_wurm_mount', 'Dallyns_Horse'))
check("the two worg bridles take section 4's names", (npcs[40426]['name'], npcs[40427]['name'], npcs[40426]['level'], npcs[40426]['size']), ('a_black_worg_mount', 'a_brown_worg_mount', 30, 6.0))
check('only the items Live never listed get a house-pet name', rows['housepetNames'], [(40426, 'a_black_worg_mount'), (40427, 'a_brown_worg_mount'), (43541, 'shiny_roboboar')])
check("a familiar spawns Peridot's pet NPC type's look", (npcs[17572]['race'], npcs[17572]['texture'], npcs[17572]['name']), (454, 1, 'a_familiar_red_werewolf'))
check('a familiar whose Peridot race differs from Live\'s is noted', any('item 40732' in note for note in notes), True)
ridden = re.findall(r"\(\d+, 3\d{6}, (\d+), '\w{3}', [01]\)", sql)
check('no mount rides another (Ganak is not in Peridot)', (len(ridden), set(ridden)), (len(rows['npcItems']), {'0'}))
check('the SQL reserves the whole 3000000 block and refuses existing rows',
      ('BETWEEN 3000000 AND 3999999' in sql, 'FROM real_estate_npc_items)' in sql, 'merchantid IN (3066639)' in sql), (True, True, True))
check('the SQL names the worg', "UPDATE items SET housepet_file_name = 'a_black_worg_mount' WHERE id = 40426 AND housepet_file_name = '';" in sql, True)
check('merchant rows take EQEmu\'s defaults for faction, level, status and expansion', bool(re.search(r'\(3066639, \d+, 47018, -100, 0, 0, 255, 0, 65535, 100, -1, -1\)', sql)), True)
expectRaises('a name past 31 characters', lambda: generator.npcName('x' * 32), 'at most 31')
expectRaises('a name with a space-only text', lambda: generator.npcName('  '), 'at most 31')
expectRaises('a size out of range', lambda: generator.size('60', 'test'), 'is not a size')
expectRaises('a tie between looks', lambda: generator.mode(collections.Counter({('a',): 2, ('b',): 2}), 'test'), 'tie')
check('a tie between model looks goes to the lowest texture', generator.mode(collections.Counter({('608', '2', '9'): 1, ('608', '2', '5'): 1}), 'test', lowestOnTie=True),
      ('608', '2', '5'))
check('a color splits into channels', generator.colorChannels(0xFF008000), (0, 128, 0))
print('all NPC item checks pass')
