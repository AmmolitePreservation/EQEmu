# The Qeynos starter set

A first few places of our own around Qeynos for go-live (EQPOP-123, EQPOP-125): empty plots, apartments, and apartments with yards. The owner took the plan whole on 2026-12-27. It is built: `../sql/peridot/qeynosStarterSet.sql` holds every row, the lab server runs it, and it goes onto Peridot with the rest of housing (`../serverPlan.md`, *Deploying the one build*).

- **Plot:** bare ground. The buyer brings a house, as in Sunrise Hills.
- **Apartment:** a door in the city. The home behind it comes with it and stays. No yard.
- **Apartment with a yard:** an apartment entered through a small house, with ground around it to place things on.

## The places

Their addresses in the game: A1 to A3 are 1, 2 and 3 Ivy Row, P1 and P2 1 and 2 Outwall Road, all in North Qeynos; A4 is 1 Dockside Lane in South Qeynos; Y1 to Y3, P3 and P4 are 1 to 5 Hillside Road in the Qeynos Hills; Y4 and Y5 are 1 and 2 Farmstead Road in West Karana.

| | Where | What | Size | Why there | In the way |
|---|---|---|---|---|---|
| **A1, A2, A3** | North Qeynos, the lane off the guild square, doors 16, 17, 18 | Three apartments | none | Three small houses in a row, timber, white and red brick. Nobody lives in them, no quest uses them. | Their one furnished room can no longer be walked into. |
| **A4** | South Qeynos, the lane to the docks, door 7 | One apartment | none | A small house standing alone, empty but for a chest. | The same. |
| **P1** | North Qeynos, outside the wall, west of the gate (-298, 264) | Plot | 140 x 140 | Flat, in the corner of two walls, no monster spawns or walks through it. | Nothing. |
| **P2** | North Qeynos, outside the wall, east of the gate (498, 282) | Plot | 120 x 120 | Flat and empty, a few steps from the Plane of Knowledge book. | A small plot: a big house fills it. |
| **Y1, Y2, Y3** | Qeynos Hills, near the North Qeynos road (208, 180), (328, 180), (468, 176) | Three apartments with yards | 120 x 120 each | Flat ground close to the city. We put the small house you enter through there, one each of brick, stone and plaster. | Rats, wolves and skeletons of low level spawn beside them, not in them. |
| **P3** | Qeynos Hills (-148, 0) | Plot | 160 x 160 | Flat, on the way from the city to Blackburrow and Surefall. | Two walking routes cross it, and gnoll scouts spawn at one corner. |
| **P4** | Qeynos Hills (488, 434) | Plot | 172 x 172, as in Sunrise Hills | Quiet slope behind Y1 to Y3. | One walking route crosses it. |
| **Y4** | West Karana (-6862, -2900) | Apartment with a yard | 172 x 172 | Entered through a timbered house that already stands there and nobody uses, the nearest creature 540 units off. | Far: some 7,500 units from the Qeynos side. Ground rises 12 units, so parts of the border are buried. |
| **Y5** | West Karana (-8972, -1961) | Apartment with a yard | 172 x 172 | The same, with a front door and furniture inside. | Farther still. One willow stands in the yard and one walking route crosses it. |

The three huts standing in the lake of West Karana, by the McMannus village, are empty as well and would make unusual apartments later.

![City](qeynosCity.jpg)
![Country](qeynosCountry.jpg)
![North Qeynos](mapNQ.jpg)
![South Qeynos](mapSQ.jpg)
![Qeynos Hills](mapHills.jpg)
![West Karana](mapWK.jpg)

On the maps red dots are creatures and people, orange ones merchants, pink specks their walking routes, blue squares doors. The squares of Y4 and Y5 are drawn three times their size.

## Terms

Live's own numbers, as the lab's tables hold them. An apartment's price is a plot's price plus the house that comes with it, and its daily cost the two together; the homes are Live's Residences.

| | Price | A day | Holds |
|---|---|---|---|
| A1 to A4 | 5,021 platinum | 4.7 platinum | the home: one room, 300 items, 150 of any kind |
| Y1 to Y3 | 5,042 platinum | 6.8 platinum | the same home, and a yard of 90 items and 4 pets |
| Y4, Y5 | 10,084 platinum | 13.6 platinum | three rooms, 500 items, 150 of any kind, and a yard of 105 items and 5 pets |
| P2 | 42 platinum | 4.2 platinum | a yard of 90 items and 4 pets |
| P1, P3 | 84 platinum | 8.4 platinum | a yard of 105 items and 5 pets |
| P4 | 126 platinum | 12.6 platinum | a yard of 120 items and 6 pets |

## How it works

- **Buying, managing and selling:** an apartment sells at the sign beside its door, a plot and a yard at the plaque of its border. While a place is vacant its door opens the same window; once it is owned the door leads inside, for those with Enter.
- **The home belongs to the place.** A sale or a reclaim takes what stands in the home and the yard, never the home: a furnished apartment sells only with a moving crate placed in its home or yard, as a plot in Sunrise Hills does, and whoever is inside is put out in front of it.
- **Each place counts toward the three plots a character may own** (`Housing:MaxPlotsPerCharacter`).
- **Leaving** puts a player at the place's exit: before the door of an apartment, at the road beside a yard or a plot.
- **Open ground:** anyone may walk across a yard in a public zone, monsters too, and creatures walk through what is placed. Nobody without permission can move or take anything.
- **Client:** nothing beyond the client package housing ships anyway. **Guild halls:** none in this set.
