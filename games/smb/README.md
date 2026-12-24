# Super Mario Bros. (World): wide-view package

Mapper 0, 32 KB PRG, 8 KB CHR. SHA-256 (no header) fcb6a0ef...5912e, device fingerprint 96FD1E01.

**How it works.** The package runs the game's own area parser out of the loaded ROM on a small 6502 interpreter
(`games/common/vm6502.h`), ahead of the camera, so every level is decoded exactly as the game does it.

| Fact | Where | Checked by |
|---|---|---|
| Area header reader; inputs $0750 area, $075F world, $0725/$0728 start page | $9C22 | painted columns equal the game's nametable in all levels |
| Next metatile column, 13 rows into $06A1 | $93FC, column step as $92DB | same |
| Metatile tiles | pointers at $8B08/$8B0C | same |
| Camera | $071C, page $071A; goes below 0 after a maze turn, so signed | picture check, every frame |
| In play | $0770 = 1 with $0772 = 3; $0770 = 2 (castle ending); $0774 = 0 | shown and hidden at the right frames |
| $0750 changes in the middle of a level (it names where the next pipe goes); the area being played is $074E << 5 or $074F | $9C22, $9C06 | a state load in 1-1 |
| An object can start up to 15 columns before what is in view, so decoding starts at the page 28 columns before the camera | 34 areas, every page | no column differs from a decode from page 0 (one page before: 13 places) |
| Started at a page where no object begins, the parser never finishes: $0728 is cleared only by an object of the page in $0725. Then the package starts again a page earlier; page 0 always finishes | $9630-$963D | `games/check/smbstart.cpp`: all areas, worlds and pages, all 104 ways in, a load at every camera column |
| The last 1-2 columns up to $0725/$0726 aren't in the nametable yet | $92B0 | state loads at every page; up to there the view takes what the game has drawn, in every frame |
| Castle mazes go back 4 pages and keep what is drawn | $C08C | 4-4, 7-4, 8-4, right and wrong turns |
| Area $42 holds one-screen coin rooms side by side; each is shown alone | $9C22 data | pages 0-8 |

**On screen.** Wide in every level, castle endings included. The status bar is redrawn each frame at the place of the
normal picture. Normal picture: title, demo screens before play, world cards, game over.

**Known.** Beside the coin counter, one or two pixel columns can take the neighbour's colour. The ground row is
repeated below the level. Enemies appear at the normal picture's edge, as the game makes them there.
Up to the moment of a wrong turn in a castle maze the view shows the way straight on; at the turn, what lies ahead changes to what the game
will draw. After a state load soon after such a turn, what is left of the screen is the area's own map, not the corridor
the player came through. Blocks broken and coins taken before a load show as they were built once they're left of the screen.
The wide view comes back 0.4 to 0.9 seconds after a load, 1.1 when a wrong turn in a maze comes in between.

**Compared with the Windows port**, findings only, no code taken:
both run the game's own area parser. Checked against the ROM (`games/check/smbmap.cpp`, `smbentry.cpp`): second quest and level number never change the map; the
hidden 1-up flag does, and is used; area $42 is the only one with several separate rooms. By choice the port stops its view at a
level's ends and puts the status bar under the picture; here the ground goes on and the status bar stays in place.

**Checkpoint 6.** Two faults of checkpoint 5 are fixed. The reader could be started at a page where it never finishes, so 5-1 (halfway
start, back from the bonus room), one pipe in 8-4 and loads at some places stayed in the normal picture (the loads also in checkpoint 4).
A wrong turn in a castle maze within half a second of a load could leave one or two wrong columns beside the picture.
