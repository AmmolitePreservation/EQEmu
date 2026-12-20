# Beyond RoF2

What Live's housing has that the RoF2 client cannot show: models, races, zones and one menu path. Nothing here is built and nothing here is a fault of Peridot's; it is kept for the day Peridot moves to a later client (owner, 2026-12-20). Each section says what Peridot does today and where the data is.

## NPC item races RoF2 does not register

RoF2's race table (`content/rof2RaceTable.tsv`, 859 entries from the client's constructor `0x50a5f0`) ends at race 732. Thirty-two of Peridot's 528 NPC items spawn one of thirteen later races, through Peridot's own horses and pets rows: `content/npcItemRacesRoF2Lacks.tsv` lists each item with its race, gender and the tag Live's client gives that race.

| Race | Live's tag | Items | For example |
|---|---|---|---|
| 734 | TIR | 1 | Metamorph Totem: Tirun |
| 751 | MDF | 1 | Dragonfly Saddle |
| 752 | MFD | 1 | Ruishi Saddle |
| 753 | MKD | 1 | Komodo Dragon Saddle |
| 754 | MRM | 1 | Raptor Saddle |
| 757 | MRE | 1 | Reindeer Saddle |
| 774 | ANK | 1 | Metamorph Totem: Ankylosaurus |
| 780 | WUM | 1 | Black Wolf Saddle |
| 781 | WGM | 2 | Worg Saddle |
| 794 | PRM | 7 | Noble Prowler Saddle |
| 825 | CAT | 10 | Moggie Kitten Familiar |
| 835 | WIM | 4 | Pridewing Lion Mount |
| 836 | HEL | 1 | Dark Direhound |

**Today:** the yard NPC spawns as that race, as the summoned mount or familiar does, and RoF2 draws whatever it draws for a race it does not know (not looked at); the item's preview tag stays Live's, which names no RoF2 race (`tools/makeNpcItemsSql.py`, worklist NPC-16 and NPC-36).

**Needs:** a client whose race table registers these races and the model archives they load.

## Placed-object models RoF2's files lack

Of Peridot's 14,667 placeable items (3,398 model tags), 798 items on 765 tags name an actor definition that none of the Peridot client's 2,109 archives carries: `content/placeableModelsRoF2Lacks.tsv` (item, name, model, real estate definition). Six of them carry `IT0`, no model at all. The archive index is the earlier research's (`rof2Archives.pkl`, taken from the owner's Peridot client), so a client package that adds archives changes the count.

On Live's side, 2,193 of the 5,020 placed-object tags Live's captures show (221,021 placements) have no model in RoF2's files (worklist Q13).

**Today:** such an item renders as IT63 in every zone (`0x48b7da`). The owner decided no Live models in the first pass (Q13).

**Needs:** Live's archives for those tags and a client that loads them; whether RoF2 itself can load a later EQG was never tested.

## Houses and halls RoF2 cannot load

Hive of the Bixie (definition 43, deed 85369, exterior IT60022, interior `plhbixieint` 774), The Wayward Lady (44, deed 72299, IT60153, `plhpirateshipint` 786) and Aureate Chalet (47, deed 174145, IT102717, `dragonhouseinta` 877): RoF2 has neither the exterior models nor a zone-table entry for the interiors (worklist Q12).

**Today:** the catalog leaves definitions 43 and 44 out (`tools/makeHousingCatalogSql.py`, `leftOutDefinitions`), and Peridot's items table has no deed for 47.

**Needs:** a client with those zones in its zone table, their files, and the exteriors.

## Teleport keys to zones RoF2 lacks

The Teleportation Assistant sells 25 of Live's 37 keys. Ten go to zones the RoF2 client has no files for (`sharvahltwo`, `maidentwo`, `overtheretwo`, `eastwastestwo`, `cobaltscartwo`, `kattacastrumb`, `ethernere`, `lceanium`, `stratos`, `laurioninn`), and two more are to Scarred Grove and Hodstock Hills, which Live refused and RoF2 lacks as well (worklist NPC-15; `content/guildGeodeDestinations.tsv`).

**Needs:** those zones in the client and on the server.

## The right-click menu's Help

Live's menus carry a Help entry (type 0xe, eqstr 13300) that opens the housing help. RoF2 has no menu entry type that opens it, and no server message does (worklist MNU-5): a RoF2 player reaches the same help by the key bound to `CMD_REAL_ESTATE_HELP_WINDOW` and by the help button on a housing window.

**Today:** the menus leave Help out, and stay so (owner, 2026-12-20).

**Needs:** a client whose type 0xe is Live's.
