# Beyond RoF2

What Live's housing has that the RoF2 client cannot show: models, races, zones and one menu path. Nothing here is built and nothing here is a fault of Peridot's; it is kept for the day Peridot moves to a later client (owner, 2026-12-20). Each section says what Peridot does today and where the data is.

## NPC item races RoF2 does not register

RoF2's race table (`content/rof2RaceTable.tsv`, 859 entries from the client's constructor `0x50a5f0`) ends at race 732. Thirty-five of Peridot's 568 NPC items with a look spawn one of thirteen later races, thirty-two through Peridot's own horses and pets rows: `content/npcItemRacesRoF2Lacks.tsv` lists each item with its race, gender and the tag Live's client gives that race.

| Race | Live's tag | Items | For example |
|---|---|---|---|
| 734 | TIR | 1 | Metamorph Totem: Tirun |
| 751 | MDF | 1 | Dragonfly Saddle |
| 752 | MFD | 1 | Ruishi Saddle |
| 753 | MKD | 1 | Komodo Dragon Saddle |
| 754 | MRM | 1 | Raptor Saddle |
| 757 | MRE | 1 | Reindeer Saddle |
| 774 | ANK | 1 | Metamorph Totem: Ankylosaurus |
| 780 | WUM | 3 | Black Wolf Saddle |
| 781 | WGM | 3 | Worg Saddle |
| 794 | PRM | 7 | Noble Prowler Saddle |
| 825 | CAT | 10 | Moggie Kitten Familiar |
| 835 | WIM | 4 | Pridewing Lion Mount |
| 836 | HEL | 1 | Dark Direhound |

**Today:** the yard NPC spawns as that race, as the summoned mount or familiar does, and RoF2 draws whatever it draws for a race it does not know (not looked at); the item's preview tag stays Live's, which names no RoF2 race (`tools/makeNpcItemsSql.py`, NPC-16 and NPC-36).

**Needs:** a client whose race table registers these races and the model archives they load.

## Skins RoF2's models lack

The sixteen class hands (111540 to 111555, race 721) wear textures 2 to 17, a tattooed hand for each class in Live's `mrh.eqg`. RoF2's `mrh.eqg` holds textures 0 and 1 only, and draws every higher one as 1, the green Thulian hand (seen on the lab: the Bard's).

**Today:** the hands spawn with Live's texture numbers.

**Needs:** Live's `mrh.eqg`.

## Placed-object models RoF2's files lack

Of Peridot's 14,667 placeable items (3,398 model tags), 798 items on 765 tags name an actor definition that none of the Peridot client's 2,109 archives carries: `content/placeableModelsRoF2Lacks.tsv` (item, name, model, real estate definition). Six of them carry `IT0`, no model at all. The archive index is the earlier research's (`rof2Archives.pkl`, taken from the owner's Peridot client), so a client package that adds archives changes the count.

On Live's side, 2,193 of the 5,020 placed-object tags Live's captures show (221,021 placements) have no model in RoF2's files (decisions.md Q13).

**In Live's Marketplace:** of the 498 housing items it sold on 2026-12-24 (`content/marketplaceHousing.tsv`), 222 have no model in RoF2 and 49 no item on Peridot, nearly all of them players' designs. Tobbin Farhaven leaves them out; `tools/makeMarketplaceVendorSql.py` adds each one once its model and item are there.

**Today:** such an item renders as IT63 in every zone (`0x48b7da`). The owner decided no Live models in the first pass (Q13).

**Needs:** Live's archives for those tags and a client that loads them; whether RoF2 itself can load a later EQG was never tested.

## Animated furniture sits too low

RoF2's `EQGraphicsDX9.dll` draws a placed model that has a default animation 3.125 units, times its scale, below the position it was given (`0x100517a0`, `0x10051810`; the constant at `0x10137f94`), whatever the model. Its Collision and Cursor modes settle the item on the floor by half the height of the model's skeleton instead. The two agree for no item, so each stands wrong by the difference:

