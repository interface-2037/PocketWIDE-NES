# Mega Man (World, Mega Man Legacy Collection): wide-view package

Mapper 2, 128 KB PRG, CHR RAM. SHA-256 (no header) c02071d4cce7ff097b6d2477dc8e084a4c56f312f15636a0b9410cdeb7235748
(SHA-1 of the file fd7690e5ef2693fc30ec80062f7e4060e4fd33e5), device fingerprint D617E880.

The map facts come from the finished Windows port (209 rooms, 416,608 cells proven there). They were read again in the ROM's
code and checked against the running game. The program is `games/mm2/mm2.c` with this game's tables.

| Fact | Where | Checked by |
|---|---|---|
| Stage $31 (0-5 robot masters, 6-9 Wily), camera $1A in the room and room $1B, vertical scroll $1E, room change $26 (1 up, 2 right, 3 down, 4 left) | RAM | picture check, every frame |
| Map bank: the stage, or the stage - 6 for Wily | $C39C | painted cells against the nametables in all ten stages |
| Blocks $8000, attributes $8300, room to screen $8C00, screen pointers $8C30, screens of 8 x 8 blocks of 32 x 32 pixels, column by column | $CE53-$CF22 | same |
| Runs of rooms $8C71: rooms - 1, $40 below, $80 above, $20 to the right, 0 the end | $C613, $9207 | every room change up, down and right, and back again in all ten stages |
| Wily's first rooms and runs | $C2EB, $93A0 (bank 5) | same |
| A room change scrolls 240 lines, 4 a frame, $1E from $EF down or from 0 up; a boss door 4 pixels a frame | $A072, $A024 | same |
| In play | stage below 10 and program bank $42 = 5; title, stage select, game over and ending wait in bank 6. The weapon menu waits there too: then the return address at the top of the stack ($01FE/$01FF, $9141 to $937F) tells, which a game over leaves behind, so it counts only right after bank 5 | menus, lives lost, game over, bosses beaten, ending |
| A stage starts, or starts again after a lost life | that return address becomes $9141, the wait under READY | lives lost |
| Quake $47 (Guts Man lands): every other frame the background is 8 pixels off | $D4FC, $D583, $D588 | Guts Man's room |
| Blocks the player can take away: zones of type 2 at $8E01 (Wily $8EA1), 6 bytes each; the block left there $CE31, $CE3D, $CE49 (bank 7) | $CD8A, $CE1F | every such block taken in four stages |
| The Wily Machine moves the background | $B4, with $B2/$B3 | that room shows the normal picture |

**On screen.** Rows of rooms widen to both sides and stop at the ends of the row. Rooms one screen wide, as in the shafts, keep their
width and show more above and below. The view stays wide through ladders, falls and boss doors, in the weapon menu, when a life is lost,
and until the points after a boss are counted. Normal picture: title, stage select, the scene before Wily's castle, the ending, and
the Wily Machine's room. The Wily Machine loads tiles over those of the rooms before it, so nothing right could be shown beside it.

**Known.**
- Enemies appear at the edge of the normal picture, as the game makes them there. Beams, platforms and the blocks that come and go
  are sprites, so they show only inside it.
- Blocks taken away stay away beside the normal picture, and are back after a lost life, as in the game. After a loaded state,
  a taken block that is off the screen shows as present until the normal picture reaches it.
- Boss doors behind you stay as they were last seen.
- Now and then the game sets its scroll a few lines late (when it opens the weapon menu, for one): the NES's own background then jumps up
  4 or 5 lines for a frame. Walking back through room $10 of Elec Man's stage it does so in 44 frames in a row, 4 to 8 lines late. The wide
  picture stays where it is.
- In a quake the NES shows its other screen page for one frame in eight. The wide picture shows the room, 8 pixels to the side.
- Walking back through Elec Man's stage there are two ladders down (rooms $10 to $0F and $07 to $06) where the NES's own picture stays blank
  until the room change is over. The wide picture shows the room. To see both: `SPD=3 BACK=14`, stage 4.
- In Wily's third stage the NES draws one line wrong now and then while the water moves. The wide picture has it right.
- With slow frames forced on it, one run of random buttons in Fire Man's stage stopped the game, at frame 3136, and at the very same
  frame without the package. To repeat it: `AT=D RAND=215 LAG=5 AFTER=3000 HH=1 mm1check ROM PACKAGE target/pocket/wv_fw.hex 3 30000`; for the run without the
  package give it another game's. The random buttons and the late frames come from the checker, so other test programs won't meet it with these numbers.

**Check.** `g++ -O2 -std=c++17 -w -o mm1check games/check/mm1check.cpp`, then
`mm1check ROM PACKAGE target/pocket/wv_fw.hex STAGE 30000`. The first lines of the source list the settings.
