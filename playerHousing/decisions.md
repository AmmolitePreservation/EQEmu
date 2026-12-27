# Player housing: decisions

**The owner's rule.** Live's data and client dictate the implementation: where Live shows how something works, Peridot does it that way and there is no question. The exceptions are the owner's extra features (serverPlan.md X1-X3 and D12): **X1** a regular zone as a house or guild-hall interior, **X2** a regular zone map as a neighborhood, **X3** plots in a public zone at instance 0, and from the custom-zones discussion **X4** apartments and per-template neighborhood writs. Questions remain only for those extras, for things RoF2 lacks, and for server-internal choices Live can't show.

Open work is in Jira, project EQPOP (https://unseencolor.atlassian.net/jira/software/c/projects/EQPOP/boards/6), under the epics EQPOP-4 to EQPOP-10. The keys these documents cite (AUD-49, PLC-7, UPK-3 and the like) are entries of the worklist this folder kept before Jira: an open one is a Jira issue with the key in its title, and a closed one, with what it established, is in the worklist's last version, https://github.com/AmmolitePreservation/EQEmu/blob/8312268d0/playerHousing/worklist.md.

**Source tags.** Plain keys (G1-01, C3-25, report:..., serverPlan:NNN, summary:...) are the two item files' keys and sources. `XA:<id>` is a verified X1-X3 analysis finding: Z = zone gates, A = assets, PM = property model, DZ = doors and zone-in; a `v` suffix (PMv1, Av2, DZv3, Zv1) is a verifier's added finding. `check:` is a code fact re-read for this merge at HEAD 56e2ac4d9.

## Owner decisions

- **Server-internal choices follow Live too:** where the evidence shows how Live is built (not only what the client sees), Peridot mirrors it. Q2 was settled this way.
- **Client workarounds are marked:** any server-side stand-in for something RoF2 lacks carries a one-line code comment naming the client limitation.
- **Phasing.** The standard system runs natively on the RoF2 client with EQEmu code, at parity with Live. Client modification is undesired until the custom features (X1-X3), and acceptable only then. Client tools in the style of clearcoat/scarab are a late-term last resort, decided as late as possible. Each client data file Live parity needs is its own question (Q21-Q26).
- **Q1, build:** one build at the end, with no stubs or temporary code written to make it compile. The system lands holistic and complete; BLD-1 and BLD-2 close only through the full implementation.
- **Q5, guild bank outside the four flagged hall zones:** an early polish item, after the standard system. Standard halls (345, 737, 738, 751) carry the flag, so Live parity works there natively.
- **Q8, border, pad and portal models outside the neighborhood:** an early polish item, after the custom zones exist. The standard neighborhood loads them through its own asset list, so they must work there natively (DOR checks).
- **Housing scenarios (custom-zones discussion):** (1) Live's neighborhood; (2) custom neighborhood templates (X2), each either in the random pool or created by a one-shot writ, for example a raid reward (EXT-33); (3) fixed, persistent plots in regular zones (X3), from slums to gated premium spots; (4) apartments (X4). Any plot's house may lead to a standard interior, a reused zone or a new zone (X1). Only (1) and (2) are listed in the Neighborhood window and Plot Search; the rest are found by exploring and quests. Their records still reach every client in the zone, so MQ can see them; accepted.
- **Brand-new zones:** client patches that add to RoF2's zone table, through a minimal client toolset or a MacroQuest plugin (EXT-34). Reused zones need none.
- **Gating:** buying or keeping a special property can require custom alternate currencies, through the per-currency cost items (EXT-31).
- **Configuration over code:** a housing zone's forage, fishing, weather, zone lines and doors are data per housing version, authored like any zone (Q6, Q7).
- **Remaining extras questions:** content (Q9-Q11) in the implementation testing phase, after the build compiles and standard housing works; Q12 with the final polish item.
- **Client data files:** a model RoF2 already ships is made to work, and a text-file change through the patcher is acceptable for that (Q21, and by the same rule Q22 and Q23). The first pass makes only RoF2's own content work. Models from Live are added at the very end of polish, as the final item (Q13, and Live's files in Q12).
- **Code reconciliation (2026-10-19, codeReconciliation.md):** match Live wherever the research establishes it, without asking (transfer offers are a same-zone 300 s timer in the zone, no table); no interior placement bound; each plot's definition carries a configurable exit point; when a character matches several access entries the most permissive group wins, and an explicit deny (none exists in Live's lists) would beat it; guild plots use the 90-day reclaim, a deposit does not reschedule the next charge, a deleted owner's expired plot is reclaimed at the next charge.
- **Trophies last (2026-10-19):** personal and guild trophies are the final implementation item, outside the first build; until then trophy items place as ordinary items with no benefit (codeReconciliation.md).
- **Personal-Tribute Master (2026-10-20):** class 63, RoF2's tribute master class; Live's 74 doesn't exist in RoF2 (NPC-9).
- **Item adoption (2026-10-20):** every item in Peridot's table that Live lists as placeable takes Live's housing columns, whatever Peridot's own mask (11,095 items, 9,119 newly placeable); stats and other columns never change; Live items Peridot lacks are not added (ITM-1).
- **Mass item reconciliation with Live:** a polish item, after the standard system. Source: the full items.txt (144,616 Live items, 315 columns; itemsTxt/SOURCE.txt has the URL and checksum; only the housing extract is kept), checked against our full client records (7,055 of Peridot's 117,944 items). Our dumps cover 17,889 Peridot items (15.2%), most with housing columns only.
- **Expansion gating (2026-10-21):** housing is gated the way EQEmu gates any content, by min/max expansion on its rows, with no content flag. All of it, personal and guild housing alike, ships as fully working housing as of House of Thule (17). Items need no gate: every way to obtain one (vendor rows, drops, quests) is gated by expansion. Peridot's PoP-era server runs it through its own Peridot-only SQL that lowers the expansion ranges, outside the housing migration. Shipping player housing at House of Thule (17) and guild housing at Veil of Alaris (18), as Live did, is a polish option (DOR-18).
- **Guild hall teleport services (2026-10-21, REU-1):** quest scripts, not housing C++. The Teleportation Assistant and Device and the classic Guild Hall's Zeflmin Werlikanin and #Porter share one Lua module with a short script per NPC; the hall is data. An alignment follows Live (owner, 2026-10-21): it lasts as long as the hall's zone runs and ends when the empty hall's zone shuts down (NPC-32), with no 1-day expiry; whether Live ends one in a hall that never empties is a polish check (NPC-33). The keys and alignment tables, the teleport role column and that part of housingGuildServices.cpp go (NPC-31). The classic hall's scripts are fixed to match Live. Housing's quest scripts live in AmmolitePreservation/projecteqquests (moved from PhoenixCampfire on 2026-10-21; a private copy of ProjectEQ's, at its 2025-09-17 head).
- **Live research method:** every Live check, timed or not, runs through a Live build of claudelink driving a copy of the Live client, on the owner's non-GM test accounts (MacroQuest for movement, screenshots and purchases). Building it is PRC-6.
- **Guild Regeneration Pool (2026-10-21, REU-2):** EQEmu's auras, not housing's own aura code. EQEmu's FullyScripted aura type gets written and a stationary aura can run with no owner; the pool is an auras row plus a quest script that checks Receive Buffs and prints Live's two lines; housing keeps spawning it at the pool and the menu's Activate and Deactivate (NPC-34). Whether a deactivated pool stays off after its hall shuts down, and whether pets and mercenaries get the buff, are polish checks, not blockers (NPC-35).
- **Housing doors (2026-10-22, REU-3):** a column on EQEmu's doors table, as dz_switch_id is, not housing's own real_estate_doors table: each door row carries Live's RealEstateDoorID, and housing answers a door by its open type (159-161) or a non-zero id (DOR-19).
- **Neighborhood writs (2026-10-22, REU-4):** an EQEmu item script, not housing's own writ table and spell hook. The writ's script checks the guild and rank and calls a housing quest API call that makes the village (EXT-36). Not a spell script: the writ casts Live's shared 'Use Ability' (7652, 69 items on Peridot), whose event can't tell the writ from the others and fires after the charge is spent.
- **A character saved in a discarded copy (2026-10-22, REU-5):** EQEmu's character_instance_safereturns, its per-character record of where to go when the instance you logged out in is gone, gains a property id; not housing's own table and not a data bucket (each process caches buckets apart, so a zone's write misses world's login read). The row is written at zone-in, as EQEmu writes its own (INT-32).
- **Housing's on switch (2026-10-22, REU-6):** no Housing:EnableHousing rule. Housing's background systems (upkeep, the copy sweep, the neighborhood balance) always run, and the min/max expansion on its rows gates everything a player can reach (BLD-4).
- **The copy sweep (2026-10-23, REU-7):** housing keeps its own copy lifecycle, not EQEmu's instance expiry: a copy ends when its zone shuts down after Live's empty delay, and world's sweep discards a copy whose zone crashed or never started. EQEmu's expiry is a clock that moves the players inside out, not an empty timer. The lifecycle's two bugs are fix items (INT-33, INT-34).
- **Selling refunds no price (2026-10-23, STT-13):** no Housing:SellRefundPercent rule; a sale refunds none of the purchase price, as on Live (D6), and nothing records the price paid (STT-14).
- **Poll rules (2026-10-23, POL-4):** one vote per account on every poll, cast or changed from any of its characters, with no plot-ownership requirement; results show as running totals while a poll is open, unless the poll keeps them unpublished. The other first-pass rules stand: a property vote names the occupied plot the voter stands on and skips an opted-out one, ties share a rank, a prompting question poll opens the vote window, and the unknown fields go out as 0 (POL-5). Polls stay in the first build and are tested there; Peridot creates and runs them in game with `#realestate poll`.
- **Trophy tribute data (2026-10-23, REU-8):** EQEmu's tribute tables, extended with care, not housing's four trophy tables: trophy tribute is Live's second tribute set on the same definitions and currency. EQEmu's own saves rewrite whole rows, so each one that would drop or zero the trophy data is fixed with the columns; the guild edit lock is world's, not the database's (TRO-8). Decided ahead of build step 8 because it shapes the one migration.
- **Neighborhood window filters (2026-10-23, PAT-2):** no UI patch. RoF2's Neighborhood window keeps its stock start, the six Show filters unticked until the player ticks them; the patcher ships no UI file.
- **Client text files (2026-10-23):** eqstr_us.txt is driven like dbstr_us.txt, through EQEmu's own client-file tooling (Spire is not in scope): an eq_str table that import_client_files fills from RoF2's file, content SQL alters (13333/13334) and export_client_files writes whole (PAT-8). PAT-1's dummy labels are db_str rows exported the same way. The patcher ships only files no table drives: the two Resources lists and Live's guildlobby.eqg.
- **Client files repo (2026-10-24):** the finished files no table drives go to the private repo AmmolitePreservation/eqemu-client-files, laid out per client folder (rof2/Resources/OnDemandResources.txt, rof2/Resources/GlobalLoad_chr.txt, rof2/guildlobby.eqg; guildlobby.zon is byte-identical in both clients), built by tools/makeClientFiles.py from a clean RoF2 install and Live's client (PAT-9). A launcher or patcher reads that repo later; until then the test client is updated by hand from it.
- **A faulty item never disables housing (2026-10-24):** EQEmu does not switch off a subsystem over bad rows, and neither does housing: an NPC item without a usable real_estate_npc_items row, a row naming a missing NPC type or a bad race tag, a stray action or a bad aura item is logged as an error and that item is left unplaceable (the client's 0x24, 'You can only do this with placeable items'); only faults of the catalog's core (definitions, costs, regions, templates, an unreadable table) keep the catalog invalid and housing off in the zone.
- **Live research when the work needs it (2026-10-26):** a Live check runs whenever the work needs Live evidence that the existing dumps do not give; the time-bound ones (RCL-2, UPK-6, REC-20) keep their dates.
- **Unknown behaviors follow Live (2026-11-19, AUD-10):** where Live's behavior is unknown and a Live check can reasonably reproduce it, Peridot waits for that check rather than adopt an interim rule of its own (owner: 'live is our north star for any unknown behaviors that we can reasonably replicate in live'). A guild deleted while it owns a guild plot or a village does what Live does, read by AUD-62, with RCL-4's recipient.
- **A GM's sale of someone else's plot pays the owner (2026-11-19, AUD-27):** the sale goes through, and the plot's escrow goes to its owner (a guild plot's to the guild's leader) by parcel, not to the GM.
- **Housing:EnableUpkeep off pauses upkeep (2026-11-19, AUD-37):** the time while the rule is off is free; nothing is charged, stamped or reclaimed until it is on again.
- **Trophies before go-live (2026-11-26):** personal and guild trophies are built and tested before housing reaches Peridot, as the last build step; housing's migrations can be edited in place only until then.
- **The Live checks that decide behavior come before go-live (2026-11-26):** the hold of 2026-11-18 is lifted and Live clients are available again. The checks that decide what Peridot does (C:\Onyx\reports\liveEverquestHandoff\housingLiveChecks.md lists them by session) are read and built before housing reaches Peridot; wording, tuning and time-bound checks may follow it.
- **Marketplace housing is sold for coin (2026-12-23):** what Live sells only for Daybreak Cash, the Grand and Palatial guild halls among it, is sold in the neighborhood at a base of 100 platinum a Daybreak Cash, by a vendor of Peridot's own in the meeting hall (Tobbin Farhaven, `sql/marketplaceVendor.sql`), who also sells the houses Live never sold (Q14). An item another merchant already sells stays with that merchant at that price: Pagus Nonad's Manors are the Marketplace's.
- **Guild banners after go-live (2026-12-23):** guildBanners.md's design waits until housing is on Peridot.
- **Live checks through the EverQuest session (2026-11-16):** the Live clients belong to the EverQuest session since 2026-11-16. A Live check is asked of it (C:\Onyx\reports\liveEverquestHandoff\housingLiveChecks.md holds the requests), it fits the check in when it is not in the middle of something, and its results are written here. Spending Pariator's platinum on what a check needs stays allowed.
- **GUIDs first (2026-10-25):** the work is now GUIDs and PlayerHousing, equal peers, GUIDs first. Live-style item GUIDs were built on their own branch, `guids` (from `main`'s tip 6fedcae84, with the `rof2` branch under it), with their own migrations (9326 to 9330), design doc in its `guids/` folder, and tested on peridotguids. `guids` is merged into `housing` (2026-11-10, 588795685) and migrated on peridothousing. Housing is reworked on top of real GUIDs as one build (REC-16 to REC-19, MNU-12, DOC-39; the owner's go 2026-11-10: housing uses GUIDs properly, no working around them). It is built and runs on peridothousing on a fresh database (PRC-13), where the Chunk 8 shakeout restarts from peridothousing.md's "Chunk 8 in game".
- **Ready, and every readable Live check before it (2026-12-02):** the owner asked for every loose end closed, the implementation, the testing and the Live checks finished, and housing launched when it is ready ('comprehensive fixes toward a live state is the goal'). So every Live check that can be read is read before go-live, the after-go-live list of 2026-11-26 included; only what the calendar decides (RCL-2, RCL-4, UPK-6's later notices, NPC-33) may follow it. The order is 'The road to Ready' below. Polish and the extras stay out until standard housing is free of bugs (2026-11-18).
- **A hall of our own for the hall reads (2026-12-02):** the guild hall checks run in a hall of Claude's own guild on Live, not in The Templar's; the owner gives platinum on request. A free account cannot found a guild, buy a guild plot or deposit into one, so those three acts need a paid account the owner names free. It exists since 2026-12-03: Kiln Wardens, founded by an alt on anastrel (the owner: 'anastrel is free, use an alt though not her'). Its new plot's list carried Live's default masks, Everyone to Owner: 0, 3, 803, e03, 1f87, 1f87, 0, the masks Peridot gives a guild plot.
- **guids RES-8 last (2026-12-02):** after every other loose end, small fix and Live comparison.

## Questions and their outcomes

In order: process and foundational first, then the extras (structure before content), then what RoF2 lacks, then server-internal choices.

### Q1. Build once, or build and validate per stage (decided)

- **Decided:** (a) one build at the end, with no stubs or temporary code to make it compile.

- **Question:** Build once after everything is written (serverPlan.md:9, :609-616), or build and validate after each of chunk 8's stages (:620-634)? Neither zone nor world links today (BLD-1, BLD-2).
- **Options:** (a) one build at the end; (b) build and validate after each stage.
- **Recommendation:** (b), starting with BLD-1/BLD-2 and the other BLOCKING items, so each stage's checks run on code that links.
- **Why Live can't dictate it:** A process choice with no client-visible effect.
- <sub>Sources: pending:build-once · summary:s6-owner-decisions-build · serverPlan:9 · serverPlan:609</sub>

### Q2. Interiors: instance rows or dynamic-zone templates (settled by Live)

- **Settled by Live:** neither option as written. Live never keeps an instance per property: entering a property with no running copy starts a fresh copy of the template zone its definition's dz_id names; everyone permitted shares it while anyone is inside; it is discarded some time after it empties and the next entry gets a new id; placed items belong to the property (captures.tsv: house 117754115 661 -> 718 -> 1411, hall 65484252 five ids, hall 63846974 one copy with 51 players over 32 h; the 2010 launch notes: 'If any neighborhoods empty out completely, they will be shut down'). The client never treats these as dynamic zones. Peridot mirrors it with plain EQEmu instances on Live's lifecycle (INT-12 to INT-15), not EQEmu dynamic zones (members-only entry, expiry and kick timers, safe return: none of which Live's housing shows).

- **Question:** How does the server host house and hall interiors (and X1 interiors)?
- **Options:** (a) plain instance_list rows per house, never expiring (D3 as written); (b) dynamic_zone_templates keyed by Live's dz_id (houses 23000-23005/23015-23021, halls 35633-35642, neighborhood 20504) with never_expires.
- **Recommendation:** (a): entry points already live in entryPoints and T21, and DZ adds expedition semantics housing doesn't need. Then align D3 (:137), consequence 2, the schema, S10 (:563), serverWork S10 (:124) and summary section 6.
- **Why Live can't dictate it:** Internal to the server: the client receives dz_id either way.
- <sub>Sources: G1-17 · C1-41 · report:question-5 · report:crosschunk-11 · report:planfix-serverWorkS10 · report:planfix-instanceCeiling</sub>

### Q3. X1 parenting: real plots only, or virtual plot parents too (decided)

- **Decided:** (a) for every plot scenario: Live's neighborhood, custom templates (X2) and fixed plots in regular zones (X3). Standalone estates become apartments (X4): plots with a fixed house, reached through doors or plaques in regular zones, with anything from no yard to a normal one.

- **Question:** Must every X1 interior be a house or hall item placed on a real Plot or Guild Plot (Live's model, the plan's), or may there also be standalone estates with a "virtual" Plot/Guild Plot record (no region, maybe no host zone)?
- **Options:** (a) real plots only; (b) also virtual parents.
- **Recommendation:** (a). The client needs a Plot or Guild Plot ancestor for owner (0x4d6b10), permissions (0x4ff613), Manage (0x747e50) and upkeep (0x5b4780); (a) needs no new record kind.
- **Why Live can't dictate it:** X1 is the owner's extension; Live has no regular-zone interiors.
- <sub>Sources: XA:PM17 · XA:PM4 · XA:Z18</sub>

### Q4. X3 zone root, 0x6fd0 and plot groups per zone (decided)

- **Decided:** (b), type 1. Housing is switched on in the normal zone itself (instance 0) by data: a Regular Zone (type 1) definition naming the zone at version 0, and one root property row on it, whose name the server takes from the zone's long name when it sends the record (the row's name stays empty). The zone's plots and apartments are children of the root through the existing parent_id; no new column. At zone-in the root goes out with its children and as 0x6fd0. Camera and entry line stay the zone's own, Locate works, Plot Search refuses there (found by exploring). The server refuses placement outside a plot, including the two Regular Zone items (Candy Dish, String of Bones). EXT-14.

- **Question:** What is the public zone's current property, and may one zone (X3, or one X2 map) hold several neighborhoods or plot groups?
- **Options:** (a) the world neighborhood (type 5) as 0x6fd0: Plot Search and Locate work, but every player in the zone gets the 212 camera instead of 53 and possibly the neighborhood's name in the entry line (0x518a70, 0x53d2a8); one group per zone, or re-send 0x6fd0 as players cross areas (safe: 0x6fd0 replaces the record and keeps its access list and items); (b) a Regular Zone (type 1) or Town (type 6) root named after the zone, neighborhoods or plots under it (neighborhood dz 0): camera 53, entry line unchanged, several groups per zone, Locate works, Plot Search refuses (eqstr 8078); (c) no 0x6fd0 (Live's -1/10 in public zones): world-plot region ids must be unique across every neighborhood a client may hold (first match wins, 0x4b3149); Plot Search, Locate and the placement fallback are lost.
- **Recommendation:** (b) with type 1 (the client already names its placeable bit "certain open zones", eqstr 6415; placing outside plots stays refused for all but 2 items, as in a Live neighborhood). Use type 1 for nothing else.
- **Why Live can't dictate it:** No Live precedent: Live sends no current property in public zones (bazaar, PoK, guildlobby, guildhall all -1/10) and has no type-1 or type-6 records.
- <sub>Sources: XA:PM10 · XA:PM11 · XA:PM12 · XA:PM13 · XA:PM15 · XA:PM22 · XA:PM23 · XA:Z8 · XA:DZ18 · XA:Zv1</sub>

### Q5. X1 guild halls in regular zones: the guild bank (decided)

- **Decided:** early polish. Extend the guild banker to the housing host zones after the standard system; standard halls work natively.

- **Question:** A class-66 Guild Banker opens the guild bank only in a zone whose compiled-in zone-table flags carry bit 31 (345, 737, 738, 751); elsewhere the click silently does nothing (0x67e5d0 -> 0x7dc710), and /outputfile guildbank refuses. No server data can set the flag. What do X1 halls do?
- **Options:** (a) patch eqgame.exe: set bit 31 in each host zone's flags immediate (4 bytes; every instance and version of that zone becomes a guild-hall zone, inert in public copies with no class-66 NPC); (b) host X1 guild halls only on 345/737/738/751 and use regular zones for houses only; (c) X1 halls without a guild banker.
- **Recommendation:** (a) if the patcher will ship eqgame.exe anyway; otherwise (b). Houses are unaffected either way.
- **Why Live can't dictate it:** X1 is the owner's extension, and RoF2 has no runtime writer for the flag (Live's 0x1406b2ac0 sets only flagsHigh bit 0).
- <sub>Sources: XA:Z4 · XA:Z6 · XA:Zv5 · XA:A16 · XA:DZ12 · XA:PMv3</sub>

### Q6. X1/X2 housing-version zone data: header flags and zone lines (decided)

- **Decided (1):** Live's housing values for bind and the rest; weather is the housing zone row's own (the source zone's by default, any custom weather kept); forage and fishing are per housing zone, authored as data, none unless authored (EXT-24, EXT-25). Configuration, not code.
- **Decided (2):** configurable like any zone, through EQEmu's zone_points (EXT-8). The owner's default is (c), each line's normal destination; an author may send a line to the property's exit (a) instead, if that design stays simple. It is a script of the housing version, with no code of its own (extras.md, Making one).

- **Question:** Geometry fields always come from the source zone. For the rest: (1) which non-geometric header flags (ZoneType, bNoBind, forage and fishing tables, weather)? (2) what does a zone line inside a private copy do?
- **Options:** (1a) Live's housing values (ZoneType 1, bNoBind 1, forage and fishing -1; neighborhood weather for X2); (1b) the source zone's values; (2a) send the player to the house's yard (X1) or the neighborhood exit (X2); (2b) cancel quietly; (2c) map each line to its normal destination.
- **Recommendation:** (1a) and (2a): a private copy then behaves like Live's interiors and neighborhood, and (2a) matches /leaverealestate.
- **Why Live can't dictate it:** Live has no regular-zone interiors or neighborhoods.
- <sub>Sources: XA:DZ14 · XA:DZ20 · XA:DZv8</sub>

### Q7. X1 exit: door row and its model (decided)

- **Decided:** (b), on the condition that a client text file is all it takes. It is: a door's actor lookup (0x510960 -> 0x48b710 -> EQGraphicsDX9 0x10059e70) falls back on a miss to the on-demand map built from Resources/OnDemandResources.txt (0x1005a8f0, 0x1005a5d0), loads that EQG synchronously and retries (workflow wf_7e94dda4-f51, DZ4 verifier). Door rows are data per housing version like any zone; authors may also use models the zone loads (a). EXT-12 confirms it in testing.

- **Question:** How does a player leave a private-zone interior, and with which door model? Standard front-door models exist only inside their interiors' archives, and a door with no loadable model is dropped and unclickable.
- **Options:** (a) a type-161 door at the housing version using a model the host zone already loads, or an on-demand IT model; (b) the same with on-demand lines for the standard door models (e.g. 'phinterior1a1.eqg^OBJ_DOOR_PLHA.MOD^OBJ_DOOR_PLHA_ACTORDEF^EQGM'; Live uses this form for dragonhouseinta's doors); (c) no door: /leaverealestate only.
- **Recommendation:** (b): Live's look, and right-click Manage works on any type-161 door (0x53826b); (a) where a fitting host-zone door exists.
- **Why Live can't dictate it:** Regular zones have no house front door; Live has no precedent.
- <sub>Sources: serverPlan:201-exit · XA:A17 · XA:Av1 · XA:Av2 · XA:Av3 · XA:Z11 · XA:DZ3</sub>

### Q8. X2/X3 border, pad and portal models (decided)

- **Decided:** early polish, delivered when the custom zones are built; option (a) stays the recommendation. They must work natively in the standard neighborhood.

- **Question:** OBP_LOTSQUARE/OBP_GUILDSQUARE (stonesquare.eqg), the pads and teleflinger (phteleporting.eqg) and OBJ_VOIDPORTAL (voidportal.eqg) are in no on-demand list; only neighborhood and katta load stonesquare, 15 zones load voidportal. Without the model the plot sign is gone and can't be clicked. How are they delivered?
- **Options:** (a) global OnDemandResources.txt lines for those models: one client file covering every host zone (Live's form for door models in dragonhouseinta); (b) a <zone>_assets.txt per host zone (Live's form for stonesquare in neighborhood and katta); (c) only host zones that already load them (katta for borders; the 15 for the portal), or models the zone has (e.g. ecommons POST, MONU1); (d) plots without border doors (no sign to click).
- **Recommendation:** (a).
- **Why Live can't dictate it:** Live never hosts plots outside its neighborhood zone.
- <sub>Sources: serverPlan:489-assets · serverPlan:211-borders · XA:Z13 · XA:A9 · XA:DZ4 · XA:Av1 · XA:Av3 · XA:DZv1 · XA:DZv2</sub>

### Q9. X1 content: which zones become interiors (deferred past go-live)

- **Deferred:** the starter set (Q11) uses Live's own interiors; other zones as interiors are Jira EQPOP-123.

### Q10. X2 content: which maps become neighborhoods (deferred: testing phase)

- **Deferred:** the owner decides at the testing phase; the question, its options and the recommendation are Jira EQPOP-124.

### Q11. X3 content and public-zone policy (decided)

- **Decided (owner, 2026-12-27):** the first public places are the Qeynos starter set, all thirteen: four apartments, five apartments with yards and four plots in North and South Qeynos, the Qeynos Hills and West Karana (`qeynosStarterSet/README.md`), live from go-live on. Yards there are open ground.

### Q12. Special houses RoF2 can't load (decided)

- **Decided (owner, 2026-12-20):** filed for a later client in beyondRoF2.md; nothing is built in their place.

- **Question:** Hive of the Bixie (def 43, deed 85369, IT60022, plhbixieint 774), The Wayward Lady (44, 72299, IT60153, plhpirateshipint 786) and Aureate Chalet (47, 174145, IT102717, dragonhouseinta 877): RoF2 has neither the exteriors nor a zone-table entry for the interiors (the real bound is the zone table, not 'ids 1-767', which is the ZoneGuide table).
- **Options:** (a) X1 substitute interior (a regular zone or an unused RoF2 interior: phinterior1b1-1b3, 1c1, 6a1-6a3, phinteriortree3br, plhogr*, plhdke*) with Live's exterior archive plus an on-demand line, or an RoF2 exterior; (b) ship Live's interior files under an existing zone id's short name, or patch eqgame.exe's zone table; (c) drop the three.
- **Recommendation:** (c) for now; revisit (a) once Q13's test shows RoF2 loads a Live EQG.
- **Why Live can't dictate it:** RoF2 lacks the zones and models Live uses.
- <sub>Sources: G1-21 · C1-60 · report:question-19 · report:planfix-specialHouses · serverPlan:517-special-houses · overlap: audit G1-21 · XA:A6 · XA:Z2 · XA:Z17</sub>

### Q13. Live models RoF2 lacks (decided)

- **Decided:** no Live models in the first pass; adding them is the final polish item. What RoF2 lacks is filed for a later client in beyondRoF2.md (owner, 2026-12-20): 798 of Peridot's placeable items on 765 model tags (content/placeableModelsRoF2Lacks.tsv), the NPC item races, the three special houses and the keys to zones RoF2 lacks.

- **Question:** 2,193 of Live's 5,020 placed-object tags (221,021 placements) have no model in RoF2's files; such items render as IT63 in every zone (0x48b7da). What happens to the Peridot items among them?
- **Options:** (a) ship Live archives with on-demand lines (RoF2's DLL compatibility with newer EQG files is unverified: test one first); (b) accept IT63 for them; (c) keep them out of sale and placement; (d) remap to RoF2 models.
- **Recommendation:** Count Peridot's affected items after ITM-2 and test one Live EQG in RoF2; then decide.
- **Why Live can't dictate it:** RoF2 lacks the files Live uses.
- <sub>Sources: XA:A5 · XA:A6 · XA:A2</sub>

### Q14. Content for the interiors Live never sold (decided)

- **Decided:** built as recommended (the owner, 2026-12-23: names, prices and the seller are Peridot's to choose): `sql/unsoldHouses.sql`. Each is one deed at the Domicile's price, caps and upkeep for its room count, sold by Tobbin Farhaven in the meeting hall (`sql/marketplaceVendor.sql`). The exteriors pair with the interiors by archive name (plhogrexteriors1a1 with plhogrinteriors1a1), IT23377 to IT23388; the dragon house's is IT20161 (phexterior1d1: dragon doors, black marble, two flames). The dark elf finishes are stone, wood and metal by their textures, the ogre ones pale and dark stone. The two larger exterior sets (plhdkeeteriors5a1 to 5a3 and phexterior6a, IT23512 to IT23517) load in RoF2 too, but the zone table has no interior for them.

- **Question:** Per never-sold interior (phinterior1b1, plhogrinteriors1a1/1a2/3a1/3a2/3b1/3b2, plhdkeinteriors1a1-1a3/3a1-3a3): deed (name, price, merchant), definition id and type, caps, upkeep, display segment. Their exteriors (IT23377-IT23388, it20161, it23512-23517) are in RoF2 but not on demand (only IT20160 is). phinterior1d1 and phinteriortree are Live's (defs 30, 42; DOC-5, CAT-4).
- **Options:** exteriors: (a) on-demand lines through the patcher; (b) reuse exteriors already on demand.
- **Recommendation:** Author with Live's values for the matching room count and tier; (a) for exteriors (Live's form).
- **Why Live can't dictate it:** Live never shipped these interiors.
- <sub>Sources: serverWork:143 · serverPlan:564 · overlap: audit G1-21 (1d1 correction) · serverWork:148</sub>

### Q15. Guild-village 30-day rule (polish)

- **Deferred:** a polish question; not core to a working housing system. Checked: Live's switch is GT_AutoEviction_Btn in EQUI_GuildManagementWnd.xml with string 11035; neither the control name nor the string appears in RoF2's UI files or eqgame.exe. Until it lands, the patched 13333 (Q24) leaves out the guild-membership clause.

- **Question:** Live reclaims a guild-village plot 30 days after its owner's guild membership changes (village of 10+), applied at the next upkeep, behind a guild-leader auto-eviction option (eqstr 11035) that RoF2 has no string or UI for.
- **Options:** (a) a rule such as Housing:GuildVillageLeaveDays, default off; (b) a per-guild setting set by a GM; (c) omit.
- **Recommendation:** (a).
- **Why Live can't dictate it:** RoF2 lacks the UI Live uses.
- <sub>Sources: chunk1-missed-3 · G1-06 · report:question-2</sub>

### Q16. Trophy Collector AA (decided)

- **Decided:** (a). Base slots only (TRO-4 sets the count); the AA is a polish item needing AA data, dbstr 30195^1/^4 and a stand-in for Live's collection achievements (RoF2 ships an achievements window; EQEmu has no achievement system).

- **Question:** Live adds personal trophy slots with AA 30195 'Trophy Collector'; RoF2's dbstr has 30195 only as category 6 (a spell description), no AA.
- **Options:** (a) an equivalent AA (AA data plus patched dbstr 30195^1/^4); (b) base slots only.
- **Recommendation:** (b) until TRO-4 sets the base; then (a) if the owner wants AA progression.
- **Why Live can't dictate it:** RoF2 lacks the AA Live uses.
- <sub>Sources: chunk1-missed-2 · C1-58</sub>

### Q17. Teleflinger fling (polish) (decided)

- **Decided:** (a); built 2026-12-22. The code carries a one-line comment that the server-held armed flag stands in for Live's 0x8a99, which RoF2 has no handler for.

- **Question:** Live arms Plot Search with 0x8a99 {u8} and Go sends 0x1708; RoF2 has the sending half only (0x796c, flag +0x24c) and no arming handler, so Go always sends OP_FindPersonRequest type 4.
- **Options:** (a) a server-side armed flag set by clicking the spring (OBJ_PH_TELEFLINGER, type 57), consumed by the next plot Go with Client::Fling, cleared beyond about 50 units; (b) no fling.
- **Recommendation:** (a).
- **Why Live can't dictate it:** RoF2 lacks the arming message Live uses.
- <sub>Sources: serverWork:88 · summary:s5-teleflinger · summary:s6-polish-teleflinger</sub>

### Q18a. Augmentater: Peridot's added modes, first pass or polish (decided)

- **Decided:** (a), polish pass; the held-model list is drafted then.

- **Question:** Live's Augmentater (the guild assistants' look changer) has nine modes. The plan adds three of Peridot's own before RESET: HELMET (head slot: none, then 23 materials), PRIMARY and SECONDARY (each hand: none, then a drafted list of held models from Live NPCs' held models, npcLooks.tsv). Do they ship in the first pass or the polish pass?
- **Options:** (a) polish pass; the held-model list is drafted then; (b) first pass.
- **Recommendation:** (a): the first pass is Live parity.
- **Why Live can't dictate it:** Peridot's own additions.
- <sub>Sources: C5-52 · pending:augmentater-held-models · summary:s6-owner-decisions-held-models · summary:s5-augmentater-additions · serverPlan:404 · serverWork:76-content · overlap: audit C5-52 · pending:augmentater-look · summary:s6-owner-decisions-augment-storage · serverPlan:403 · serverWork:76</sub>

### Q18b. Augmentater: where each placed copy's look is stored (settled by Live, after NPC-18)

- **Settled by Live:** not data buckets (no scope fits a placed item: the NPC scope is the NPC type, shared by every copy, zone/mob.cpp:8457; values are untyped TEXT that quests and GMs can write; SetData discards write failures, common/data_bucket.cpp:89-96, 114-119, 141-162; nothing deletes a bucket with its item). Where the look lives follows NPC-18: kept through pickup on Live means it travels on the item (custom data, after ITM-10); lost at pickup means a table keyed by the placed row (NPC-19).

- **Question:** Live's nine modes already give each placed copy its own look (race, gender, face, hair, beard, hair color, armor material and tint, plus head material and held models if Q18a adds them), kept until RESET and re-applied on every respawn through the spawn binding (NPC-3). Where is it stored?
- **Options:** (a) a table keyed by real_estate_items.id, holding rows only for re-skinned copies; (b) columns on real_estate_items.
- **Recommendation:** (a): only guild assistants that were changed have a look, so the placed-item rows stay narrow.
- **Why Live can't dictate it:** internal to the server; the client sees only the spawn.
- <sub>Sources: C5-52 · pending:augmentater-held-models · summary:s6-owner-decisions-held-models · summary:s5-augmentater-additions · serverPlan:404 · serverWork:76-content · overlap: audit C5-52 · pending:augmentater-look · summary:s6-owner-decisions-augment-storage · serverPlan:403 · serverWork:76</sub>

### Q19. Character deletion and housing rows (settled by Live)

- **Settled by Live (RCL-3):** deleting an owner is never refused; the plot keeps its own upkeep clock, expires and is reclaimed (within about 30.5 hours of the deletion, its escrow already empty), and its placed items are lost: no mail, parcel or item reaches the account's other characters.

- **Question:** What do a deleted owner's properties, placed items, transfer offers and poll votes become? database_schema.h's character map (lines 70, 77, 78) covers only anchors and the two trophy tables.
- **Options:** (a) hard delete = reclaim (pack, release the plot); soft delete keeps everything; (b) other.
- **Recommendation:** (a), with a delete-hook test.
- **Why Live can't dictate it:** No Live evidence exists or can be captured.
- <sub>Sources: G3-15 · C3-37 · report:question-22</sub>

### Q20. Column naming rule (decided)

- **Decided:** (b), rename to Live's names, checking for collisions: one with ours is fixed on our side, one with EQEmu's is surfaced. Result: seven renames are clear (SCH-4); category -> group_id collides with EQEmu's player-group naming and is Q20a.

- **Question:** serverPlan.md:313 says columns take Live's names; eight don't.
- **Options:** (a) narrow the rule to fields unknown before Live's names were known; (b) rename region_id, purchase_cost_id, upkeep_cost_id, max_houses, category, max_pet_items, layout_origin_*/layout_heading.
- **Recommendation:** (a).
- **Why Live can't dictate it:** Column names have no client-visible effect.
- <sub>Sources: G3-08 · C3-03 · report:question-23</sub>

### Q20a. Live's groupId collides with EQEmu's group_id (decided)

- **Decided:** (a) placement_group_id (SCH-4). No housing or upstream EQEmu name uses it (git grep of peridot).

- **What the field is:** RoF2 (definition +0x40, wire field 11) treats it as a dbstr category-27 string id and only displays it, in the Purchase window's REPW_Category_Label (0x74e084 -> CDBStr::GetString 0x4866c0 with category 0x1b). RoF2's only other category-27 lookup names the groups in an item's placement text, 'This item is placeable in houses (of type: X, Y)' (0x69e9e3; the ids are the item's group list at +0x88). RoF2 links RealEstateItemGroups.txt {item, group, placeable} but never queries it, and no RoF2 code compares the definition's field with an item's groups. Stock RoF2 dbstr has one empty category-27 row, so the label is always blank. Live stores the field (+0x50, eqlib groupId) and never reads it, sends 0 on all 135 definitions, has no category label, and its dbstr category 27 is spell line names.
- **Question:** The column's name. housing_category_id is only partly accurate: 'category' is the RoF2 widget's name, not the value's; the plan already uses 'category' for the type-derived class (house 2, plot 3, crate 6); and the field is on every definition type, not only housing ones.
- **Options:** (a) placement_group_id: the group that items' placement lists name (the link is the shared string table, not a client check); (b) real_estate_group_id: Live's name made unambiguous; (c) housing_category_id.
- **Recommendation:** (a). Peridot sends 0, as Live does.
- **Why Live can't dictate it:** Live's name collides with an upstream EQEmu name.
- <sub>Sources: Q20 · workflow wf_67bb2be5-81c · eqlib 9efa0bc game/RealEstate.h:342, :365-381 · opcode2698DefinitionsAndCosts.md:54</sub>

### Q21. On-demand lines for 20 furniture models (PAT-4) (decided)

- **Decided:** (a). The models are in RoF2's own archives, so the lines ship through the patcher.

- **Question:** RoF2 ships the furniture19, furnitureiksar and lon16 archives but lists 20 of their models nowhere, so items using them show IT63 in every zone, standard ones included (6,084 Live placements). Ship the 56 lines Live's Resources/OnDemandResources.txt has for them?
- **Options:** (a) ship the lines through the patcher; (b) stock RoF2: those items show IT63.
- **Recommendation:** (a): the archives are on every RoF2 install already; the lines only register them.
- **Why Live can't dictate it:** Live's client has the lines; stock RoF2's doesn't, and the owner's phasing prefers stock RoF2 files.
- <sub>Sources: PAT-4 · XA:A5</sub>

### Q22. On-demand lines for 16 race archives (PAT-5) (decided)

- **Decided:** (a), by Q21's rule: every archive is already in RoF2.

- **Question:** NPC items using 16 races (ans, dke, dma, dvs, fie, gfo, i11, i23, lsp, mph, orb, pg3, psc, rdg, smd, t01) load only where a zone's chr list names them, so in the standard neighborhood and interiors they fall back to a human model. Live loads them on demand. Ship the 255 lines from Live's OnDemandResources.txt?
- **Options:** (a) ship the lines through the patcher; (b) stock RoF2: those NPC items look human outside zones that list the race.
- **Recommendation:** (a): every line resolves to an archive RoF2 already ships.
- **Why Live can't dictate it:** Live's client has the lines; stock RoF2's doesn't.
- <sub>Sources: PAT-5 · XA:A11</sub>

### Q23. Global chr lines for 55 housepet races (PAT-6) (decided)

- **Decided:** (a), by Q21's rule: every archive is already in RoF2. PAT-7 still measures the load cost.

- **Question:** 55 more NPC-item races exist in RoF2 only inside specific zones' chr archives. Live loads them globally (GlobalLoad.txt and GlobalLoad_chr.txt). Add 'tag,archive' lines to RoF2's GlobalLoad_chr.txt, pointing at archives RoF2 already ships, so they load everywhere?
- **Options:** (a) ship the GlobalLoad_chr.txt lines through the patcher (with PAT-7's load-cost test); (b) stock RoF2: those NPC items look human outside their home zones.
- **Recommendation:** (a), subject to PAT-7 showing an acceptable start time and memory cost.
- **Why Live can't dictate it:** Live's client loads them globally; stock RoF2's doesn't.
- <sub>Sources: PAT-6 · PAT-7 · XA:A11 · XA:Av4 · XA:Av5 · XA:Av6</sub>

### Q24. Reclaim warning text, eqstr 13333/13334 (RCL-1) (decided)

- **Decided:** (a), Live's text, delivered from the eq_str table through export_client_files (PAT-8; the owner, 2026-10-23), not a patched file. The guild-membership clause in 13333 waits for Q15 (polish).

- **Question:** RoF2's eqstr 13333/13334 (the Purchase and Manage windows' eviction labels) describe a login-based rule (90 days without the owner's login, 30 without any member's). Live's text and Peridot's rule are escrow-based (90 days after escrow expires; a guild plot below 10 members). Patch the two strings to Live's text?
- **Options:** (a) ship Live's text through the patcher; (b) stock RoF2: the windows describe a rule the server doesn't run.
- **Recommendation:** (a).
- **Why Live can't dictate it:** Live's client has the new text; stock RoF2's has the old.
- <sub>Sources: RCL-1 · report:contradiction-7 · report:question-2</sub>

### Q25. Training dummy labels, dbstr category 28 (PAT-1) (decided)

- **Decided:** (a). Ship Live's rows when Peridot's item table has the dummies, or when the dummies were released by the Rain of Fear era (RoF2's own content); otherwise they wait for the final polish item with the Live models. Peridot holds 66700-66716, so the rows ship (PRC-7), as db_str rows that export_client_files writes (the owner, 2026-10-23), not a patched file.

- **Question:** The training dummy's menus use dbstr category-28 rows 100-106, 200-205, 300, 400-407 and 500-504, which RoF2's dbstr_us.txt lacks entirely (45 Live dummy menus use them). Ship Live's rows?
- **Options:** (a) ship the rows through the patcher; (b) relabel the actions with strings RoF2 has; (c) leave the dummy's actions out.
- **Recommendation:** (a).
- **Why Live can't dictate it:** Live's client has the rows; stock RoF2's doesn't.
- <sub>Sources: PAT-1 · G5-05 · C5-36 · C5-37 · report:question-15</sub>

### Q26. Neighborhood window filter defaults (PAT-2, after a Live check) (decided)

- **Decided:** (b), stock RoF2 (the owner, 2026-10-23). Live starts the six filters ticked (PAT-2's check), but the patcher ships no UI file; players tick them.

- **Question:** RoF2's stock Neighborhood window hides every row until the player ticks the six Show filters. If PAT-2's Live check finds them ticked on a fresh login, add <Checked>true</Checked> to RoF2's EQUI_RealEstateNeighborhoodWnd.xml?
- **Options:** (a) ship the XML change through the patcher; (b) stock RoF2: players tick the filters themselves.
- **Recommendation:** Settle PAT-2 first; then (a) if Live starts them ticked.
- **Why Live can't dictate it:** Depends on Live's behaviour, and changes a stock RoF2 UI file.
- <sub>Sources: PAT-2 · README:48</sub>

### Q27. Retirement reason for a deleted owner's reclaimed items (REC-19) (decided)

- **Decided:** (a), `characterDeleted` (the owner, 2026-11-10).

- **Question:** When a deleted owner's plot is reclaimed, its items are lost (Live, Q19 and RCL-3). `item_instances` keeps a lost item's row with a retirement reason. Which reason do those items get?
- **Options:** (a) `characterDeleted`, the reason a hard-deleted character's own items get, though these retire at the reclaim, not at the deletion; (b) a reason of their own (for example `plotReclaimed`), which housing's migration adds to the list.
- **Recommendation:** (a): the cause is the same, the owner no longer exists, and the retired row's last holder (`real_estate`, the property) already tells a reclaimed plot's items from a deleted character's bags.
- **Why Live can't dictate it:** Live shows that the items are lost, not how its database records it.
- <sub>Sources: REC-19 · Q19 · RCL-3 · guids/README.md (retirement reasons)</sub>

### Q28. A container in use at a deleted owner's reclaim (RCL-6) (decided)

- **Decided:** (a), as long as it is seamless for the player (the owner, 2026-11-16): the zone that has the container open returns the contents the moment it learns of the reclaim, as the player saw before the change.

- **Question:** A deleted owner's plot is reclaimed while another character has one of its containers open with their own items inside. Do those items go back to that character, as they do when a container leaves the world any other way, or are they lost with the plot?
- **Options:** (a) back to the character: the zone's close returns the contents this reclaim retired through a deliberate, logged step that un-retires only the contents of the container being closed; (b) lost with the plot: the close takes them off the character's screen and says so.
- **Recommendation:** (a): the items were the character's own a moment before, the window was open, and every other removal returns them.
- **Why Live can't dictate it:** a deleted owner's reclaim can't be caused or watched on Live.
- <sub>Sources: RCL-6 · INT-35 · MNU-13 · Q27 · guids ISS-20</sub>

### Q29. ZIN-14's fix on rof2 and Peridot (decided)

- **Decided:** (a) (the owner, 2026-11-17: 'yes go ahead'): the fix is rof2's RC-18 (040d6d10b), and Peridot runs it since 2026-11-17; rof2 was merged into guids (a39178844) and guids into housing.

- **Question:** ZIN-14 (a death in the zone a character is bound in drops the session, and the client crashes) is rof2's bug, from RC-10 (many sessions per account), and Peridot runs rof2 since 2026-11-14. The fix is one call in zone/zoning.cpp, proven on peridothousing (d10c130ce on housing). A push of it to rof2 was refused to me as a change to the branch Peridot builds. Does it go on rof2 and onto Peridot?
- **Options:** (a) on rof2 now and deployed to Peridot (a build and a restart); (b) on rof2 now, Peridot's deploy later; (c) it stays on housing until housing reaches Peridot.
- **Recommendation:** (a): until it lands, every Peridot player who dies in the zone they are bound in loses the connection and the client crashes; the character itself is saved.
- <sub>Sources: ZIN-14 · rof2/RC-10</sub>
