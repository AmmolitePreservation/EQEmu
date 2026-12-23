# Guild banners (the Guild Standard)

What a guild's planted banner is on Live and how the RoF2 client talks about it (EQPOP-57): the splinter from a Guild Standard (88737) aligns a hall's portal to it. Nothing of this is built yet. Read from RoF2's `eqgame.exe` on 2026-12-23 and on Live on 2026-12-05 and 06 (the Dec 3 2026 client).

## On Live

- The guild window's banner page lists one kit, Standard of Honor. Plant, Edit and Remove follow the rank permissions 2, 1 and 3 (EQEmu's `GUILD_ACTION_BANNER_PLANT`, `_CHANGE`, `_REMOVE`).
- Planting needs twelve members, the planter among them, within 150 units of the planter (refused at 156.9, taken at 143.0); short of that, eqstr 633 "You do not have enough guild members in the zone to plant the banner."
- Every member in any zone reads 637 "%1 has planted a banner in %2!". The banner is a spawn named "Guild Banner of <guild>", race 553, level 1, body Magical, height 10.41, heading 0, at the planter's x and y; it cannot be targeted.
- It stands six hours to the second, planters gone or not, and ends with 638 "The guild banner for %1 has been pulled up!", which Remove prints at once too, with no confirmation. Planting again while one stands pulls it up and plants the new one; the clock runs on from the first.
- The aligned Device asks "The crystal geode is set to go to your Guild Standard.  Would you like to travel there now?"; a member's Yes lands on the banner's x and y, on the ground, heading 0. With the banner gone the portal has no alignment. A traveler of another guild was not tried.

## The client's messages

All integers little-endian; sizes without the opcode. The page is part of the guild window (constructor `0x688210`, notifications `0x686c80`, button rules `0x681ab0`); all of it is off without The Buried Sea (expansion bit `0x1000`).

| Opcode | Way | Size | Contents |
|---|---|---|---|
| `0x0d92` | C→S | 141 | the page's list request (`0x684ad0`): u32 guild, u8 only the kits carried (Show All unticked), u32 × 32 ids of the carried items of type 58, u32 their count (at `+0x85`), u32 filter mask (-1 for all) |
| `0x4924` | C→S | 80 | sent right after it: u32 guild, u32 the character's `+0x204c`, the rest unset |
| `0x0001` | S→C | 16 + 137 each | the kits (`0x6836c0`): u32 unread, u32 count, u32 backgrounds, u32 symbols (how many the edit arrows run through); each entry u32 banner, char[128] name, u8 plantable (0 draws it grey), u32 texture (unaligned at `+0x85`) |
| `0x56c9` | S→C | 188 | the guild's banner now (`0x685670`, kept at window `+0x60c`): u32 unread, u32 kind (1 is ignored; 2 refreshes without asking for the list), u32 unread, u32 banner (-1 none), u32 unread, s32 milliseconds left (the page counts them down), char[] name at `+0x18`, s32 planted at `+0xa8` (-1 is not), u32 background, u32 symbol, two colors as r, g, b bytes at `+0xb4` and `+0xb8` |
| `0x765b` | C→S | 87 | plant (`0x54e340`): u32 banner, u8 0, y, x, z floats at `+0x44`, u8 flags at `+0x50` (1 plants a kit of the list), `+0x51` (1 plants after a save), `+0x56`. Refused by the client off the ground (648) |
| `0x4377` | C→S | 24 | save an edit (`0x6833a0`): u32 guild, u32 background, u32 symbol, two colors, u32 the item it takes; then `0x765b` with flag `+0x51` |
| `0x1e50` | S→C | 79 at least | what an edit takes (`0x6830c0`): u32 item at `+0x08` (-1 none), char[64] its name at `+0x10`; without it the client answers "You must have a: ..." itself |
| `0x9e18` | C→S | 12 | remove (`0x683870`): s32 -1, u32 the character's `+0x204c`, u32 unset. Sent only while a banner is held |
| `0x72d3` | S→C | 12 | planted: u32 unread, u32 zone, u32 guild; prints 637 |
| `0x3651` | S→C | 8 | pulled up: u32 unread, u32 guild; prints 638 |

## To build

A kit's row, the guild's banner (zone, place, look, end), the twelve members within 150 units as a rule, the spawn for as long as it stands and again when its zone starts, the two lines to the whole guild, the page's messages, and the splinter's landing in `lua_modules/guild_portal.lua`. Unread: which texture RoF2 gives race 553 for a background, a symbol and two colors.