| Item | Model | Settles at | Drawn, against the floor |
|---|---|---|---|
| Swan Pond (66955) | IT23631 | 1.13 | 2.0 too low: hidden |
| Singing Aviaks (66952) | IT23630 | 0.36 | 2.8 too low: hidden |
| Aviak Tree House (66949) | IT23629 | 4.67 | 1.5 too high |
| Sentry Stone Replica (57198) | IT23389 | 7.19 | 4.1 too high |

The pond's height was read in the client, the other three are half the skeletons in their files. Live's owners leave them at just those heights: 121 of 339 ponds at 1.14, 104 of 213 aviaks at 0.37, 241 of 380 tree houses at 4.67 and 220 of 279 stones at 7.19 above the ground (scale 1), so today's Live presumably draws them by the same half skeleton. Thirty-two ponds stand at 3.14, which is right for a client that draws as RoF2 does.

**Today:** nothing is changed. A player raises or lowers the item in Free mode with the mouse wheel (seen on the lab: a pond placed at 3.13 stands on the ground, swans moving), and the server keeps the height the client sends.

**Needs:** a client that draws them by half the skeleton.

## Houses and halls RoF2 cannot load

Hive of the Bixie (definition 43, deed 85369, exterior IT60022, interior `plhbixieint` 774), The Wayward Lady (44, deed 72299, IT60153, `plhpirateshipint` 786) and Aureate Chalet (47, deed 174145, IT102717, `dragonhouseinta` 877): RoF2 has neither the exterior models nor a zone-table entry for the interiors (decisions.md Q12).

**Today:** the catalog leaves definitions 43 and 44 out (`tools/makeHousingCatalogSql.py`, `leftOutDefinitions`), and Peridot's items table has no deed for 47.

**Needs:** a client with those zones in its zone table, their files, and the exteriors.

## Teleport keys to zones RoF2 lacks

The Teleportation Assistant sells 25 of the 37 keys Live's sold when they were tried (2026-10). Ten go to zones the RoF2 client has no files for (`sharvahltwo`, `maidentwo`, `overtheretwo`, `eastwastestwo`, `cobaltscartwo`, `kattacastrumb`, `ethernere`, `lceanium`, `stratos`, `laurioninn`), and two more are to Scarred Grove and Hodstock Hills, which Live refused and RoF2 lacks as well (NPC-15; `content/guildGeodeDestinations.tsv`).

Live has added a 38th since the client of 2026-12-03, Cast Luck-Forged Die (88996); where it goes is unread. Live also puts his list, and the General Supply Merchant's, in another order from patch to patch, so only what they sell is compared with a new capture, never the order (`tools/makeNpcItemsSql.py`).

**Needs:** those zones in the client and on the server.

## The right-click menu's Help

Live's menus carry a Help entry (type 0xe, eqstr 13300) that opens the housing help. RoF2 has no menu entry type that opens it, and no server message does (MNU-5): a RoF2 player reaches the same help by the key bound to `CMD_REAL_ESTATE_HELP_WINDOW` and by the help button on a housing window.

**Today:** the menus leave Help out, and stay so (owner, 2026-12-20).

**Needs:** a client whose type 0xe is Live's.

## Placing a guild hall from off its plot

On Live a guild leader placed a hall from where the teleflinger had set them down, outside the plot, through the Items window its stone's Purchase window opens. RoF2's client asks the property the character stands in whether the item may go there (`0x5b69b0`, rule 8), so off the plot it refuses with "You can't put that item in this real estate." and sends nothing.

**Today:** a RoF2 player stands on the plot to place. The landing is 174 units short of 200 Brimming Way's edge, and a hall in an ordinary slot roots whoever carries it, so the hall comes in a bag that takes all weight off its contents (peridothousing.md, the second rehearsal).

**Needs:** a client that takes the property from its Items window.
