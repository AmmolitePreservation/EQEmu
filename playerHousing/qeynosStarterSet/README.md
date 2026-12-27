# The Qeynos starter set (plan, waiting for the owner)

A first few places of our own around Qeynos for go-live (EQPOP-123, EQPOP-125): empty plots, apartments, and apartments with yards. The owner asked for the plan with maps and pictures on 2026-12-27. Nothing here is built yet; the borders and houses in the pictures are stand-ins on the lab server.

- **Plot:** bare ground. The buyer brings a house, as in Sunrise Hills.
- **Apartment:** a door in the city. The home behind it comes with it and stays. No yard.
- **Apartment with a yard:** an apartment entered through a small house, with ground around it to place things on.

## The places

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

Y4 and Y5 are far from Qeynos; leaving them out of the first set is the suggestion.

The three huts standing in the lake of West Karana, by the McMannus village, are empty as well and would make unusual apartments later.

![City](qeynosCity.jpg)
![Country](qeynosCountry.jpg)
![North Qeynos](mapNQ.jpg)
![South Qeynos](mapSQ.jpg)
![Qeynos Hills](mapHills.jpg)
![West Karana](mapWK.jpg)

On the maps red dots are creatures and people, orange ones merchants, pink specks their walking routes, blue squares doors. The squares of Y4 and Y5 are drawn three times their size.

## Suggested terms

Live's own numbers, as the lab's tables hold them. An apartment's price is a plot's price plus the house that comes with it, and its daily cost the two together; the homes are Live's Residences.

| | Price | A day | Holds |
|---|---|---|---|
| A1 to A4 | 5,021 platinum | 4.7 platinum | the home: one room, 300 items, 150 of any kind |
| Y1 to Y3 | 5,042 platinum | 6.8 platinum | the same home, and a yard of 90 items and 4 pets |
| Y4, Y5 | 10,084 platinum | 13.6 platinum | three rooms, 500 items, 150 of any kind, and a yard of 105 items and 5 pets |
| P2 | 42 platinum | 4.2 platinum | a yard of 90 items and 4 pets |
| P1, P3 | 84 platinum | 8.4 platinum | a yard of 105 items and 5 pets |
| P4 | 126 platinum | 12.6 platinum | a yard of 120 items and 6 pets |

## What it needs

- **Server:** rows only (a housing root for each of the four zones, regions, plots, doors, plaques), the kind the lab's worked example already runs (`../sql/lab/customHousing.sql`). One thing to try first: a whole small house as the entrance, where the example used a door.
- **Client:** nothing beyond the client package housing ships anyway. Borders, houses and plaques loaded in all three zones they were tried in.
- **Guild halls:** none in this set, so the change to the client program that the guild bank would need is not needed.
- **Open ground:** anyone may walk across a yard in a public zone, monsters too, and creatures walk through what is placed. Nobody without permission can move or take anything.
