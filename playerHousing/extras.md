# Extras X1 to X4

The owner's extra features beyond Live's housing: a regular zone as a house or guild-hall interior (X1), a regular zone map as a neighborhood (X2), plots in a public zone at instance 0 (X3) and apartments (X4). Their work items (the EXT keys) are Jira issues under the epic EQPOP-10; the questions behind them are in decisions.md.

**Verdict.** The owner is right for houses and neighborhoods: the RoF2 client has no housing zone gate, and with the right messages and data a regular zone works as an interior (X1), a neighborhood (X2) or a public plot host (X3). Three client-side limits remain: the guild bank is tied to a zone-table flag compiled into eqgame.exe (X1 halls only), the neighborhood's door models load only where a client text file lists them (X2/X3), and the client can load only zone ids its built-in table registers. Two Live-dictated fixes matter most for all three: records must go out as 0x63fd, since 0x4f09 removes them (REC-1), and every zone-in in every zone must clear regions (REG-2).

### Making one

The worked example is `sql/lab/customHousing.sql`, loaded on peridothousing only: a Plane of Hate house (X1), East Commonlands as a neighborhood (X2), and the public East Commonlands with a plot (X3) and an apartment (X4).

- **A private copy's zone** is a `zone` row of the host zone under a version of its own (the example's 100), its geometry the host's, with housing's bind, expansion bypass and shutdown delay and no minimum status, level or flag (copied from the host's row they turn players away at the door; the zone log names such a template at every start), and a `real_estate_zone_templates` row naming that zone, version and arrival point. It starts empty: spawns, doors, objects, ground spawns, forage and fishing are the rows of that version, and it has none until they are written.
- **Zone lines** are `zone_points` rows of that version. Copied from the host's rows they lead where the public zone's lines do; a line without a row sends the character back. To lead a line of an interior to the plot's exit instead, the version's `player.lua` remembers the crossing in EVENT_ZONE, returns 1 (which brings the character back in), and calls `LeaveRealEstate()` in EVENT_ENTER_ZONE. Leaving from EVENT_ZONE itself does not work: the cancelled zone change undoes it. A line whose row names no zone does nothing on RoF2.
- **A plot** is made in game: stand at its center and `#realestate region create <across> <along> [name]`; stand where its house's front door should lead and `#realestate definition create <id> <the id of a plot like it> <address>`; then `definition set <id> area_id <region>` and `definition child add <the neighborhood's or zone's definition> <id>`. World makes its property in every existing neighborhood, or in the public zone, at the next start. Its border stone is a `doors` row of open type 160 whose `real_estate_door_id` is the plot's definition, 0.13 above the ground.
- **An apartment** is a plot with no items allowed and a house definition as its child; its door is a `doors` row of open type 161 with the plot's definition as `real_estate_door_id`. Its door shows the Purchase window only while the apartment is vacant and takes everyone else inside, so it needs a plaque too, or its owner can never sell it: a second `doors` row of open type 160 with the same `real_estate_door_id`, any model that loads (the example hangs the shop sign IT23418), which always opens that window. A region covers the door, the plaque and the ground they are clicked from: inside it the owner may right-click the door to manage and sell at the plaque; outside it the client answers "You must be inside a plot or house to use that." and "Your attempt to sell this plot has failed."
- **A currency of its own** is an item, an `alternate_currency` row, and its two names under the currency's id, type 17 for one of it and type 18 for more, each as a `db_str` row and as a line of the client's `dbstr_us.txt` (`export_client_files` writes the file). A cost offers it as a second option (`real_estate_cost_items`, `sub_key` 1).

### X1. A regular zone as a house or guild-hall interior

- **Client support:** Yes with data for houses. Guild halls need a 4-byte eqgame.exe zone-table patch for the guild bank, or hosting on the four flagged hall zones.
- **Why:** Housing code reads no zone id, zone flag or instance (Z1, Z15; Live the same, Z16), so a regular zone is a house interior with data only: standing-in falls back to the current property (PM2), placement to the {house id, 0} pair (PM8), furniture, exteriors, the pool and NPC items load on demand in any zone (A1, A3, A10). Limits: the guild banker needs zone-table flag bit 31 (Z4), and front-door models live only in their own interiors' archives (A17).
- **The server must send:**
  - Host: one of RoF2's 522 registered zone ids with its files installed (Z2), at a housing version whose geometry header fields come from that zone; zone lines per Q6 (EXT-8).
  - Catalog: house or hall definition type 3 or 2 (never 1), dz_id != 0, region_id 0 (CAT-6).
  - Records as 0x63fd (REC-1): the house or hall parented to its Plot or Guild Plot, that plot and its neighborhood; then 0x6fd0 = the house or hall (EXT-9).
  - Regions: the empty 0x49df (REG-2); no interior region (EXT-2).
  - Placement: every 0x626e ends with {house id, 0}; the server bounds 0x711a positions (PLC-13).
  - Then lists A/B/C, 0x1cef item lists, the plot's access list, and after load 0x1045 and NPC spawns with their binding (ZIN-3, NPC-3).
  - Doors: a type-161 exit with a loadable uppercase model (Q7, EXT-12, DOR-10); /leaverealestate from any zone (INT-10).
  - Halls: server-side guild-bank ownership (ACC-6); the hall descends from its Guild Plot, which also makes trophy opt-in work (EXT-16).
- **Client file patches (patcher):** None for houses. Optional: on-demand lines for the standard front-door models (Q7 b). For halls on unflagged zones: the eqgame.exe flags immediate (Q5 a, EXT-13).
- **Blockers:**
  - The class-66 Guild Banker and /outputfile guildbank do nothing outside 345/737/738/751 without an eqgame.exe zone-table patch; no server data can set the flag (Q5). The server's half is built: any zone that hosts a guild hall gets a guild bank. Tried on peridothousing 2026-12-23 in a Plane of Hate guild hall as a level 1 guild leader: the banker is silent in the client as shipped; with bit 31 set in its memory for zone 76 he opens the bank, which took, moved and gave back an item. The guild trophies' opt-in works there with no flag.
  - A door without a loadable model is dropped and can't be clicked: the standard front doors are on-demand lines of Peridot's `OnDemandResources.txt` (`content/onDemandPeridotModels.txt`, Q7), so they draw and take clicks in any zone (seen in the Plane of Hate).
  - Live-only interiors 774/786/850/877 are not in RoF2's zone table (Q12).
- **Open questions:** none; Q9 in the testing phase, Q12 in final polish.

### X2. A regular zone map as a neighborhood

- **Client support:** Yes with data plus one client text file for the border, pad and portal models. No eqgame.exe change.
- **Why:** Plots exist wherever the server sends regions and plot records (PM3, Z18); a type-5 current property gives the 212 camera, Plot Search and Locate (Z8, PM12). The neighborhood's own door models are on no on-demand list, so outside the neighborhood (and katta for borders) they need a client text file (Z13, A9, DZ4).
- **The server must send:**
  - Template zone registered and installed; a zone row per housing version (EXT-8).
  - Neighborhood definition type 5, dz_id != 0, region 0; plot and guild-plot definitions (types 4, 8) with region ids unique in the instance (EXT-10, CAT-6).
  - Every zone-in: records as 0x63fd, 0x6fd0 = the neighborhood, 0x49df boxes for the plot region ids.
  - 0x626e lists: per-region codes plus a final {neighborhood id, nonzero}.
  - Doors: type-160 borders, 159 portal, 57 pads with loadable uppercase models, state 0, at most 256 ids and 500 doors per version, mapped by (zone, version, door id) (DOR-3, DOR-10, EXT-11).
  - OP_ClickDoor 159/160/57, the 0x218c Go and 0x2691 routed by the property's host (EXT-22).
  - chr list lines for zone-only race spawns (EXT-15).
- **Client file patches (patcher):** Border, pad and portal models per Q8 (recommended: OnDemandResources.txt lines). Optional maps/<zone>_N.txt plot layer (Q10).
- **Blockers:**
  - None left: border, pad and portal models are on-demand lines too (Q8), and placed EQG objects collide in an S3D zone (EXT-4).
- **Acquisition:** in the random pool by listing its definition in Housing:RandomNeighborhoodDefinitions, or created by a per-template writ (EXT-33).
- **Open questions:** none; Q10 in the testing phase.

### X3. Housing plots in a public zone at instance 0

- **Client support:** Yes with data plus the same client text file as X2. No eqgame.exe change.
- **Why:** The client never reads the instance (Z15) and picks zone files by id only (A7), so X3 is X2's data at instance 0. What is new is which current property a public zone sends: Live sends none there (DZ18, PM23). Regions and records outlive zoning (Z10, PMv2), so every other zone must clear regions.
- **The server must send:**
  - The same plot data as X2 at instance 0; door rows at version 0 within the limits shared with the zone's own doors (DOR-10).
  - One Regular Zone (type 1) root per housing-enabled zone, sent as 0x6fd0, with the zone's plots and apartments under it (Q4, EXT-14).
  - The empty 0x49df in every other zone and while dormant (REG-2, EXT-21).
  - The header stays the public zone's; upkeep tuned by the zone's ruleset (EXT-1).
- **Client file patches (patcher):** As X2 (Q8); every visitor to the zone loads them.
- **Blockers:**
  - The same client text file as X2 (Q8).
  - Public-zone side effects (camera, entry line, Plot Search) are owner choices (Q4, Q11); dormant doors stay visible and do nothing (Q11, decided).
- **Gating:** custom alternate currencies in the plot's prices and upkeep (EXT-31).
- **Open questions:** none; Q11 in the testing phase.

### X4. Apartments

- **What it is (owner):** a door, object or portal on a building in a regular zone leads to a house the player bought there. The interior may be a standard interior, a reused zone or a new zone. An apartment is a plot with a fixed, pre-built house or guild hall that is never picked up and never joined by another. Its placement caps run from none to a normal plot's, items and NPC items (pets) alike: no placement at all, a few items on the building's wall or a small yard, or a normal yard around an existing building, such as the empty farmhouses with yards in some cities. A quest script on the door may drive it, and a plaque on a wall may open the housing menu. Not listed in the Neighborhood window or Plot Search.
- **Client support:** Yes with data and server code. No client file or eqgame.exe change.
- **Why:** A door click carries only the door id, and the server decides the property (OP_ClickDoor 0x3a8f; the client reads no region, model name or current property, 0x511d70). Any door whose model loads is clickable, a wall plaque included. The server can open the Purchase window for any vacant plot from anywhere; nothing in the client checks position (0x5b1890, 0x74d4e0). Manage needs the player to be on the plot: inside the interior that is Live's own state (0x6fd0 = the house plus the plot record), and outside it takes a small plot region at the plaque. The fixed house needs no placed item: owner, permission and upkeep checks climb the parent chain, and entering never needs 0x218c.
- **The server must send:**
  - A Plot or Guild Plot definition per apartment (types 4 and 8 are the only ones the client's plot paths accept) with its own region id, and a fixed house record under it with no placed item (EXT-26).
  - Records in full (0x63fd); the zone-in 0x6fd0 names the zone's root (Q4).
  - Doors as type-161 and plaques as type-160 doors, both keyed by door id, with a region about them for native Manage and Sell (EXT-27).
  - Purchase: 0x2691 kind 4/8 with openPurchase on the click; the purchase reply must not open Manage on the wrong plot (EXT-29).
  - Nothing about apartments in the 0x2691 search and Neighborhood lists.
- **Server rules:** caps, no yard placement on a no-yard apartment, and no pickup, storage or move of the fixed house; the client leaves Place enabled (0x72fc60), so the server refuses (EXT-26).
- **Missing:** housing entry points quests can call (EXT-28).
- **Open questions:** none; the tests are EXT-30.
- <sub>Sources: owner (Q3) · workflow wf_9124c95d-1b1</sub>
